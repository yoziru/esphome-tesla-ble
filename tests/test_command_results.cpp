#include "test_helper.h"
#include <esphome/core/application.h>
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


static CarServer_ChargeState stopped_sample() {
  CarServer_ChargeState state = CarServer_ChargeState_init_default;
  state.has_charging_state = true;
  state.charging_state.which_type = CarServer_ChargeState_ChargingState_Stopped_tag;
  state.which_optional_charger_actual_current = CarServer_ChargeState_charger_actual_current_tag;
  state.optional_charger_actual_current.charger_actual_current = 0;
  state.which_optional_charger_power = CarServer_ChargeState_charger_power_tag;
  state.optional_charger_power.charger_power = 0;
  return state;
}

static void recovery_transaction() {
  host_nvs_record.clear(); host_nvs_pending.clear(); host_nvs_fail = false;
  // Start with an already commissioned bridge, as after a successful release.
  StopRecoveryStore released{};
  released.generation = 1;
  std::string(32, 'd').copy(released.nonce, 32);
  std::string(16, 'e').copy(released.previous_boot, 16);
  std::string("5YJ30123456789ABC").copy(released.vin, 17);
  CHECK(nvs_set_blob(1, "recovery", &released, sizeof(released)) == ESP_OK);
  CHECK(nvs_commit(1) == ESP_OK);
  const auto initial_record = host_nvs_record;
  text_sensor::TextSensor proof;
  TeslaBLEVehicle original;
  original.set_vin("5YJ30123456789ABC"); original.set_recovery_proof(&proof); original.setup();
  original.vehicle_->set_connected(true); original.vehicle_->set_awake(true);
  original.set_charging_state(true);
  CHECK(original.vehicle_->pending_command_count() > 0);
  const std::string nonce(32, 'a');
  Fixture disabled;
  disabled.component.request_stop_recovery("prepare:"+nonce);
  CHECK(!disabled.component.recovery_held());
  CHECK(!disabled.component.vehicle_->correlated_charge_state_callback_);
  const auto reboots = App.reboots;
  host_nvs_fail = true;
  const auto idle = proof.state;
  original.request_stop_recovery("prepare:"+std::string(32, 'c'));
  CHECK(original.recovery_held());
  CHECK(host_nvs_record == initial_record);
  // The operator sees the hold, marked as not yet durable.
  CHECK(proof.state != idle);
  CHECK(proof.state.find("\"m\":\"h\"") != std::string::npos);
  CHECK(proof.state.find("\"unsaved\"") != std::string::npos);
  host_nvs_fail = false;
  host_millis += 2000;
  original.update();
  CHECK(!host_nvs_record.empty());
  CHECK(proof.state.find("\"m\":\"h\"") != std::string::npos);
  CHECK(proof.state.find("\"unsaved\"") == std::string::npos);
  original.request_stop_recovery("prepare:"+nonce);
  CHECK(original.recovery_held());
  CHECK(!original.recovery_can_process());
  CHECK(original.stop_recovery_.phase == 'p');
  const auto pending = original.vehicle_->pending_command_count();
  original.set_charging_state(true); original.set_charging_amps(32); original.set_charging_limit(80);
  CHECK(original.regenerate_key() == -1);
  original.start_pairing(); original.loop();
  CHECK(original.vehicle_->pending_command_count() == pending);
  CHECK(!host_nvs_record.empty());

  host_millis += 100;
  original.run_timeouts();
  CHECK(App.reboots == reboots + 1);

  // Simulated process reboot retains NVS but no old executable library work.
  TeslaBLEVehicle rebooted;
  rebooted.set_vin("5YJ30123456789ABC"); rebooted.set_recovery_proof(&proof); rebooted.setup();
  CHECK(rebooted.recovery_held());
  CHECK(rebooted.stop_recovery_.phase == 'q');
  CHECK(rebooted.vehicle_->pending_command_count() == 0);
  CHECK(rebooted.stop_recovery_.boot != original.stop_recovery_.boot);
  CHECK(bool(rebooted.vehicle_->correlated_charge_state_callback_));
  auto state = stopped_sample();
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  CHECK(rebooted.stop_recovery_.sequence == 0);
  host_millis += 2000;
  rebooted.vehicle_->charge_state_callback_(state);
  CHECK(rebooted.stop_recovery_.sequence == 0);
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  CHECK(rebooted.stop_recovery_.sequence == 1);
  host_millis += 500;
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  CHECK(rebooted.stop_recovery_.sequence == 1);
  CHECK(rebooted.stop_recovery_.phase == 'q'); // answers under a second apart count once
  host_millis += 2000;
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  CHECK(rebooted.stop_recovery_.phase == 'v');
  // Incomplete and active readbacks each break the chain.
  state.charging_state.which_type = CarServer_ChargeState_ChargingState_Charging_tag;
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  CHECK(rebooted.stop_recovery_.zero_samples == 0);
  state = stopped_sample();
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  state.which_optional_charger_power = 0;
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  CHECK(rebooted.stop_recovery_.zero_samples == 0);
  state = stopped_sample();
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  state.optional_charger_actual_current.charger_actual_current = 1;
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  CHECK(rebooted.stop_recovery_.zero_samples == 0);
  state = stopped_sample();
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  host_millis += 5001;
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  rebooted.request_stop_recovery("commit:"+nonce);
  CHECK(rebooted.recovery_held());
  CHECK(rebooted.stop_recovery_.zero_samples == 1);
  host_millis += 2000;
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  host_millis += 3001;  // The second report is fresh but the first has expired.
  rebooted.request_stop_recovery("commit:"+nonce);
  CHECK(rebooted.recovery_held());
  rebooted.vehicle_->correlated_charge_state_callback_(state);
  CHECK(proof.state.find("\"a\":0") != std::string::npos);
  CHECK(proof.state.find("\"m\":\"v\"") != std::string::npos);
  CHECK(!rebooted.stop_recovery_.can_release(nonce, uint64_t(host_millis) + (uint64_t(1) << 32)));
  rebooted.request_stop_recovery("commit:"+std::string(32, 'b'));
  CHECK(rebooted.recovery_held());
  host_nvs_commit_fail = true;
  rebooted.request_stop_recovery("commit:"+nonce);
  CHECK(rebooted.recovery_held());
  CHECK(rebooted.stop_recovery_.phase == 'h');
  host_nvs_commit_fail = false;

  // A failed commit cannot become unlocked on boot. The same recovery nonce
  // is retained, and new native observations allow a later idempotent commit.
  TeslaBLEVehicle resumed;
  resumed.set_vin("5YJ30123456789ABC"); resumed.set_recovery_proof(&proof); resumed.setup();
  CHECK(resumed.recovery_held());
  host_millis += 2000; resumed.vehicle_->correlated_charge_state_callback_(state);
  host_millis += 2000; resumed.vehicle_->correlated_charge_state_callback_(state);
  CHECK(resumed.stop_recovery_.phase == 'v');
  resumed.request_stop_recovery("commit:"+nonce);
  CHECK(!resumed.recovery_held());
  CHECK(resumed.stop_recovery_.phase == 'r');
  resumed.vehicle_->set_connected(true); resumed.vehicle_->set_awake(true);
  resumed.set_charging_state(true);
  CHECK(resumed.vehicle_->pending_command_count() > 0);
  resumed.request_stop_recovery("commit:"+nonce);
  CHECK(!resumed.recovery_held()); // duplicate commit does not replay controls
  const auto count = resumed.vehicle_->pending_command_count();
  // A hold that cannot be saved stops controls at once and is reported as
  // unsaved: a reboot at this point would still load the released record.
  host_nvs_fail = true;
  resumed.request_stop_recovery("hold:"+nonce);
  CHECK(resumed.recovery_held());
  CHECK(proof.state.find("\"m\":\"h\"") != std::string::npos);
  CHECK(proof.state.find("\"unsaved\"") != std::string::npos);
  resumed.loop(); CHECK(resumed.vehicle_->pending_command_count() == count);
  host_millis += 2000; resumed.update();
  CHECK(proof.state.find("\"unsaved\"") != std::string::npos);
  {
    text_sensor::TextSensor unsaved_proof;
    TeslaBLEVehicle unsaved;
    host_nvs_fail = false;
    unsaved.set_vin("5YJ30123456789ABC"); unsaved.set_recovery_proof(&unsaved_proof); unsaved.setup();
    CHECK(!unsaved.recovery_held()); // why the unsaved hold must be marked
  }
  // The write is retried until it succeeds; only then is the mark removed
  // and the hold kept across a reboot.
  host_millis += 2000; resumed.update();
  CHECK(resumed.recovery_held());
  CHECK(proof.state.find("\"m\":\"h\"") != std::string::npos);
  CHECK(proof.state.find("\"unsaved\"") == std::string::npos);
  resumed.loop(); CHECK(resumed.vehicle_->pending_command_count() == count);
  {
    TeslaBLEVehicle held_boot;
    held_boot.set_vin("5YJ30123456789ABC"); held_boot.set_recovery_proof(&proof); held_boot.setup();
    CHECK(held_boot.recovery_held());
  }

  TeslaBLEVehicle wrong_vin;
  wrong_vin.set_vin("5YJ30123456789ABD"); wrong_vin.set_recovery_proof(&proof); wrong_vin.setup();
  CHECK(wrong_vin.recovery_held()); CHECK(wrong_vin.stop_recovery_.phase == 'h');
  host_nvs_record = {1, 2, 3};
  TeslaBLEVehicle damaged;
  damaged.set_vin("5YJ30123456789ABC"); damaged.set_recovery_proof(&proof); damaged.setup();
  CHECK(damaged.recovery_held()); CHECK(damaged.stop_recovery_.phase == 'h');
  host_nvs_record.clear(); host_nvs_pending.clear();
}

