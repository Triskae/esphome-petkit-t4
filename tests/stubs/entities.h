#pragma once

// What the lambdas of t4.yaml use from ESPHome, under the ids of t4.yaml.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "clock.h"

using std::max;
using std::min;

#define ESP_LOGI(...)

template<typename T> struct Pointer {
	T value{};
	T *operator->() { return &this->value; }
	operator T *() { return &this->value; }
};

struct Binary {
	bool state{false};
	bool has_state() const { return true; }
};

struct Number {
	float state{NAN};
	bool has_state() const { return !std::isnan(this->state); }
};

struct Script {
	bool running{false};
	bool is_running() const { return this->running; }
	void stop() { this->running = false; }
};

struct Wifi {
	bool is_connected() const { return true; }
};

struct QrCode {
	int get_size() const { return 29; }
};

struct Font {};

struct BaseImage {
	const char *name;
	int width, height;
	int get_width() const { return this->width; }
	int get_height() const { return this->height; }
};

enum class ImageAlign { CENTER, TOP_CENTER };
enum class TextAlign { BOTTOM_CENTER };
static const int COLOR_ON = 1;

// Keeps the last icon and text drawn.
struct Display {
	std::string icon, text;
	int get_width() const { return 128; }
	int get_height() const { return 128; }
	void image(int, int, BaseImage *image, ImageAlign) { this->icon = image->name; }
	void print(int, int, Font *, TextAlign, const char *text) { this->text = text; }
	void printf(int, int, Font *, TextAlign, const char *format, float value) {
		char buffer[16];
		snprintf(buffer, sizeof(buffer), format, value);
		this->text = buffer;
	}
	void qr_code(int, int, QrCode *, int, int) { this->icon = "qr_code"; }
	void circle(int, int, int) {}
	void filled_circle(int, int, int) {}
	void start_clipping(int, int, int, int) {}
};

struct Entities {
	Pointer<Binary> approach, bin, block_movement, clean, clean_pending, cover, drum_level, drum_up, empty_litter,
	                link_lost, maintenance, pet_inside, tray, tray_full;
	Pointer<Number> pet_threshold, pet_weight, sensor_uptime, weight;
	Pointer<Script> clean_if_needed, empty_litter_run;
	Pointer<Font> font_label, font_weight;
	Pointer<QrCode> qrcode_ap;
	Pointer<Wifi> wifi_;
};
