#include "test_helper.h"
#include "tesla_ble_vehicle.h"

using namespace esphome;
using namespace esphome::tesla_ble_vehicle;
using TeslaBLE::OperationResult;
using TeslaBLE::OperationOutcome;
using TeslaBLE::WakePolicy;

static OperationResult result(OperationOutcome outcome) {
  if (outcome == OperationOutcome::SUCCESS) return OperationResult::success();
  if (outcome == OperationOutcome::SKIPPED)
    return OperationResult::skipped(TeslaBLE::OperationTerminalReason::VEHICLE_ASLEEP);
  return OperationResult::failure(TeslaBLE::CommandError::build_failed("rejected"));
}

struct Fixture {
  TeslaBLEVehicle component;
  binary_sensor::BinarySensor asleep, pairing;
  text_sensor::TextSensor last;
  TeslaChargingSwitch charging;
  TeslaSteeringWheelHeatSwitch heat;
  TeslaSentryModeSwitch sentry;
  TeslaChargingAmpsNumber amps;
  TeslaChargingLimitNumber limit;
  TeslaClimate climate;
  TeslaDoorsLock doors;
  TeslaChargePortLatchLock latch;
  int vcsec_polls = 0, infotainment_polls = 0, wake_capable_polls = 0;

  Fixture() {
    component.set_vin("5YJ30123456789ABC");
    component.set_charging_amps_max(32);
    component.set_binary_sensor("asleep", &asleep);
    component.set_pairing_required_binary_sensor(&pairing);
    component.set_last_command_text_sensor(&last);
    component.set_charging_switch(&charging);
    component.set_steering_wheel_heat_switch(&heat);
    component.set_sentry_mode_switch(&sentry);
    component.set_charging_amps_number(&amps);
    component.set_charging_limit_number(&limit);
    climate.set_parent(&component);
    doors.set_parent(&component);
    latch.set_parent(&component);
    component.set_climate(&climate);
    component.set_doors_lock(&doors);
    component.set_charge_port_latch_lock(&latch);
    component.setup();
    connect();
    drain();
    vcsec_polls = infotainment_polls = wake_capable_polls = 0;
  }

  auto &queue() { return component.vehicle_->get_command_queue_for_testing(); }
  void connect() {
    esp_ble_gattc_cb_param_t event{};
    component.gattc_event_handler(ESP_GATTC_REG_FOR_NOTIFY_EVT, 0, &event);
  }
  void disconnect() {
    esp_ble_gattc_cb_param_t event{};
    component.gattc_event_handler(ESP_GATTC_DISCONNECT_EVT, 0, &event);
    component.gattc_event_handler(ESP_GATTC_CLOSE_EVT, 0, &event);
  }
  void complete(OperationOutcome outcome) {
    CHECK(!queue().empty());
    if (queue().empty()) return;
    auto command = queue().front();
    queue().pop();
    CHECK(static_cast<bool>(command->on_complete));
    if (command->on_complete) command->on_complete(result(outcome));
  }
  void drain() {
    while (!queue().empty()) {
      const auto &command = queue().front();
      if (command->name == "VCSEC Poll") ++vcsec_polls;
      if (command->name == "Charge State Poll") ++infotainment_polls;
      if (command->wake_policy == WakePolicy::WAKE_IF_NEEDED) ++wake_capable_polls;
      queue().pop();
    }
  }
  void update() { component.update(); drain(); }
  void status(bool sleeping = false) {
    VCSEC_VehicleStatus s = VCSEC_VehicleStatus_init_default;
    s.vehicleSleepStatus = sleeping ? VCSEC_VehicleSleepStatus_E_VEHICLE_SLEEP_STATUS_ASLEEP
                                   : VCSEC_VehicleSleepStatus_E_VEHICLE_SLEEP_STATUS_AWAKE;
    component.vehicle_->vehicle_status_callback_(s);
  }
  void charge() {
    CarServer_ChargeState s = CarServer_ChargeState_init_default;
    s.has_charging_state = true;
    s.charging_state.which_type = CarServer_ChargeState_ChargingState_Charging_tag;
    component.vehicle_->charge_state_callback_(s);
  }
  void preset(const char *name) { climate.control({name, ""}); }
  void fan(const char *name) { climate.control({"", name}); }
  // Completes every command one climate selection queued, in order.
  void finish(OperationOutcome outcome = OperationOutcome::SUCCESS) {
    CHECK(!queue().empty());
    while (!queue().empty()) complete(outcome);
  }
  void report(const CarServer_ClimateState &s) { component.vehicle_->climate_state_callback_(s); }
  void latch_report(bool engaged) {
    CarServer_ChargeState s = CarServer_ChargeState_init_default;
    s.has_charge_port_latch = true;
    s.charge_port_latch.which_type = engaged ? CarServer_ChargePortLatchState_Engaged_tag
                                             : CarServer_ChargePortLatchState_Disengaged_tag;
    component.vehicle_->charge_state_callback_(s);
  }
  void expire() { host_millis += 5001; component.run_timeouts(); }
};

