#pragma once

#include <memory>
#include <optional>
#include <string>
#include <functional>
#include <esphome/components/ble_client/ble_client.h>
#include <esphome/components/esp32_ble_tracker/esp32_ble_tracker.h>
#include <esphome/components/binary_sensor/binary_sensor.h>
#include <esphome/components/sensor/sensor.h>
#include <esphome/components/text_sensor/text_sensor.h>
#include <esphome/components/button/button.h>
#include <esphome/components/switch/switch.h>
#include <esphome/components/number/number.h>
#include <esphome/components/lock/lock.h>
#include <esphome/components/cover/cover.h>
#include <esphome/components/climate/climate.h>
#include <esphome/components/select/select.h>
#include <esphome/core/component.h>
#include <esphome/core/automation.h>
#include <esphome/core/preferences.h>

#include "ble_adapter_impl.h"
#include "connection_reset_policy.h"
#include "seat_climate_policy.h"
#include "storage_adapter_impl.h"
#include <polling_policy.h>
#include <vehicle.h>
#include "vehicle_state_manager.h"
#ifdef USE_POWERSYNC_BLE_RECOVERY
#include "powersync_recovery_policy.h"
#endif

namespace esphome {
namespace tesla_ble_vehicle {

namespace espbt = esphome::esp32_ble_tracker;

static const char *const TAG = "tesla_ble_vehicle";
constexpr int DEFAULT_CHARGING_AMPS_MAX = 32;
constexpr int MIN_CHARGING_LIMIT = 50;
constexpr int MAX_CHARGING_LIMIT = 100;

// Tesla BLE service UUIDs
static const char *const SERVICE_UUID = "00000211-b2d1-43f0-9b88-960cebf8b91e";
static const char *const READ_UUID = "00000213-b2d1-43f0-9b88-960cebf8b91e";
static const char *const WRITE_UUID = "00000212-b2d1-43f0-9b88-960cebf8b91e";

/**
 * @brief Main Tesla BLE Vehicle component
 * 
 * This is the main component that coordinates all Tesla BLE operations.
 * It uses specialized managers for different aspects of the communication.
 * 
 * Sensor registration is done via generic methods:
 *   - set_binary_sensor(id, sensor)
 *   - set_sensor(id, sensor)
 *   - set_text_sensor(id, sensor)
 * 
 * This allows adding new sensors purely in Python without C++ changes.
 */
class TeslaBLEVehicle : public PollingComponent, public ble_client::BLEClientNode {
public:
    TeslaBLEVehicle();
    ~TeslaBLEVehicle() = default;

    // ESPHome component lifecycle
    void setup() override;
    void loop() override;
    void update() override;
    void dump_config() override;

#ifdef USE_POWERSYNC_BLE_RECOVERY
    void set_recovery_proof(text_sensor::TextSensor *sensor) { recovery_proof_ = sensor; }
    void request_stop_recovery(const std::string &request);
    bool recovery_held() const { return recovery_proof_ != nullptr && stop_recovery_.locked(); }
    bool recovery_can_process() const { return !recovery_held() || stop_recovery_.reading(); }
#else
    static constexpr bool recovery_held() { return false; }
    static constexpr bool recovery_can_process() { return true; }
#endif

    // BLE event handling
    void gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                           esp_ble_gattc_cb_param_t *param) override;

    // ==========================================================================
    // Configuration setters
    // ==========================================================================
    void set_vin(const char *vin);
    void set_role(const std::string &role);
    void set_charging_amps_max(int amps_max);
    
    // Polling interval setters
    void set_vcsec_poll_interval(uint32_t interval_ms);
    void set_infotainment_poll_interval_awake(uint32_t interval_ms);
    void set_infotainment_poll_interval_active(uint32_t interval_ms);
    void set_infotainment_sleep_timeout(uint32_t interval_ms);