static void recovery_after_storage_loss() {
  host_nvs_record.clear(); host_nvs_pending.clear();
  text_sensor::TextSensor proof;
  constexpr auto vin = "5YJ30123456789ABC";
  const std::string original_nonce(32, 'a');
  const std::string new_nonce(32, 'b');

  TeslaBLEVehicle original;
  original.set_vin(vin);
  original.set_recovery_proof(&proof);
  original.setup();
  CHECK(original.recovery_held());
  CHECK(!original.recovery_can_process());
  original.request_stop_recovery("prepare:" + original_nonce);
  CHECK(original.stop_recovery_.phase == 'p');
  CHECK(!host_nvs_record.empty());

  // ESPHome may erase and reopen NVS before component setup. This boot
  // sees working storage with no record, rather than a storage API error.
  host_nvs_record.clear(); host_nvs_pending.clear();
  TeslaBLEVehicle restarted;
  restarted.set_vin(vin);
  restarted.set_recovery_proof(&proof);
  restarted.setup();
  CHECK(restarted.recovery_held());
  CHECK(!restarted.recovery_can_process());
  CHECK(proof.state.find("\"m\":\"h\"") != std::string::npos);
  restarted.vehicle_->set_connected(true);
  restarted.vehicle_->set_awake(true);
  restarted.set_charging_state(true);
  CHECK(restarted.vehicle_->pending_command_count() == 0);
  restarted.request_stop_recovery("commit:" + original_nonce);
  CHECK(restarted.recovery_held());

  restarted.request_stop_recovery("prepare:" + new_nonce);
  CHECK(restarted.stop_recovery_.phase == 'p');
  CHECK(!host_nvs_record.empty());
  TeslaBLEVehicle reconciled;
  reconciled.set_vin(vin);
  reconciled.set_recovery_proof(&proof);
  reconciled.setup();
  const auto state = stopped_sample();
  host_millis += 2000;
  reconciled.vehicle_->correlated_charge_state_callback_(state);
  reconciled.request_stop_recovery("commit:" + new_nonce);
  CHECK(reconciled.recovery_held());
  host_millis += 2000;
  reconciled.vehicle_->correlated_charge_state_callback_(state);
  reconciled.request_stop_recovery("commit:" + original_nonce);
  CHECK(reconciled.recovery_held());
  reconciled.request_stop_recovery("commit:" + new_nonce);
  CHECK(!reconciled.recovery_held());

  TeslaBLEVehicle released_boot;
  released_boot.set_vin(vin);
  released_boot.set_recovery_proof(&proof);
  released_boot.setup();
  CHECK(!released_boot.recovery_held());
  host_nvs_record.clear(); host_nvs_pending.clear();
}

