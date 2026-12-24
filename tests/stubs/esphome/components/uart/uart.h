#pragma once

#include <cstdint>
#include <deque>
#include <vector>

namespace esphome::uart {

enum UARTParityOptions { UART_CONFIG_PARITY_NONE };

class UARTDevice {
	public:
		std::deque<uint8_t> rx;
		std::vector<std::vector<uint8_t>> tx;

	protected:
		int available() const { return this->rx.size(); }
		bool read_byte(uint8_t *byte) {
			*byte = this->rx.front();
			this->rx.pop_front();
			return true;
		}
		void write_array(const std::vector<uint8_t> &data) { this->tx.push_back(data); }
		void check_uart_settings(uint32_t, uint8_t, UARTParityOptions, uint8_t) {}
};

}  // namespace esphome::uart
