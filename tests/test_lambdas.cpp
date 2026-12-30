#include "check.h"
#include "entities.h"
#include "firmware.inc"

// At rest, level, nothing running
struct Litter : Firmware {
	Litter() {
		clock_ms = 1000000;
		this->litter_mass = 7.7f;
		this->pet_threshold->state = 1;
		this->pet_weight->state = 0;
		this->sensor_uptime->state = 1000;
		this->weight->state = 7.7f;
	}

	Display shown() {
		Display it;
		this->display(it);
		return it;
	}

	// The same icon and text during a whole 5 s blink cycle
	bool always_shows(const char *icon, const char *text = "") {
		for (int i = 0; i < 50; i++, clock_ms += 100) {
			const Display it = this->shown();
			if (it.icon != icon || it.text != text) return false;
		}
		return true;
	}

	// The weight reference runs once a second
	void rest(int seconds) {
		while (seconds--) {
			clock_ms += 1000;
			this->weight_reference();
		}
	}

	// A stable window at 7.7 kg, then a new weight
	void change_weight(float kg) {
		this->rest(5);
		this->weight->state = kg;
	}
};

static bool near(float a, float b) { return fabsf(a - b) < 0.0005f; }

// Display

TEST(full_bin_icon_does_not_alternate) {
	Litter t4;
	t4.tray_full->state = true;
	t4.tray->state = true;
	for (float drift : {0.f, 0.02f, 0.5f}) {
		t4.pet_weight->state = drift;
		CHECK(t4.always_shows("icon_tray_full", "Bin full"));
	}
	t4.clean_pending->state = true;
	CHECK(t4.always_shows("icon_tray_full", "Bin full"));
}

TEST(full_bin_icon_gives_way) {
	{
		Litter t4;
		t4.tray_full->state = t4.pet_inside->state = true;
		t4.pet_weight->state = 3.3f;
		CHECK(t4.always_shows("icon_weight", "3.30"));
	}
	for (auto sensor : {&Entities::cover, &Entities::bin}) {
		Litter t4;
		t4.tray_full->state = (t4.*sensor)->state = true;
		CHECK(t4.always_shows("icon_problem"));
	}
	{
		Litter t4;
		t4.tray_full->state = t4.maintenance->state = true;
		clock_ms = 5000000;
		CHECK(t4.shown().icon == "icon_maintenance");
		clock_ms += 2000;
		CHECK(t4.shown().icon == "icon_weight");
		CHECK(t4.shown().text == "7.70");
	}
}

TEST(menu_and_refusal_come_before_the_full_bin) {
	Litter t4;
	t4.tray_full->state = true;
	t4.menu_page = 5;
	CHECK(t4.shown().text == "Bin Emptied");
	t4.menu_page = 0;
	t4.show_refusal();
	CHECK(t4.shown().text == "Bin full");
	clock_ms += 5000;
	CHECK(t4.always_shows("icon_tray_full", "Bin full"));
}

TEST(scale_drift_is_not_shown) {
	Litter t4;
	t4.pet_weight->state = 0.02f;
	CHECK(t4.always_shows(""));
	t4.pet_weight->state = 0.09f;
	CHECK(t4.always_shows(""));
	t4.pet_weight->state = 0.15f;
	CHECK(t4.always_shows("icon_weight", "0.15"));
}

// Weight at rest

TEST(emptied_bin_is_followed_after_18_s) {
	Litter t4;
	t4.change_weight(5.1f);
	t4.rest(18);
	CHECK(near(t4.litter_mass, 7.7f));
	t4.rest(1);
	CHECK(near(t4.litter_mass, 5.1f));
}

TEST(cat_is_detected_once_the_emptied_bin_is_followed) {
	Litter t4;
	t4.change_weight(5.1f);  // 2.6 kg removed, as on 20 December 2026
	t4.weight->state = 5.1f + 3.3f;
	CHECK(!t4.pet_weighs());  // 3.3 kg read as 0.7 kg
	t4.weight->state = 5.1f;
	t4.rest(20);
	t4.weight->state = 5.1f + 3.3f;
	CHECK(t4.pet_weighs());
}

TEST(gain_of_300_g_waits_308_s) {
	for (auto [gain, delay] : {std::pair{0.29f, 18}, {0.31f, 308}}) {
		Litter t4;
		t4.change_weight(7.7f + gain);
		t4.rest(delay);
		CHECK(near(t4.litter_mass, 7.7f));
		t4.rest(1);
		CHECK(near(t4.litter_mass, 7.7f + gain));
	}
}

