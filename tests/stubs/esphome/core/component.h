#pragma once

#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "clock.h"

namespace esphome {

using ::millis;

namespace setup_priority {
static const float LATE = -100.0f;
}

class Component {
	public:
		virtual ~Component() = default;
		virtual void setup() {}
		virtual void loop() {}
		virtual void dump_config() {}
};

template<typename... Ts> class Action {
	public:
		virtual ~Action() = default;
		virtual void play(const Ts &...x) = 0;
};

template<typename T> class Parented {
	protected:
		T *parent_{nullptr};
};

// Same result as ESPHome's crc16be() with its default polynomial
inline uint16_t crc16be(const uint8_t *data, uint16_t len, uint16_t crc) {
	while (len--) {
		crc ^= *data++ << 8;
		for (int i = 0; i < 8; i++) crc = crc & 0x8000 ? (crc << 1) ^ 0x1021 : crc << 1;
	}
	return crc;
}

}  // namespace esphome
