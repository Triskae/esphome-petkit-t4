#pragma once

#include <optional>

namespace esphome::binary_sensor {

struct BinarySensor {
	std::optional<bool> state;
	void publish_state(bool state) { this->state = state; }
	void invalidate_state() { this->state.reset(); }
};

}  // namespace esphome::binary_sensor