static void command_outcomes() {
  for (auto outcome : {OperationOutcome::SUCCESS, OperationOutcome::SKIPPED, OperationOutcome::FAILED}) {
    Fixture f;
    f.amps.publish_state(16);
    f.limit.publish_state(70);
    f.charging.publish_state(false);
    f.heat.publish_state(false);
    f.sentry.publish_state(false);
    f.component.set_charging_state(true);
    f.complete(outcome);
    CHECK(f.component.set_charging_amps(50) == 32);
    f.complete(outcome);
    f.component.set_charging_limit(80);
    f.complete(outcome);
    f.component.set_steering_wheel_heat(true);
    f.complete(outcome);
    f.component.set_sentry_mode(true);
    f.complete(outcome);
    const bool success = outcome == OperationOutcome::SUCCESS;
    CHECK(f.charging.state == success);
    CHECK(f.heat.state == success);
    CHECK(f.sentry.state == success);
    CHECK(f.charging.published.size() == (success ? 2 : 1));
    CHECK(f.heat.published.size() == (success ? 2 : 1));
    CHECK(f.sentry.published.size() == (success ? 2 : 1));
    CHECK(f.amps.state == (success ? 32 : 16));
    CHECK(f.limit.state == (success ? 80 : 70));
    CHECK(f.amps.published.size() == 2);
    CHECK(f.limit.published.size() == 2);
    CHECK(f.last.state.find(success ? "Success" : outcome == OperationOutcome::SKIPPED ? "Skipped" : "Failed") != std::string::npos);
  }
}

static void warnings_and_pairing() {
  Fixture f;
  f.component.set_charging_limit(80);
  f.complete(OperationOutcome::FAILED);
  CHECK(f.component.status_has_warning());
  f.expire();
  CHECK(!f.component.status_has_warning());
  for (auto healthy : {OperationOutcome::SUCCESS, OperationOutcome::SKIPPED}) {
    f.component.set_charging_limit(80);
    f.complete(OperationOutcome::FAILED);
    f.component.set_charging_limit(80);
    f.complete(healthy);
    CHECK(!f.component.status_has_warning());
    f.component.status_set_warning("persistent");
    f.expire();
    CHECK(f.component.status_has_warning());
  }
  f.component.set_charging_limit(80);
  // The real library delivers failure for queued commands on disconnect.
  f.disconnect();
  CHECK(f.last.state.find("Outcome unknown") != std::string::npos);
  f.expire();
  CHECK(f.component.status_has_warning());
  f.component.vehicle_->key_not_paired_callback_();
  CHECK(f.pairing.state && f.component.status_has_warning());
  CHECK(f.last.state.find("tap a key card") != std::string::npos);
  f.expire();
  f.component.handle_command_result("poll", OperationResult::success());
  f.disconnect();
  f.connect();
  CHECK(f.pairing.state && f.component.status_has_warning());
  CHECK(f.queue().empty());
  f.limit.publish_state(70);
  f.limit.published.clear();
  f.component.set_charging_limit(80);
  CHECK(f.limit.state == 70 && f.limit.published.size() == 1);
  CHECK(f.queue().empty());
  for (auto outcome : {OperationOutcome::FAILED, OperationOutcome::SKIPPED, OperationOutcome::SUCCESS}) {
    f.component.start_pairing();
    f.complete(outcome);
    CHECK(f.pairing.state == (outcome != OperationOutcome::SUCCESS));
    CHECK(f.component.status_has_warning() == (outcome != OperationOutcome::SUCCESS));
  }
  CHECK(f.last.state == "Pair → Success");
  f.drain();
  CHECK(f.vcsec_polls == 1);
  for (int flap = 0; flap < 6; ++flap) {
    f.disconnect();
    f.connect();
    f.drain();
  }
  CHECK(f.vcsec_polls == 7);
  CHECK(f.wake_capable_polls == 0);
}