    // ==========================================================================
    // Generic sensor setters - delegates to state manager
    // These are the primary interface for Python codegen
    // ==========================================================================
    void set_binary_sensor(const std::string& id, binary_sensor::BinarySensor* sensor);
    void set_sensor(const std::string& id, sensor::Sensor* sensor);
    void set_charger_power_force_report(bool enabled) {
      state_manager_.set_charger_power_force_report(enabled);
    }
    void set_text_sensor(const std::string& id, text_sensor::TextSensor* sensor);

    // ==========================================================================
    // Control setters (switches and numbers need special handling)
    // ==========================================================================
    void set_charging_switch(switch_::Switch *sw);
    void set_steering_wheel_heat_switch(switch_::Switch *sw);
    void set_sentry_mode_switch(switch_::Switch *sw);
    void set_charging_amps_number(number::Number *number);
    void set_charging_limit_number(number::Number *number);

    // ==========================================================================
    // Lock, Cover, and Climate setters
    // ==========================================================================
    void set_doors_lock(lock::Lock *lck);
    void set_charge_port_latch_lock(lock::Lock *lck);
    void set_trunk_cover(cover::Cover *cvr);
    void set_frunk_cover(cover::Cover *cvr);
    void set_windows_cover(cover::Cover *cvr);
    void set_charge_port_door_cover(cover::Cover *cvr);
    void set_sunroof_cover(cover::Cover *cvr);
    void set_climate(climate::Climate *clm);
    void set_seat_select(int seat, select::Select *sel);
    void set_cabin_protection_select(select::Select *sel);
    void set_cabin_temperature_select(select::Select *sel);

    // ==========================================================================
    // Button setters
    // ==========================================================================
    void set_wake_button(button::Button *button);
    void set_pair_button(button::Button *button);
    void set_regenerate_key_button(button::Button *button);
    void set_force_update_button(button::Button *button);

    // ==========================================================================
    // Public vehicle actions
    // ==========================================================================
    int wake_vehicle();
    int start_pairing();
    int regenerate_key();
    void force_update();

    // Vehicle control actions
    int set_charging_state(bool charging);
    int set_charging_amps(int amps);
    int set_charging_limit(int limit);
    
    // Closure controls (VCSEC)
    void lock_vehicle();
    void unlock_vehicle();
    void open_trunk();
    void close_trunk();
    void open_frunk();
    void open_charge_port();
    void close_charge_port();
    void unlock_charge_port();
    void unlatch_driver_door();
    
    // HVAC controls (Infotainment)
    void set_climate_on(bool enable);
    void set_climate_temp(float temp);
    void set_climate_keeper(int mode);  // 0=Off, 1=On, 2=Dog, 3=Camp
    void set_bioweapon_mode(bool enable);
    void set_preconditioning_max(bool enable);  // Defrost
    void set_steering_wheel_heat(bool enable);
    void set_seat_climate(int seat, int level, bool cooling);
    void set_seat_auto(int seat, bool enable);
    void set_cabin_overheat_protection(int mode);  // 0=Off, 1=On, 2=Fan only
    void set_cabin_overheat_temperature(int level);  // 1=Low, 2=Medium, 3=High
    void set_sunroof_position(int percent);
    
    // Vehicle controls (Infotainment)
    void flash_lights();
    void honk_horn();
    void install_software_update();
    void cancel_software_update();
    void set_sentry_mode(bool enable);
    void vent_windows();
    void close_windows();
    
    // Command tracking sensors
    void set_last_command_text_sensor(text_sensor::TextSensor *sensor) { last_command_sensor_ = sensor; }
    void set_pairing_required_binary_sensor(binary_sensor::BinarySensor *sensor) {
      pairing_required_sensor_ = sensor;
      sensor->publish_state(key_rejected_);
    }

