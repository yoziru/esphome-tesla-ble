// Table tests for the charge-schedule text helpers (components/tesla_ble_vehicle/
// charge_schedule_format.h): minutes -> "HH:MM" and Tesla day bits -> day names.
// Builds with a plain C++ compiler:  make test-cpp  (or just  make test).

#include "test_helper.h"

#include <string>

#include "charge_schedule_format.h"

using namespace esphome::tesla_ble_vehicle;

static void test_clock_time() {
  struct Row { int32_t minutes; const char *expected; };
  const Row rows[] = {
      {0, "00:00"}, {1, "00:01"}, {59, "00:59"}, {60, "01:00"}, {479, "07:59"}, {480, "08:00"},
      {1320, "22:00"}, {1439, "23:59"},
      {1440, "00:00"},  // midnight reported as 24:00 wraps
  };
  for (const Row &row : rows) {
    CHECK(charge_schedule_clock_time(row.minutes) == row.expected);
  }
}

static void test_days() {
  struct Row { uint32_t mask; const char *expected; };
  const Row rows[] = {
      {0, ""},
      {1, "Sun"}, {2, "Mon"}, {4, "Tue"}, {8, "Wed"}, {16, "Thu"}, {32, "Fri"}, {64, "Sat"},
      {2 | 4 | 8, "Mon,Tue,Wed"},
      {127, "Sun,Mon,Tue,Wed,Thu,Fri,Sat"},
      {128, ""},  // bits above Saturday are ignored
  };
  for (const Row &row : rows) {
    CHECK(charge_schedule_days(row.mask) == row.expected);
  }
}

int main() {
  test_clock_time();
  test_days();
  return test_summary();
}