static void awake_probe_lifecycle() {
  host_millis = 700000;
  Fixture f;
  f.update();
  CHECK(f.infotainment_polls == 0);
  f.status();
  f.update();
  CHECK(f.infotainment_polls == 1);
  for (int step = 0; step < 5; ++step) {
    host_millis += 30000;
    f.status();
    f.update();
  }
  CHECK(f.infotainment_polls == 6);
  host_millis += 30000;
  f.status();
  f.update();
  CHECK(f.infotainment_polls == 6);
  f.status(true);
  f.status();
  f.update();
  CHECK(f.infotainment_polls == 6);
  host_millis = 1400000;
  f.status();
  f.update();
  CHECK(f.infotainment_polls == 7);
  f.disconnect();
  f.connect();
  f.update();
  CHECK(f.infotainment_polls == 7);
  f.status(true);
  f.update();
  CHECK(f.infotainment_polls == 7);
  f.disconnect();
  f.connect();
  f.status();
  f.update();
  CHECK(f.infotainment_polls == 7);
  CHECK(f.wake_capable_polls == 0);

  for (bool unknown : {false, true}) {
    host_millis = 1000;
    Fixture stale;
    stale.status();
    if (unknown) {
      VCSEC_VehicleStatus unavailable = VCSEC_VehicleStatus_init_default;
      stale.component.vehicle_->vehicle_status_callback_(unavailable);
    } else host_millis += 120001;
    stale.update();
    CHECK(stale.infotainment_polls == 0);
    // Cancellation must also remove the unsent one-shot: a new awake inside
    // the cooldown cannot accidentally send it later.
    stale.status();
    stale.update();
    CHECK(stale.infotainment_polls == 0);
  }
}

static void active_observations_expire() {
  for (bool sentry : {false, true}) {
    Fixture f;
    if (sentry) {
      CarServer_ClosuresState s = CarServer_ClosuresState_init_default;
      s.has_sentry_mode_state = true;
      s.sentry_mode_state.which_type = CarServer_ClosuresState_SentryModeState_Armed_tag;
      f.component.vehicle_->closures_state_callback_(s);
    } else f.charge();
    f.status();
    f.update();
    host_millis += 10000;
    f.status();
    f.update();
    CHECK(f.infotainment_polls == 2);
    host_millis += 120001;
    f.status();
    f.update();
    CHECK(f.infotainment_polls == 3);
    host_millis += 10000;
    f.status();
    f.update();
    CHECK(f.infotainment_polls == 3);
    CHECK(f.wake_capable_polls == 0);
    f.disconnect();
    CHECK(!f.component.last_charge_state_ && !f.component.last_closures_state_);
  }

  Fixture f;
  f.status();
  f.update();
  f.charge();
  host_millis += 10000;
  f.status();
  f.update();
  CHECK(f.infotainment_polls == 2);
  f.status(true);
  f.update();
  CHECK(f.infotainment_polls == 2);
  host_millis += 700000;
  f.status();
  f.update();
  CHECK(f.wake_capable_polls == 0);
}

static void charge_port_edges() {
  Fixture f;
  VCSEC_VehicleStatus closed = VCSEC_VehicleStatus_init_default;
  closed.vehicleSleepStatus = VCSEC_VehicleSleepStatus_E_VEHICLE_SLEEP_STATUS_AWAKE;
  closed.has_closureStatuses = true;
  auto open = closed;
  open.closureStatuses.chargePort = VCSEC_ClosureState_E_CLOSURESTATE_OPEN;
  auto policy = [&]() { return f.component.poll_policy_.update(host_millis, false, false, false).wake_policy; };
  f.component.handle_vehicle_status(open);
  CHECK(policy() == WakePolicy::NO_WAKE_SKIP);
  f.component.handle_vehicle_status(closed);
  f.component.handle_vehicle_status(open);
  CHECK(policy() == WakePolicy::WAKE_IF_NEEDED);
  host_millis += 660001;
  f.component.handle_vehicle_status(open);
  CHECK(policy() == WakePolicy::NO_WAKE_SKIP);
  f.component.handle_vehicle_status(closed);
  open.vehicleSleepStatus = VCSEC_VehicleSleepStatus_E_VEHICLE_SLEEP_STATUS_ASLEEP;
  f.component.handle_vehicle_status(open);
  CHECK(policy() == WakePolicy::NO_WAKE_SKIP);
  f.disconnect();
  f.connect();
  open.vehicleSleepStatus = VCSEC_VehicleSleepStatus_E_VEHICLE_SLEEP_STATUS_AWAKE;
  f.component.handle_vehicle_status(open);
  CHECK(policy() == WakePolicy::NO_WAKE_SKIP);
}