    // BLE connection state
    bool is_connected() const { return node_state == espbt::ClientState::ESTABLISHED; }
    uint16_t get_write_handle() const { return write_handle_; }

private:
#ifdef USE_POWERSYNC_BLE_RECOVERY
    StopRecoveryProtocol stop_recovery_;
    text_sensor::TextSensor *recovery_proof_{nullptr};
    uint64_t recovery_ready_ms_{0};
    uint32_t recovery_last_poll_{0};
    uint32_t recovery_read_started_{0};
    bool recovery_hold_unsaved_{false};
    bool recovery_reads_parked_{false};
    void setup_stop_recovery_();
    bool persist_stop_recovery_();
    void publish_stop_recovery_();
    void poll_stop_recovery_();
    void read_stop_recovery_sample_(const CarServer_ChargeState &state);
#else
    void setup_stop_recovery_() {}
    void poll_stop_recovery_() {}
#endif
    // Initialization helpers
    void initialize_managers();

    // Connection handlers
    void handle_connection_established();
    void handle_connection_lost();
    void handle_vehicle_status(const VCSEC_VehicleStatus &status);

    // Adapters & Managers
    std::shared_ptr<BleAdapterImpl> ble_adapter_;
    std::shared_ptr<StorageAdapterImpl> storage_adapter_;
    std::shared_ptr<::TeslaBLE::Vehicle> vehicle_;
    VehicleStateManager state_manager_{this};

    // Configuration
    std::string vin_;
    std::string role_;
    
    // Polling intervals
    uint32_t vcsec_poll_interval_{10000};
    
    // Polling state
    uint32_t last_vcsec_poll_{0};
    TeslaBLE::InfotainmentPollPolicy poll_policy_;
    bool probe_started_{false};
    bool was_asleep_{false};
    bool vehicle_status_known_{false};
    uint32_t last_vehicle_status_{0};
    uint32_t last_probe_{0};
    bool probe_poll_pending_{false};
    std::optional<uint32_t> last_charge_state_;
    std::optional<uint32_t> last_closures_state_;
    bool charge_port_known_{false};
    bool charge_port_open_{false};
    bool key_rejected_{false};
    binary_sensor::BinarySensor *pairing_required_sensor_{nullptr};
    ConnectionResetPolicy connection_reset_policy_;

    // BLE state
    espbt::ESPBTUUID service_uuid_;
    espbt::ESPBTUUID read_uuid_;
    espbt::ESPBTUUID write_uuid_;
    uint16_t read_handle_{0};
    uint16_t write_handle_{0};

    std::string last_rx_hex_;

    // Fallback until the vehicle reports its maximum.
    int configured_charging_amps_max_{DEFAULT_CHARGING_AMPS_MAX};

    uint32_t charging_amps_max_pref_hash_() const;
    void restore_charging_amps_max_();
    void save_charging_amps_max_(int max);

    // Command tracking
    void handle_command_result(const std::string &name, TeslaBLE::OperationResult result);
    void handle_key_not_paired();
    // Runs a library action and reports its outcome to the last-command
    // sensor. `send` receives the result callback to hand to the action.
    void track(const std::string &name,
               std::function<void(TeslaBLE::Command::OperationResultCallback)> send,
               std::function<void(bool)> on_result = nullptr);

    text_sensor::TextSensor *last_command_sensor_{nullptr};

