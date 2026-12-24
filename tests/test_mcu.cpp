#include "check.h"
#include "pkt4_mcu/pkt4_mcu.cpp"

using namespace esphome;
using Bytes = std::vector<uint8_t>;

// Captured on a T4
static const Bytes HEARTBEAT = {0x5A, 0xA5, 0x0A, 0x00, 0x00, 0xFF, 0x80, 0x00, 0x77, 0x85};
static const Bytes DRUM_STOPPED = {0x5A, 0xA5, 0x17, 0x03, 0x00, 0xFF, 0xA0, 0x03, 0x01, 0x00, 0x00, 0x01,
                                   0x37, 0x14, 0x3A, 0x00, 0xF9, 0x00, 0x37, 0x14, 0x01, 0x2F, 0xA0};

static const uint8_t DRUM = 0, TRAY = 1, SENSE = 1, STOP = 2, OPEN = 1, CLOSE = 2;

static Bytes frame(uint8_t type, const Bytes &payload) {
	Bytes bytes = {0x5A, 0xA5, uint8_t(payload.size() + 8), type, 0, 0xFF};
	bytes.insert(bytes.end(), payload.begin(), payload.end());
	const uint16_t crc = crc16be(bytes.data(), bytes.size(), 0xFFFF);
	bytes.push_back(crc & 0xFF);
	bytes.push_back(crc >> 8);
	return bytes;
}

static Bytes motor_status(uint8_t motor, uint8_t result, uint8_t stop_code, uint8_t position, uint8_t command, uint8_t runtime = 50) {
	return frame(0x3, {motor, result, stop_code, 0, 0, position, 0, 0, 0, 0, 0, 0, runtime, 0, command});
}

struct Mcu : pkt4_mcu::PKT4MCUComponent {
	binary_sensor::BinarySensor handshake, link_lost, close_failed, drum_down;
	sensor::Sensor weight, position[2], stop_code[2];

	Mcu() {
		clock_ms = 100000;
		this->set_handshake_sensor(&this->handshake);
		this->set_link_lost_sensor(&this->link_lost);
		this->set_tray_close_failed_sensor(&this->close_failed);
		this->set_drum_down_sensor(&this->drum_down);
		this->set_weight_sensor(&this->weight);
		for (uint8_t motor : {DRUM, TRAY}) {
			this->set_motor_position_sensor(motor, &this->position[motor]);
			this->set_motor_stop_code_sensor(motor, &this->stop_code[motor]);
		}
		this->setup();
	}

	void receive(const Bytes &bytes) {
		this->rx.insert(this->rx.end(), bytes.begin(), bytes.end());
		this->loop();
	}

	void move(uint8_t motor, uint8_t direction, uint8_t mode = SENSE) { this->motor(motor, mode, direction, 100, 1000, 2000); }
};

TEST(captured_frames_are_read) {
	Mcu mcu;
	mcu.receive(HEARTBEAT);
	CHECK(mcu.handshake.state == false);
	mcu.move(DRUM, OPEN);  // command 1, the one the captured status answers
	mcu.receive(DRUM_STOPPED);
	CHECK(mcu.position[DRUM].published == std::vector<float>{1});
	CHECK(mcu.stop_code[DRUM].published == std::vector<float>{1});
}

TEST(frame_split_across_loops) {
	Mcu mcu;
	for (uint8_t byte : HEARTBEAT) {
		CHECK(!mcu.handshake.state.has_value());
		mcu.receive({byte});
	}
	CHECK(mcu.handshake.state == false);
}

TEST(resync_after_noise) {
	Mcu mcu;
	Bytes bytes = {0x00, 0x5A, 0x5A, 0xA5, 0x03, 0x12};  // noise, a lone 5A, an impossible length
	bytes.insert(bytes.end(), HEARTBEAT.begin(), HEARTBEAT.end());
	mcu.receive(bytes);
	CHECK(mcu.handshake.state == false);
}

TEST(bad_crc_is_dropped) {
	Mcu mcu;
	Bytes bytes = HEARTBEAT;
	bytes[7] = 0x01;
	mcu.receive(bytes);
	CHECK(!mcu.handshake.state.has_value());
	mcu.receive(HEARTBEAT);
	CHECK(mcu.handshake.state == false);
}