static const std::pair<const char *, int> PRESETS[] = {
    {"Normal", 2}, {"Defrost", 1}, {"Keep On", 2}, {"Dog Mode", 2}, {"Camp Mode", 2}};

static void climate_choices_follow_commands() {
  for (auto [name, commands] : PRESETS) {
    for (auto outcome : {OperationOutcome::SUCCESS, OperationOutcome::SKIPPED, OperationOutcome::FAILED}) {
      // Every command of a selection must succeed, whichever one fails.
      for (int failing = 0; failing < commands; ++failing) {
        Fixture f;
        const char *before = std::string(name) == "Camp Mode" ? "Dog Mode" : "Camp Mode";
        f.preset(before);
        f.finish();
        f.preset(name);
        CHECK(f.climate.published_preset == before);
        for (int i = 0; i < commands; ++i) f.complete(i == failing ? outcome : OperationOutcome::SUCCESS);
        CHECK(f.queue().empty());
        CHECK(f.climate.published_preset == (outcome == OperationOutcome::SUCCESS ? name : before));
      }
    }
  }
  for (const char *name : {"Normal", "Bioweapon Mode"}) {
    for (auto outcome : {OperationOutcome::SUCCESS, OperationOutcome::SKIPPED, OperationOutcome::FAILED}) {
      Fixture f;
      f.fan(name);
      CHECK(f.climate.published_fan.empty());
      f.complete(outcome);
      CHECK(f.climate.published_fan == (outcome == OperationOutcome::SUCCESS ? name : ""));
    }
  }
  Fixture f;
  f.disconnect();
  f.preset("Dog Mode");
  f.fan("Bioweapon Mode");
  CHECK(f.climate.published_preset.empty() && f.climate.published_fan.empty());
  f.connect();
  f.drain();
  f.preset("Dog Mode");
  f.fan("Bioweapon Mode");
  f.disconnect();
  CHECK(f.climate.published_preset.empty() && f.climate.published_fan.empty());
}

static void reported_climate_drives_choices() {
  using Keeper = CarServer_ClimateState_ClimateKeeperMode;
  using Defrost = CarServer_ClimateState_DefrostMode;
  constexpr int ABSENT = 0;
  const int unknown = CarServer_ClimateState_ClimateKeeperMode_Unknown_tag;
  const int off = CarServer_ClimateState_ClimateKeeperMode_Off_tag;
  const int on = CarServer_ClimateState_ClimateKeeperMode_On_tag;
  const int dog = CarServer_ClimateState_ClimateKeeperMode_Dog_tag;
  const int party = CarServer_ClimateState_ClimateKeeperMode_Party_tag;
  const int clear = CarServer_ClimateState_DefrostMode_Off_tag;
  const int defog = CarServer_ClimateState_DefrostMode_Normal_tag;
  const int max = CarServer_ClimateState_DefrostMode_Max_tag;
  const struct { const char *shown; int keeper, defrost; const char *expected; } cases[] = {
      {"Camp Mode", off, clear, "Normal"},
      {"Normal", on, clear, "Keep On"},
      {"Normal", dog, clear, "Dog Mode"},
      {"Normal", party, clear, "Camp Mode"},
      {"Normal", off, max, "Defrost"},
      {"Normal", off, defog, "Defrost"},
      // A keeper mode stays visible even while defrost runs.
      {"Normal", dog, max, "Dog Mode"},
      // Partial reports only change what they can prove.
      {"Dog Mode", ABSENT, ABSENT, "Dog Mode"},
      {"Dog Mode", unknown, clear, "Dog Mode"},
      {"Dog Mode", ABSENT, clear, "Dog Mode"},
      {"Defrost", ABSENT, clear, "Normal"},
      {"Defrost", off, ABSENT, "Defrost"},
      {"Dog Mode", off, ABSENT, "Normal"},
      {"Normal", ABSENT, max, "Defrost"},
  };
  for (const auto &c : cases) {
    Fixture f;
    f.preset(c.shown);
    f.finish();
    CarServer_ClimateState s = CarServer_ClimateState_init_default;
    s.has_climate_keeper_mode = c.keeper != ABSENT;
    s.climate_keeper_mode = Keeper{static_cast<pb_size_t>(c.keeper), {}};
    s.has_defrost_mode = c.defrost != ABSENT;
    s.defrost_mode = Defrost{static_cast<pb_size_t>(c.defrost), {}};
    f.report(s);
    CHECK(f.climate.published_preset == c.expected);
  }

  Fixture f;
  CarServer_ClimateState s = CarServer_ClimateState_init_default;
  f.report(s);
  CHECK(f.climate.published_preset.empty() && f.climate.published_fan.empty());
  s.which_optional_bioweapon_mode_on = CarServer_ClimateState_bioweapon_mode_on_tag;
  for (bool enabled : {true, false}) {
    s.optional_bioweapon_mode_on.bioweapon_mode_on = enabled;
    f.report(s);
    CHECK(f.climate.published_fan == (enabled ? "Bioweapon Mode" : "Normal"));
  }
  // A later failure leaves the reported state, not the one before the press.
  f.fan("Bioweapon Mode");
  s.optional_bioweapon_mode_on.bioweapon_mode_on = true;
  f.report(s);
  f.complete(OperationOutcome::FAILED);
  CHECK(f.climate.published_fan == "Bioweapon Mode");
}