    // Friends
    friend class VehicleStateManager;
};

// =============================================================================
// Generic Tesla Button - use DEFINE_TESLA_BUTTON macro for each button type
// =============================================================================

template<typename T> class WithParent : public T {
 public:
  void set_parent(TeslaBLEVehicle *parent) { parent_ = parent; }
 protected:
  TeslaBLEVehicle *parent_{nullptr};
};

using TeslaButtonBase = WithParent<button::Button>;

// Macro to define a Tesla button that calls a specific parent method
#define DEFINE_TESLA_BUTTON(ClassName, ParentMethod) \
    class ClassName : public TeslaButtonBase { \
    protected: \
        void press_action() override { if (parent_) parent_->ParentMethod(); } \
    };

// Define all button types using the macro
DEFINE_TESLA_BUTTON(TeslaWakeButton, wake_vehicle)
DEFINE_TESLA_BUTTON(TeslaPairButton, start_pairing)
DEFINE_TESLA_BUTTON(TeslaRegenerateKeyButton, regenerate_key)
DEFINE_TESLA_BUTTON(TeslaForceUpdateButton, force_update)
DEFINE_TESLA_BUTTON(TeslaFlashLightsButton, flash_lights)
DEFINE_TESLA_BUTTON(TeslaHonkHornButton, honk_horn)
DEFINE_TESLA_BUTTON(TeslaSoftwareUpdateInstallButton, install_software_update)
DEFINE_TESLA_BUTTON(TeslaSoftwareUpdateCancelButton, cancel_software_update)
DEFINE_TESLA_BUTTON(TeslaUnlatchDriverDoorButton, unlatch_driver_door)

// =============================================================================
// Generic Tesla Switch - use DEFINE_TESLA_SWITCH macro for each switch type
// =============================================================================

using TeslaSwitchBase = WithParent<switch_::Switch>;

// Macro to define a Tesla switch that calls a specific parent method with bool state.
#define DEFINE_TESLA_SWITCH(ClassName, ParentMethod) \
    class ClassName : public TeslaSwitchBase { \
    protected: \
        void write_state(bool state) override { \
            if (parent_) parent_->ParentMethod(state); \
        } \
    };

// Define all switch types using the macro
DEFINE_TESLA_SWITCH(TeslaChargingSwitch, set_charging_state)
DEFINE_TESLA_SWITCH(TeslaSteeringWheelHeatSwitch, set_steering_wheel_heat)
DEFINE_TESLA_SWITCH(TeslaSentryModeSwitch, set_sentry_mode)

class TeslaChargingAmpsNumber : public WithParent<number::Number> {
protected:
    void control(float value) override;
};

class TeslaChargingLimitNumber : public WithParent<number::Number> {
protected:
    void control(float value) override;
};

// =============================================================================
// Lock classes - combined sensor + control for doors and charge port
// =============================================================================

using TeslaLockBase = WithParent<lock::Lock>;

class TeslaDoorsLock : public TeslaLockBase {
protected:
    void control(const lock::LockCall &call) override;
};

class TeslaChargePortLatchLock : public TeslaLockBase {
protected:
    void control(const lock::LockCall &call) override;
};

// =============================================================================
// Cover classes - combined sensor + control for trunk, frunk, windows
// =============================================================================

class TeslaCoverBase : public WithParent<cover::Cover> {
 public:
  cover::CoverTraits get_traits() override;
};

class TeslaTrunkCover : public TeslaCoverBase {
protected:
    void control(const cover::CoverCall &call) override;
};

class TeslaFrunkCover : public TeslaCoverBase {
protected:
    void control(const cover::CoverCall &call) override;
};

class TeslaWindowsCover : public TeslaCoverBase {
protected:
    void control(const cover::CoverCall &call) override;
};

class TeslaChargePortDoorCover : public TeslaCoverBase {
protected:
    void control(const cover::CoverCall &call) override;
};

// Sunroof supports absolute position (0-100% open), unlike the binary covers.
class TeslaSunroofCover : public TeslaCoverBase {
protected:
    cover::CoverTraits get_traits() override;
    void control(const cover::CoverCall &call) override;
};

// =============================================================================
// Select classes - seat climate and cabin overheat protection
// =============================================================================

// One seat control: Off, heat levels, cool levels (ventilated seats) and Auto
// (front seats). Options are declared by the SELECTS definitions in
// __init__.py in the canonical order from seat_climate_policy.h.
class TeslaSeatClimateSelect : public WithParent<select::Select> {
 public:
  void set_seat(int seat) { seat_ = seat; }
  void set_cooling_supported(bool supported) { cooling_supported_ = supported; }
  void set_auto_supported(bool supported) { auto_supported_ = supported; }
  bool cooling_supported() const { return cooling_supported_; }
  bool auto_supported() const { return auto_supported_; }

