#pragma once
#include "esphome/core/component.h"
inline int64_t esp_timer_get_time() { return int64_t(esphome::host_millis) * 1000; }