static void lock_failures_restore_state() {
  using namespace esphome::lock;
  for (bool port : {false, true}) {
    for (auto start : {LOCK_STATE_LOCKED, LOCK_STATE_UNLOCKED}) {
      const auto target = start == LOCK_STATE_LOCKED ? LOCK_STATE_UNLOCKED : LOCK_STATE_LOCKED;
      const auto moving = target == LOCK_STATE_LOCKED ? LOCK_STATE_LOCKING : LOCK_STATE_UNLOCKING;
      auto entity = [port](Fixture &f) -> Lock & {
        if (port) return f.latch;
        return f.doors;
      };
      auto press = [&](Fixture &f, LockState state) { entity(f).control({state}); };

      for (auto outcome : {OperationOutcome::SUCCESS, OperationOutcome::SKIPPED, OperationOutcome::FAILED}) {
        Fixture f;
        entity(f).publish_state(start);
        press(f, target);
        CHECK(entity(f).state == moving);
        f.complete(outcome);
        CHECK(entity(f).state == (outcome == OperationOutcome::SUCCESS ? moving : start));
      }
      // Refused before it is queued: disconnected, then pairing required.
      for (bool unpaired : {false, true}) {
        Fixture f;
        entity(f).publish_state(start);
        if (unpaired) f.component.vehicle_->key_not_paired_callback_();
        else f.disconnect();
        press(f, target);
        CHECK(f.queue().empty());
        CHECK(entity(f).state == start);
      }
      {  // Lost mid-command.
        Fixture f;
        entity(f).publish_state(start);
        press(f, target);
        f.disconnect();
        CHECK(entity(f).state == start);
      }
      {  // A repeated press must not restore the in-progress state.
        Fixture f;
        entity(f).publish_state(start);
        press(f, target);
        press(f, target);
        f.complete(OperationOutcome::FAILED);
        CHECK(entity(f).state == moving);
        f.complete(OperationOutcome::FAILED);
        CHECK(entity(f).state == start);
      }
      {  // The reverse press fails after the first one worked.
        Fixture f;
        entity(f).publish_state(start);
        press(f, target);
        press(f, start);
        f.complete(OperationOutcome::SUCCESS);
        f.complete(OperationOutcome::FAILED);
        CHECK(entity(f).state == target);
      }
      {  // The first press fails, the reverse one works: the car never left `start`.
        Fixture f;
        entity(f).publish_state(start);
        press(f, target);
        press(f, start);
        f.complete(OperationOutcome::FAILED);
        f.complete(OperationOutcome::SUCCESS);
        CHECK(entity(f).state == start);
      }
    }
  }
  // A state the car reports while the command is pending wins.
  Fixture f;
  f.latch_report(true);
  f.latch.control({LOCK_STATE_UNLOCKED});
  f.latch_report(false);
  f.complete(OperationOutcome::FAILED);
  CHECK(f.latch.state == LOCK_STATE_UNLOCKED);
  // Never read: fall back to unknown rather than stay in progress.
  Fixture unread;
  unread.latch.control({LOCK_STATE_UNLOCKED});
  unread.complete(OperationOutcome::FAILED);
  CHECK(unread.latch.state == LOCK_STATE_NONE);
}

int main() {
  climate_choices_follow_commands();
  reported_climate_drives_choices();
  lock_failures_restore_state();
  command_outcomes();
  warnings_and_pairing();
  awake_probe_lifecycle();
  active_observations_expire();
  charge_port_edges();
  return test_summary();
}