 protected:
  void control(size_t index) override;
  int seat_{0};
  bool cooling_supported_{false};
  bool auto_supported_{false};
};

class TeslaCabinProtectionSelect : public WithParent<select::Select> {
 protected:
  void control(size_t index) override;
};

class TeslaCabinTemperatureSelect : public WithParent<select::Select> {
 protected:
  void control(size_t index) override;
};

// =============================================================================
// Climate class - HVAC control with temperature
// =============================================================================

class TeslaClimate : public WithParent<climate::Climate> {
public:
    TeslaClimate();
    climate::ClimateTraits traits() override;
    void control(const climate::ClimateCall &call) override;
    
    // Called by state manager to update current state
    void update_state(bool is_on, float current_temp, float target_temp);
};

// =============================================================================
// Action classes for automation
// =============================================================================

template<typename... Ts> class WakeAction : public Action<Ts...> {
public:
    WakeAction(TeslaBLEVehicle *parent) : parent_(parent) {}
    void play(Ts... x) override { parent_->wake_vehicle(); }
protected:
    TeslaBLEVehicle *parent_;
};

template<typename... Ts> class PairAction : public Action<Ts...> {
public:
    PairAction(TeslaBLEVehicle *parent) : parent_(parent) {}
    void play(Ts... x) override { parent_->start_pairing(); }
protected:
    TeslaBLEVehicle *parent_;
};

template<typename... Ts> class RegenerateKeyAction : public Action<Ts...> {
public:
    RegenerateKeyAction(TeslaBLEVehicle *parent) : parent_(parent) {}
    void play(Ts... x) override { parent_->regenerate_key(); }
protected:
    TeslaBLEVehicle *parent_;
};

template<typename... Ts> class ForceUpdateAction : public Action<Ts...> {
public:
    ForceUpdateAction(TeslaBLEVehicle *parent) : parent_(parent) {}
    void play(Ts... x) override { parent_->force_update(); }
protected:
    TeslaBLEVehicle *parent_;
};

template<typename... Ts> class SetChargingAction : public Action<Ts...> {
public:
    SetChargingAction(TeslaBLEVehicle *parent) : parent_(parent) {}
    void set_state(esphome::TemplatableValue<bool, Ts...> state) { state_ = state; }
    void play(Ts... x) override {
        bool state = state_.value(x...);
        parent_->set_charging_state(state);
    }
protected:
    TeslaBLEVehicle *parent_;
    esphome::TemplatableValue<bool, Ts...> state_;
};

template<typename... Ts> class SetChargingAmpsAction : public Action<Ts...> {
public:
    SetChargingAmpsAction(TeslaBLEVehicle *parent) : parent_(parent) {}
    void set_amps(esphome::TemplatableValue<int, Ts...> amps) { amps_ = amps; }
    void play(Ts... x) override {
        int amps = amps_.value(x...);
        parent_->set_charging_amps(amps);
    }
protected:
    TeslaBLEVehicle *parent_;
    esphome::TemplatableValue<int, Ts...> amps_;
};

template<typename... Ts> class SetChargingLimitAction : public Action<Ts...> {
public:
    SetChargingLimitAction(TeslaBLEVehicle *parent) : parent_(parent) {}
    void set_limit(esphome::TemplatableValue<int, Ts...> limit) { limit_ = limit; }
    void play(Ts... x) override {
        int limit = limit_.value(x...);
        parent_->set_charging_limit(limit);
    }
protected:
    TeslaBLEVehicle *parent_;
    esphome::TemplatableValue<int, Ts...> limit_;
};

} // namespace tesla_ble_vehicle
} // namespace esphome