TEST(less_than_10_g_is_ignored) {
	Litter t4;
	t4.change_weight(7.705f);
	t4.rest(1000);
	CHECK(near(t4.litter_mass, 7.7f));
}

TEST(moving_weight_is_not_stable) {
	Litter t4;
	for (int i = 0; i < 100; i++) {
		t4.weight->state = i % 2 ? 7.2f : 7.4f;
		t4.rest(10);
	}
	CHECK(near(t4.litter_mass, 7.7f));
}

TEST(motionless_presence_is_dropped_after_10_min) {
	Litter t4;
	t4.change_weight(11.f);
	t4.pet_inside->state = true;
	t4.visit_clean = true;
	t4.cleans_left = 2;
	t4.clean_if_needed->running = true;
	t4.rest(600);
	CHECK(near(t4.litter_mass, 7.7f));
	CHECK(t4.cleans_left == 2);
	t4.rest(1);
	CHECK(near(t4.litter_mass, 11.f));
	CHECK(t4.cleans_left == 0);
	CHECK(!t4.visit_clean);
	CHECK(!t4.clean_if_needed->running);
	CHECK(t4.visit_started_at == clock_ms);
}

TEST(moving_cat_never_becomes_the_reference) {
	Litter t4;
	t4.pet_inside->state = true;
	for (int i = 0; i < 360; i++) {
		t4.weight->state = i % 2 ? 11.f : 11.09f;
		t4.rest(10);
	}
	CHECK(near(t4.litter_mass, 7.7f));
}

TEST(weight_is_not_followed_when_unreliable) {
	for (auto sensor : {&Entities::link_lost, &Entities::cover, &Entities::bin, &Entities::approach, &Entities::drum_level,
	                    &Entities::clean, &Entities::empty_litter}) {
		Litter t4;
		t4.change_weight(5.1f);
		(t4.*sensor)->state = true;
		t4.rest(1000);
		CHECK(near(t4.litter_mass, 7.7f));
		(t4.*sensor)->state = false;  // the whole delay starts again
		t4.rest(17);
		CHECK(near(t4.litter_mass, 7.7f));
		t4.rest(2);
		CHECK(near(t4.litter_mass, 5.1f));
	}
	for (auto block : {+[](Litter &t4) { t4.level_needed = true; }, +[](Litter &t4) { t4.ota_state = 1; },
	                   +[](Litter &t4) { t4.weight->state = NAN; }}) {
		Litter t4;
		t4.change_weight(5.1f);
		block(t4);
		t4.rest(1000);
		CHECK(near(t4.litter_mass, 7.7f));
	}
}

TEST(weight_is_not_followed_in_maintenance) {
	Litter t4;
	t4.maintenance->state = true;  // the drum is still level when it starts
	t4.change_weight(5.1f);
	t4.rest(1000);
	CHECK(near(t4.litter_mass, 7.7f));
	t4.drum_level->state = true;
	t4.rest(1000);
	CHECK(near(t4.litter_mass, 7.7f));
	t4.maintenance->state = false;  // the exit asks for a leveling
	t4.level_needed = true;
	t4.rest(10);
	t4.drum_level->state = t4.level_needed = false;
	t4.rest(17);
	CHECK(near(t4.litter_mass, 7.7f));
	t4.rest(2);
	CHECK(near(t4.litter_mass, 5.1f));
}

TEST(weight_reference_survives_the_clock_wrap) {
	Litter t4;
	clock_ms = UINT32_MAX - 10000;
	t4.change_weight(5.1f);
	t4.rest(18);
	CHECK(near(t4.litter_mass, 7.7f));
	t4.rest(1);
	CHECK(near(t4.litter_mass, 5.1f));
}

TEST(bin_emptied_takes_the_weight_at_once) {
	Litter t4;
	t4.change_weight(5.1f);
	CHECK(t4.bin_emptied_takes_weight());
	t4.weight->state = NAN;  // no weight yet
	CHECK(!t4.bin_emptied_takes_weight());
}

