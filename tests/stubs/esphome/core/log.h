#pragma once

// Still compiled, so the arguments are checked and used
#define ESP_LOG_STUB(tag, ...) do { if (false) printf(__VA_ARGS__); (void) tag; } while (0)
#define ESP_LOGCONFIG ESP_LOG_STUB
#define ESP_LOGE ESP_LOG_STUB
#define ESP_LOGW ESP_LOG_STUB
#define ESP_LOGI ESP_LOG_STUB
#define ESP_LOGD ESP_LOG_STUB
#define ESP_LOGV ESP_LOG_STUB
#define YESNO(b) ((b) ? "YES" : "NO")
