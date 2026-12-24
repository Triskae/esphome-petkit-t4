#pragma once

#include <vector>

namespace esphome::sensor {

struct Sensor {
	std::vector<float> published;
	void publish_state(float state) { this->published.push_back(state); }
};

}  // namespace esphome::sensor
