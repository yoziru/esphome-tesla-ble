// SPDX-License-Identifier: AGPL-3.0-only
// Optional PowerSync operational recovery adapter for the yoziru component.
#include "tesla_ble_vehicle.h"

#ifdef USE_POWERSYNC_BLE_RECOVERY
#include <esphome/core/application.h>
#include <esphome/core/log.h>
#include <esphome/components/json/json_util.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <nvs.h>

namespace esphome { namespace tesla_ble_vehicle {

void TeslaBLEVehicle::setup_stop_recovery_() {
  if (recovery_proof_ == nullptr) return;
  char boot[17];
  snprintf(boot, sizeof(boot), "%08x%08x", unsigned(esp_random()), unsigned(esp_random()));
  StopRecoveryStore stored;
  size_t size = sizeof(stored);
  nvs_handle_t handle;
  if (nvs_open("powersync_r2", NVS_READWRITE, &handle) != ESP_OK) {
    stored.magic = 0;
  } else {
    auto result = nvs_get_blob(handle, "recovery", &stored, &size);
    // ESPHome can erase the NVS partition before component setup. An absent
    // record cannot tell a first boot from a previously held bridge.
    if (result != ESP_OK || size != sizeof(stored)) stored.magic = 0;
    nvs_close(handle);
  }
  recovery_last_poll_ = recovery_read_started_ = millis();
  recovery_ready_ms_ = esp_timer_get_time() / 1000 + 2000;
  stop_recovery_.load(stored, boot);
  if (stop_recovery_.locked() && vin_ != stop_recovery_.saved.vin) stop_recovery_.held();
  publish_stop_recovery_();
}

bool TeslaBLEVehicle::persist_stop_recovery_() {
  nvs_handle_t handle;
  if (nvs_open("powersync_r2", NVS_READWRITE, &handle) != ESP_OK) return false;
  bool saved = nvs_set_blob(handle, "recovery", &stop_recovery_.saved, sizeof(stop_recovery_.saved)) == ESP_OK
      && nvs_commit(handle) == ESP_OK;
  nvs_close(handle);
  return saved;
}

void TeslaBLEVehicle::publish_stop_recovery_() {
  if (recovery_proof_ == nullptr) return;
  const auto &p = stop_recovery_;
  auto value = json::build_json([&](JsonObject root) {
    root["v"] = 2; root["b"] = p.boot; root["o"] = p.saved.previous_boot;
    root["n"] = p.saved.nonce; root["g"] = p.saved.generation;
    root["m"] = std::string(1, p.phase); root["i"] = vin_;
    root["s"] = p.sequence; root["t"] = p.sample_ms;
    if (recovery_hold_unsaved_) root["unsaved"] = true;
    if (recovery_reads_parked_) root["parked"] = true;
    if (p.zero_samples == 2 && (p.phase == 'v' || p.phase == 'r')) {
      root["a"] = 0; root["w"] = 0; root["c"] = std::string(1, p.stopped_state);
    }
  });
  if (value.size() <= 255) recovery_proof_->publish_state(value);
}

void TeslaBLEVehicle::request_stop_recovery(const std::string &request) {
  if (recovery_proof_ == nullptr || vin_.size() != 17) return;
  auto colon = request.find(':');
  if (colon == std::string::npos) return;
  const auto action = request.substr(0, colon), nonce = request.substr(colon+1);
  if (!recovery_hex(nonce, 32)) return;
  if (action == "prepare") {
    if (!stop_recovery_.prepare(nonce)) return;
    vin_.copy(stop_recovery_.saved.vin, 17); stop_recovery_.saved.vin[17] = 0;
    if (!persist_stop_recovery_()) {
      stop_recovery_.held();
      // Controls are already held, so say so, but mark the hold as not durable.
      recovery_hold_unsaved_ = true;
      publish_stop_recovery_();
      return;
    }
    recovery_hold_unsaved_ = false;
    publish_stop_recovery_();
    // No old library retries or fragment writes may progress after prepare.
    // The new process loads the durable read-only hold before controls run.
    this->set_timeout("ps_recovery_reboot", 100, []() { App.safe_reboot(); });
  } else if (nonce == stop_recovery_.saved.nonce && action == "commit"
             && stop_recovery_.can_release(nonce, esp_timer_get_time() / 1000)) {
    stop_recovery_.saved.locked = false;
    if (!persist_stop_recovery_()) {
      stop_recovery_.saved.locked = true;
      stop_recovery_.held(); publish_stop_recovery_(); return;
    }
    stop_recovery_.released(); publish_stop_recovery_();
  } else if (nonce == stop_recovery_.saved.nonce && action == "hold") {
    stop_recovery_.held();
    recovery_reads_parked_ = false;
    // Controls stop now. Until the hold is durable a reboot would load the
    // released record, so it is published as unsaved and the write retried.
    recovery_hold_unsaved_ = !persist_stop_recovery_();
    publish_stop_recovery_();
  } else if (nonce == stop_recovery_.saved.nonce && action == "read"
             && stop_recovery_.locked() && recovery_reads_parked_) {
    // Another bounded read window for the same saved generation. Release still
    // needs two new vehicle answers.
    recovery_reads_parked_ = false;
    recovery_read_started_ = millis();
    recovery_ready_ms_ = esp_timer_get_time() / 1000 + 2000;
    stop_recovery_.resume_reading();
    publish_stop_recovery_();
  }
}

void TeslaBLEVehicle::poll_stop_recovery_() {
  if (recovery_hold_unsaved_) {
    if (millis()-recovery_last_poll_ < 2000) return;
    recovery_last_poll_ = millis();
    recovery_hold_unsaved_ = !persist_stop_recovery_();
    if (!recovery_hold_unsaved_) publish_stop_recovery_();
    return;
  }
  if (recovery_held() && stop_recovery_.reading()
      && millis()-recovery_read_started_ >= StopRecoveryProtocol::READ_WINDOW_MS) {
    // These polls can wake the car, so do not leave them running after an
    // abandoned recovery. Controls stay held; "read" or "prepare" restarts.
    stop_recovery_.held();
    recovery_reads_parked_ = true;
    ESP_LOGW("powersync_recovery", "No release within the read window; hold kept, vehicle reads stopped");
    publish_stop_recovery_();
    return;
  }
  if (!recovery_held() || !stop_recovery_.reading() || !vehicle_ || !is_connected()
      || key_rejected_ || vehicle_->pending_command_count() || millis()-recovery_last_poll_ < 2000) return;
  recovery_last_poll_ = millis();
  // This is the only new work allowed while locked. The library reports the
  // charge state through the separate recovery callback only when it is the
  // authenticated answer to this request. Explicit operator recovery may wake.
  vehicle_->charge_state_poll(TeslaBLE::WakePolicy::WAKE_IF_NEEDED);
}

void TeslaBLEVehicle::read_stop_recovery_sample_(const CarServer_ChargeState &charge) {
  const uint64_t now_ms = esp_timer_get_time() / 1000;
  if (!stop_recovery_.reading() || now_ms < recovery_ready_ms_) return;
  const bool complete = charge.has_charging_state
      && charge.which_optional_charger_actual_current == CarServer_ChargeState_charger_actual_current_tag
      && charge.which_optional_charger_power == CarServer_ChargeState_charger_power_tag;
  char stopped = '?';
  float current = NAN, power = NAN;
  if (complete) {
    current = charge.optional_charger_actual_current.charger_actual_current;
    power = charge.optional_charger_power.charger_power;
    switch (charge.charging_state.which_type) {
      case CarServer_ChargeState_ChargingState_Stopped_tag: stopped = 'S'; break;
      case CarServer_ChargeState_ChargingState_Complete_tag: stopped = 'C'; break;
      case CarServer_ChargeState_ChargingState_Disconnected_tag: stopped = 'D'; break;
      case CarServer_ChargeState_ChargingState_NoPower_tag: stopped = 'N'; break;
      default: break;
    }
  }
  if (stop_recovery_.sample(now_ms, complete, stopped, current, power)) publish_stop_recovery_();
}

}} // namespace esphome::tesla_ble_vehicle

#endif  // USE_POWERSYNC_BLE_RECOVERY
