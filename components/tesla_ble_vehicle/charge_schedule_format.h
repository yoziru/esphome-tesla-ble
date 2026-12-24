#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace esphome {
namespace tesla_ble_vehicle {

// Text forms of the car's charge schedule, kept free of ESPHome and tesla-ble
// so they can be unit-tested (see tests/test_charge_schedule_format.cpp).

/// Minutes since midnight -> "HH:MM". 1440 wraps to "00:00" (the car can report a window ending at midnight).
inline std::string charge_schedule_clock_time(int32_t minutes) {
  char text[6];
  std::snprintf(text, sizeof(text), "%02d:%02d", static_cast<int>((minutes / 60) % 24), static_cast<int>(minutes % 60));
  return std::string(text);
}

/// Tesla's day bits (Sunday = 1, Monday = 2 ... Saturday = 64) -> "Mon,Tue"; empty when no day is set.
inline std::string charge_schedule_days(uint32_t days_of_week) {
  static const char *const DAY_NAMES[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  std::string days;
  for (int day = 0; day < 7; day++) {
    if (days_of_week & (1u << day)) {
      days += (days.empty() ? "" : ",") + std::string(DAY_NAMES[day]);
    }
  }
  return days;
}

}  // namespace tesla_ble_vehicle
}  // namespace esphome