TEST(bin_emptied_keeps_seeing_the_pet) {
	for (auto sensor : {&Entities::approach, &Entities::pet_inside}) {
		Litter t4;
		t4.change_weight(7.7f + 6.4f);
		(t4.*sensor)->state = true;
		t4.rest(60);
		CHECK(!t4.bin_emptied_takes_weight());
		t4.show_refusal();
		CHECK(t4.shown().text == "Pet inside");
	}
}

TEST(bin_emptied_accepts_a_motionless_load_with_the_drum_tilted) {
	Litter t4;
	t4.drum_level->state = t4.level_needed = true;
	t4.pet_inside->state = true;
	t4.change_weight(12.7f);
	t4.rest(600);
	CHECK(!t4.bin_emptied_takes_weight());
	t4.rest(1);
	CHECK(t4.bin_emptied_takes_weight());
	CHECK(near(t4.litter_mass, 7.7f));  // never by itself
}

TEST(forgotten_maintenance_ends_once_nothing_moves) {
	Litter t4;
	t4.maintenance->state = t4.drum_level->state = true;
	t4.change_weight(12.7f);  // 5 kg of litter added
	t4.rest(300);
	for (int i = 0; i < 10; i++) {  // a cat, as on 24 December 2026: 6.37 to 6.52 kg within a minute
		t4.weight->state = 12.7f + (i % 2 ? 6.37f : 6.52f);
		t4.rest(60);
		CHECK(!t4.maintenance_may_end());
	}
	t4.weight->state = 12.7f;
	t4.rest(600);
	CHECK(!t4.maintenance_may_end());
	t4.rest(1);
	CHECK(t4.maintenance_may_end());
	CHECK(near(t4.litter_mass, 7.7f));  // left to the exit
	t4.weight->state = 12.7f + 6.4f;  // a cat jumps in before the next weight check
	CHECK(!t4.maintenance_may_end());
}

TEST(steps_of_90_g_are_moves_in_maintenance) {
	Litter t4;
	t4.maintenance->state = true;
	for (int i = 0; i < 100; i++) {
		t4.weight->state = i % 2 ? 7.7f : 7.79f;
		t4.rest(10);
	}
	CHECK(!t4.maintenance_may_end());
}

TEST(forgotten_maintenance_waits_when_the_weight_is_unreliable) {
	for (auto sensor : {&Entities::cover, &Entities::approach, &Entities::link_lost}) {
		Litter t4;
		t4.maintenance->state = (t4.*sensor)->state = true;
		t4.rest(1000);
		CHECK(!t4.maintenance_may_end());
	}
}

// Pet, refusals, menu

TEST(pet_weighs_from_the_threshold) {
	Litter t4;
	t4.weight->state = 8.6f;
	CHECK(!t4.pet_weighs());
	t4.weight->state = 8.8f;
	CHECK(t4.pet_weighs());
	t4.weight->state = NAN;  // no weight yet
	CHECK(!t4.pet_weighs());
}

TEST(refusal_says_the_first_failing_check) {
	Litter t4;
	auto reason = [&t4] {
		t4.show_refusal();
		return t4.shown().text;
	};
	CHECK(reason() == "Refused");
	t4.drum_up->state = true;
	CHECK(reason() == "Not level");
	t4.empty_litter_run->running = true;
	CHECK(reason() == "Busy");
	t4.maintenance->state = true;
	CHECK(reason() == "Maintenance");
	t4.block_movement->state = true;
	CHECK(reason() == "Blocked");
	t4.motor_error = 4;
	CHECK(reason() == "Motor error");
	t4.tray_full->state = true;
	CHECK(reason() == "Bin full");
	t4.bin->state = true;
	CHECK(reason() == "Bin removed");
	t4.cover->state = true;
	CHECK(reason() == "Cover open");
	t4.pet_inside->state = true;
	CHECK(reason() == "Pet inside");
}

TEST(menu_closes_by_itself) {
	for (auto [page, delay] : {std::pair{1, 10000}, {7, 60000}}) {
		Litter t4;
		t4.menu_page = page;
		t4.menu_at = clock_ms;
		clock_ms += delay - 1;
		t4.menu_timeout();
		CHECK(t4.menu_page == page);
		clock_ms++;
		t4.menu_timeout();
		CHECK(t4.menu_page == 0);
	}
	Litter t4;
	t4.menu_page = 1;
	t4.menu_at = clock_ms;
	t4.clean->state = true;
	t4.menu_timeout();
	CHECK(t4.menu_page == 0);
}
