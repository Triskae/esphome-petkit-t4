#pragma once

#include <cstdint>
#include <vector>

namespace esphome::uart {

enum UARTDirection { UART_DIRECTION_RX };

struct UARTDebug {
	static void log_hex(UARTDirection, std::vector<uint8_t>, uint8_t) {}
};

}  // namespace esphome::uart