static void recovery_read_window() {
  host_nvs_record.clear(); host_nvs_pending.clear();
  constexpr auto vin = "5YJ30123456789ABC";
  const std::string nonce(32, 'a');
  text_sensor::TextSensor proof;
  TeslaBLEVehicle original;
  original.set_vin(vin); original.set_recovery_proof(&proof); original.setup();
  original.request_stop_recovery("prepare:" + nonce);

  TeslaBLEVehicle bridge;
  bridge.set_vin(vin); bridge.set_recovery_proof(&proof); bridge.setup();
  bridge.request_stop_recovery("read:" + nonce);  // nothing is parked yet
  CHECK(bridge.stop_recovery_.phase == 'q');
  host_millis += StopRecoveryProtocol::READ_WINDOW_MS - 1;
  bridge.update();
  CHECK(bridge.stop_recovery_.reading());
  // Abandoned recovery: reads stop, controls stay held.
  host_millis += 1;
  bridge.update();
  CHECK(bridge.recovery_held());
  CHECK(!bridge.recovery_can_process());
  CHECK(proof.state.find("\"m\":\"h\"") != std::string::npos);
  CHECK(proof.state.find("\"parked\"") != std::string::npos);
  const auto state = stopped_sample();
  bridge.vehicle_->correlated_charge_state_callback_(state);
  CHECK(bridge.stop_recovery_.sequence == 0);
  bridge.request_stop_recovery("commit:" + nonce);
  CHECK(bridge.recovery_held());
  bridge.request_stop_recovery("read:" + std::string(32, 'b'));
  CHECK(!bridge.stop_recovery_.reading());

  // The same nonce opens one more window, which still needs two new answers.
  bridge.request_stop_recovery("read:" + nonce);
  CHECK(bridge.stop_recovery_.phase == 'q');
  CHECK(proof.state.find("\"parked\"") == std::string::npos);
  bridge.update();
  CHECK(bridge.stop_recovery_.reading());
  host_millis += 2000;
  bridge.vehicle_->correlated_charge_state_callback_(state);
  bridge.request_stop_recovery("commit:" + nonce);
  CHECK(bridge.recovery_held());
  host_millis += 2000;
  bridge.vehicle_->correlated_charge_state_callback_(state);
  bridge.request_stop_recovery("commit:" + nonce);
  CHECK(!bridge.recovery_held());

  // An explicit hold is not a parked read, so it cannot be resumed by "read".
  bridge.request_stop_recovery("hold:" + nonce);
  bridge.request_stop_recovery("read:" + nonce);
  CHECK(bridge.stop_recovery_.phase == 'h');
  host_nvs_record.clear(); host_nvs_pending.clear();
}

int main() {
  command_outcomes();
  warnings_and_pairing();
  awake_probe_lifecycle();
  active_observations_expire();
  charge_port_edges();
  recovery_transaction();
  recovery_after_storage_loss();
  recovery_read_window();
  return test_summary();
}