TEST(weight_samples_are_averaged) {
	Mcu mcu;
	mcu.receive(frame(0x7, {0x00, 2, 100, 0, 0, 0, 200, 0, 0, 0}));
	CHECK(mcu.weight.published == std::vector<float>{150});
	mcu.receive(frame(0x7, {0x00, 3, 100, 0, 0, 0}));  // fewer samples than announced
	mcu.receive(frame(0x7, {0x00, 0}));
	CHECK(mcu.weight.published.size() == 1);
}

TEST(flap_close_reports_a_full_bin) {
	Mcu mcu;
	mcu.move(TRAY, CLOSE);
	mcu.receive(motor_status(TRAY, 2, 0, 8, 1));
	CHECK(!mcu.close_failed.state.has_value());  // still running
	mcu.receive(motor_status(TRAY, 3, 5, 8, 1));
	CHECK(mcu.close_failed.state == true);
	CHECK(mcu.stop_code[TRAY].published == std::vector<float>{5});
	mcu.move(TRAY, CLOSE);
	mcu.receive(motor_status(TRAY, 3, 0, 9, 2));
	CHECK(mcu.close_failed.state == false);
}

TEST(flap_open_and_drum_say_nothing_about_the_bin) {
	Mcu mcu;
	mcu.move(TRAY, OPEN);
	mcu.receive(motor_status(TRAY, 3, 0, 7, 1));
	mcu.move(DRUM, CLOSE);
	mcu.receive(motor_status(DRUM, 3, 4, 2, 1));
	CHECK(!mcu.close_failed.state.has_value());
}

TEST(stop_command_keeps_the_close_tracked) {
	Mcu mcu;
	mcu.move(TRAY, CLOSE);
	mcu.move(TRAY, 0, STOP);
	CHECK(mcu.last_direction(TRAY) == CLOSE);
	mcu.receive(motor_status(TRAY, 3, 1, 9, 2));
	CHECK(mcu.close_failed.state == false);
}

TEST(stop_is_reported_once_for_its_own_command) {
	Mcu mcu;
	mcu.move(DRUM, OPEN);
	mcu.move(DRUM, OPEN);
	mcu.receive(motor_status(DRUM, 3, 4, 2, 1));  // previous command
	mcu.receive(motor_status(DRUM, 3, 1, 1, 2, 0));  // no runtime: stop sent while idle
	CHECK(mcu.stop_code[DRUM].published.empty());
	mcu.receive(motor_status(DRUM, 3, 0, 3, 2));
	mcu.receive(motor_status(DRUM, 3, 0, 3, 2));
	CHECK(mcu.stop_code[DRUM].published == std::vector<float>{0});
}

TEST(link_is_lost_after_15_s) {
	Mcu mcu;
	clock_ms += 15000;
	mcu.loop();
	CHECK(mcu.link_lost.state == false);
	clock_ms++;
	mcu.loop();
	CHECK(mcu.link_lost.state == true);
	mcu.receive(HEARTBEAT);
	CHECK(mcu.link_lost.state == false);
}

TEST(status_bits_wait_for_the_mcu_reboot) {
	const Bytes drum_down = frame(0x1, {0x00, 0x1E, 0x01});
	Mcu mcu;
	mcu.reboot();
	clock_ms += 1999;
	mcu.receive(drum_down);
	CHECK(!mcu.drum_down.state.has_value());
	clock_ms++;
	mcu.receive(drum_down);
	CHECK(mcu.drum_down.state == true);
}

TEST(sent_frames_are_valid_and_20_ms_apart) {
	Mcu mcu;  // setup() sends the version request at once
	CHECK(mcu.tx.size() == 1);
	mcu.move(TRAY, CLOSE);
	mcu.move(TRAY, CLOSE);
	clock_ms += 19;
	mcu.loop();
	CHECK(mcu.tx.size() == 1);
	clock_ms++;
	mcu.loop();
	mcu.loop();
	CHECK(mcu.tx.size() == 2);
	clock_ms += 20;
	mcu.loop();
	CHECK(mcu.tx.size() == 3);
	for (const Bytes &sent : mcu.tx) {
		Bytes expected = frame(sent[3], Bytes(sent.begin() + 6, sent.end() - 2));
		expected[4] = sent[4];  // sequence number, covered by the CRC
		const uint16_t crc = crc16be(expected.data(), expected.size() - 2, 0xFFFF);
		expected[expected.size() - 2] = crc & 0xFF;
		expected[expected.size() - 1] = crc >> 8;
		CHECK(sent == expected);
	}
	CHECK(mcu.tx[2][4] == mcu.tx[1][4] + 1);
}
