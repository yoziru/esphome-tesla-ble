#include "vehicle_state_manager.h"
#include <state_text.h>
#include "tesla_ble_vehicle.h"
#ifdef USE_API
#include <esphome/components/api/api_server.h>
#endif
#include <esphome/core/helpers.h>
#include <cmath>
#include <algorithm>
#include <cinttypes>
#include <cstdio>

namespace esphome {
namespace tesla_ble_vehicle {

VehicleStateManager::VehicleStateManager(TeslaBLEVehicle* parent)
    : parent_(parent) {
    // -1 means "not reported yet" for seat levels.
    std::fill(std::begin(seat_heat_levels_), std::end(seat_heat_levels_), -1);
    std::fill(std::begin(seat_cool_levels_), std::end(seat_cool_levels_), -1);
}

// =============================================================================
// Generic sensor setters/getters
// =============================================================================

void VehicleStateManager::set_binary_sensor(const std::string& id, binary_sensor::BinarySensor* sensor) {
    if (sensor == nullptr) {
        return;
    }
    binary_sensors_[id] = sensor;
    ESP_LOGD(STATE_MANAGER_TAG, "Registered binary sensor: %s", id.c_str());
}

void VehicleStateManager::set_sensor(const std::string& id, sensor::Sensor* sensor) {
    if (sensor == nullptr) {
        return;
    }
    sensors_[id] = sensor;
    ESP_LOGD(STATE_MANAGER_TAG, "Registered sensor: %s", id.c_str());
}

void VehicleStateManager::set_text_sensor(const std::string& id, text_sensor::TextSensor* sensor) {
    if (sensor == nullptr) {
        return;
    }
    text_sensors_[id] = sensor;
    ESP_LOGD(STATE_MANAGER_TAG, "Registered text sensor: %s", id.c_str());
}

binary_sensor::BinarySensor* VehicleStateManager::get_binary_sensor(const std::string& id) {
    auto it = binary_sensors_.find(id);
    return (it != binary_sensors_.end()) ? it->second : nullptr;
}

sensor::Sensor* VehicleStateManager::get_sensor(const std::string& id) {
    auto it = sensors_.find(id);
    return (it != sensors_.end()) ? it->second : nullptr;
}

text_sensor::TextSensor* VehicleStateManager::get_text_sensor(const std::string& id) {
    auto it = text_sensors_.find(id);
    return (it != text_sensors_.end()) ? it->second : nullptr;
}

// Const versions
const binary_sensor::BinarySensor* VehicleStateManager::get_binary_sensor(const std::string& id) const {
    auto it = binary_sensors_.find(id);
    return (it != binary_sensors_.end()) ? it->second : nullptr;
}

// =============================================================================
// Helper methods for publishing by ID
// =============================================================================

bool VehicleStateManager::publish_binary_sensor(const std::string& id, bool state) {
    auto* sensor = get_binary_sensor(id);
    return sensor != nullptr && publish_sensor_state(sensor, state);
}

bool VehicleStateManager::publish_sensor(const std::string& id, float state, bool force_report) {
    auto* sensor = get_sensor(id);
    if (sensor != nullptr && force_report) {
        sensor->publish_state(state);
        return true;
    }
    return sensor != nullptr && publish_sensor_state(sensor, state);
}

bool VehicleStateManager::publish_text_sensor(const std::string& id, const std::string& state) {
    auto* sensor = get_text_sensor(id);
    return sensor != nullptr && publish_sensor_state(sensor, state);
}

// =============================================================================
// VCSEC State Updates
// =============================================================================

void VehicleStateManager::update_vehicle_status(const VCSEC_VehicleStatus& status) {
    ESP_LOGD(STATE_MANAGER_TAG, "Updating vehicle status");
    
    update_sleep_status(status.vehicleSleepStatus);
    update_lock_status(status.vehicleLockState);
    update_user_presence(status.userPresence);
    
    // Update charge flap if present (from closure statuses)
    if (status.has_closureStatuses) {
        bool flap_open = (status.closureStatuses.chargePort == VCSEC_ClosureState_E_CLOSURESTATE_OPEN);
        update_charge_flap_open(flap_open);
    }
}

void VehicleStateManager::update_sleep_status(VCSEC_VehicleSleepStatus_E status) {
    auto asleep = TeslaBLE::state_text::sleep_status(static_cast<int>(status));
    if (asleep.has_value()) {
        update_asleep(asleep.value());
    } else {
        set_sensor_available(get_binary_sensor("asleep"), false);
    }
}

void VehicleStateManager::update_lock_status(VCSEC_VehicleLockState_E status) {
    auto unlocked = TeslaBLE::state_text::lock_status(static_cast<int>(status));
    if (unlocked.has_value()) {
        update_unlocked(unlocked.value());
    }
}

void VehicleStateManager::update_user_presence(VCSEC_UserPresence_E presence) {
    auto present = TeslaBLE::state_text::user_presence(static_cast<int>(presence));
    if (present.has_value()) {
        update_user_present(present.value());
    } else {
        set_sensor_available(get_binary_sensor("user_present"), false);
    }
}

// =============================================================================
// CarServer State Updates
// =============================================================================

// The car's charge schedule (Tesla app > Schedule): the window that applies now or next, as "HH:MM",
// or "none" when the car has no enabled schedule. Lets a charge controller tell a stop the schedule
// asked for from one it may undo.
void VehicleStateManager::update_charge_schedule_state(const CarServer_ChargeScheduleState& schedule_state) {
    auto clock_time = [](int32_t minutes) {
        char text[6];
        std::snprintf(text, sizeof(text), "%02d:%02d", static_cast<int>((minutes / 60) % 24), static_cast<int>(minutes % 60));
        return std::string(text);
    };
    if (!schedule_state.which_optional_charge_schedule_window) {
        ESP_LOGD(STATE_MANAGER_TAG, "Charge schedule: no window");
        publish_text_sensor("charge_schedule_start", "none");
        publish_text_sensor("charge_schedule_end", "none");
        publish_text_sensor("charge_schedule_days", "none");
        return;
    }
    const auto& window = schedule_state.optional_charge_schedule_window.charge_schedule_window;
    ESP_LOGD(STATE_MANAGER_TAG,
             "Charge schedule window: enabled=%d days=0x%02x start_enabled=%d start=%d end_enabled=%d end=%d one_time=%d",
             window.enabled, static_cast<unsigned>(window.days_of_week), window.start_enabled,
             static_cast<int>(window.start_time), window.end_enabled, static_cast<int>(window.end_time), window.one_time);
    publish_text_sensor("charge_schedule_start",
                        window.enabled && window.start_enabled ? clock_time(window.start_time) : "none");
    publish_text_sensor("charge_schedule_end",
                        window.enabled && window.end_enabled ? clock_time(window.end_time) : "none");
    // Tesla's day bits: Sunday = 1, Monday = 2 ... Saturday = 64.
    static const char *const DAY_NAMES[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    std::string days;
    for (int day = 0; day < 7; day++) {
        if (window.days_of_week & (1 << day)) {
            days += (days.empty() ? "" : ",") + std::string(DAY_NAMES[day]);
        }
    }
    publish_text_sensor("charge_schedule_days", window.enabled && !days.empty() ? days : "none");
}

void VehicleStateManager::update_charge_state(const CarServer_ChargeState& charge_state) {
    ESP_LOGD(STATE_MANAGER_TAG, "Updating charge state");
    
    // Update charging status and charging state text
    if (charge_state.has_charging_state) {
        const bool was_charging = is_charging_;
        const bool new_charging_state = TeslaBLE::state_text::is_charging(charge_state.charging_state.which_type);
        
        ESP_LOGD(STATE_MANAGER_TAG, "Charging state check: was=%s, new=%s, state_type=%d", 
                 was_charging ? "ON" : "OFF", 
                 new_charging_state ? "ON" : "OFF",
                 charge_state.charging_state.which_type);
        
        is_charging_ = new_charging_state;
        
        // Sync charging switch with vehicle state
        if (charging_switch_ && (!charging_switch_->has_state() || charging_switch_->state != is_charging_)) {
            ESP_LOGD(STATE_MANAGER_TAG, "Syncing charging switch to vehicle state: %s", is_charging_ ? "ON" : "OFF");
            publish_sensor_state(charging_switch_, is_charging_);
        }
        
        if (was_charging != is_charging_) {
            ESP_LOGD(STATE_MANAGER_TAG, "Charging state changed: %s", is_charging_ ? "ON" : "OFF");
        }
        
        // Update text sensors
        publish_text_sensor("charging_state", TeslaBLE::state_text::charging_state(charge_state.charging_state.which_type));
        publish_text_sensor("iec61851_state", TeslaBLE::state_text::iec61851_state(charge_state.charging_state.which_type));
        
        // Update charger connected binary sensor
        const bool charger_connected = TeslaBLE::state_text::charger_connected(charge_state.charging_state.which_type);
        publish_binary_sensor("charger", charger_connected);
    }
    
    // Update battery level
    if (charge_state.which_optional_battery_level) {
        const float battery_level = static_cast<float>(charge_state.optional_battery_level.battery_level);
        if (battery_level >= 0.0f && battery_level <= 100.0f && std::isfinite(battery_level)) {
            if (publish_sensor("battery_level", battery_level)) {
                ESP_LOGI(STATE_MANAGER_TAG, "Updating battery level to %.1f%%", battery_level);
            }
        }
    }
    
    // Update charger power - prefer native kW value from vehicle
    if (charge_state.which_optional_charger_power) {
        const float power_kw = static_cast<float>(charge_state.optional_charger_power.charger_power);
        if (power_kw >= 0.0f && power_kw <= 500.0f && std::isfinite(power_kw)) {
            // Only opted-in raw receipt callbacks need confirmed unchanged power.
            publish_sensor("charger_power", power_kw, charger_power_force_report_);
        }
    }
#if !__has_include(<charging_power.h>)
    // Without phase detection, use reported power rather than raw phase counts.
    const bool disconnected = charge_state.has_charging_state &&
        charge_state.charging_state.which_type == CarServer_ChargeState_ChargingState_Disconnected_tag;
    const bool dc = charge_state.which_optional_fast_charger_present &&
        charge_state.optional_fast_charger_present.fast_charger_present;
    const auto reported = charge_state.optional_charger_power.charger_power;
    publish_sensor("charger_power_estimated", disconnected ? 0.0f :
        (!dc && charge_state.which_optional_charger_power && reported >= 0 && reported <= 500 ?
         static_cast<float>(reported) : NAN));
#endif
    
    // Update range (battery_range is in miles)
    if (charge_state.which_optional_battery_range) {
        const float range = charge_state.optional_battery_range.battery_range;
        if (range >= 0.0f && range <= 500.0f && std::isfinite(range)) {
            publish_sensor("range", range);
        }
    }
    
    // Update energy added (kWh)
    if (charge_state.which_optional_charge_energy_added) {
        const float energy = charge_state.optional_charge_energy_added.charge_energy_added;
        if (energy >= 0.0f && std::isfinite(energy)) {
            publish_sensor("energy_added", energy);
        }
    }
    
    // Update time to full charge (minutes)
    if (charge_state.which_optional_minutes_to_full_charge) {
        const float minutes = static_cast<float>(charge_state.optional_minutes_to_full_charge.minutes_to_full_charge);
        if (minutes >= 0.0f && std::isfinite(minutes)) {
            publish_sensor("time_to_full", minutes);
        }
    }
    
    // Update charger voltage
    if (charge_state.which_optional_charger_voltage) {
        const float voltage = static_cast<float>(charge_state.optional_charger_voltage.charger_voltage);
        if (voltage >= 0.0f && voltage <= 600.0f && std::isfinite(voltage)) {
            publish_sensor("charger_voltage", voltage);
        }
    }
    
    // Update charger current
    if (charge_state.which_optional_charger_actual_current) {
        const float current = static_cast<float>(charge_state.optional_charger_actual_current.charger_actual_current);
        if (current >= 0.0f && current <= 100.0f && std::isfinite(current)) {
            publish_sensor("charger_current", current);
        }
    }

// Update EVSE max current (what the charger can theoretically provide)
    if (charge_state.which_optional_charger_pilot_current) {
        const float pilot_current = static_cast<float>(charge_state.optional_charger_pilot_current.charger_pilot_current);
        if (pilot_current >= 0.0f && pilot_current <= 100.0f && std::isfinite(pilot_current)) {
            publish_sensor("evse_max_current", pilot_current);
        }
    }

    // Update vehicle max acceptable charge current (onboard charger limit)
    if (charge_state.which_optional_charge_current_request_max) {
        const int32_t max_amps = charge_state.optional_charge_current_request_max.charge_current_request_max;
        if (max_amps > 0 && max_amps <= 100) {
            publish_sensor("vehicle_max_charge_current", static_cast<float>(max_amps));
            if (max_amps != charging_amps_max_) {
                ESP_LOGI(STATE_MANAGER_TAG, "Received new max charging amps: %" PRId32 " A", max_amps);
                update_charging_amps_max(max_amps);
            }
        }
    }

    // Update charge current request (what the car is actively requesting from the EVSE)
    if (charge_state.which_optional_charge_current_request) {
        const int32_t request = charge_state.optional_charge_current_request.charge_current_request;
        if (request >= 0 && request <= 100) {
            publish_sensor("charge_current_request", static_cast<float>(request));
        }
    }

    ESP_LOGD(STATE_MANAGER_TAG, "charge_limit_reason which=%d actual=%" PRId32 " request=%" PRId32 " pilot=%" PRId32,
             charge_state.which_optional_charge_limit_reason,
             charge_state.optional_charger_actual_current.charger_actual_current,
             charge_state.optional_charge_current_request.charge_current_request,
             charge_state.optional_charger_pilot_current.charger_pilot_current);

    const bool appears_externally_limited = is_charging_ && charge_state.which_optional_charge_current_request &&
                                            ((charge_state.which_optional_charger_actual_current &&
                                              charge_state.optional_charger_actual_current.charger_actual_current + 1 <
                                                  charge_state.optional_charge_current_request.charge_current_request) ||
                                             (charge_state.which_optional_charger_pilot_current &&
                                              charge_state.optional_charger_pilot_current.charger_pilot_current <
                                                  charge_state.optional_charge_current_request.charge_current_request));

    // Publish charge limit reason as text sensor.
    // Some BLE responses omit charge_limit_reason even when charging is externally limited.
    if (charge_state.which_optional_charge_limit_reason) {
        const auto reason = charge_state.optional_charge_limit_reason.charge_limit_reason;
        publish_text_sensor("charge_limit_reason", TeslaBLE::state_text::charge_limit_reason(static_cast<int>(reason)));
    } else if (appears_externally_limited) {
        publish_text_sensor("charge_limit_reason", "ExternalLimit");
    } else {
        publish_text_sensor("charge_limit_reason", "Unknown");
    }
    
    // Update charging rate
    if (charge_state.which_optional_charge_rate_mph) {
        const float rate_mph = static_cast<float>(charge_state.optional_charge_rate_mph.charge_rate_mph);
        publish_sensor("charging_rate", rate_mph);
    }

    // Update charging amps (set to charging amp setpoint)
    if (charge_state.which_optional_charge_current_request && charging_amps_number_) {
        const float amps = static_cast<float>(charge_state.optional_charge_current_request.charge_current_request);
        update_charging_amps(amps);
    }
    
    // Update charge limit
    if (charge_state.which_optional_charge_limit_soc && charging_limit_number_) {
        const float limit = static_cast<float>(charge_state.optional_charge_limit_soc.charge_limit_soc);
        update_charging_limit(limit);
    }
    
    // Update charge port door cover (physical door open/closed)
    if (charge_state.which_optional_charge_port_door_open) {
        const bool door_open = charge_state.optional_charge_port_door_open.charge_port_door_open;
        if (charge_port_door_cover_ != nullptr) {
            charge_port_door_cover_->position = door_open ? cover::COVER_OPEN : cover::COVER_CLOSED;
            charge_port_door_cover_->publish_state();
        }
    }
    
    // Keep raw phases for diagnostics.
    if (charge_state.which_optional_charger_phases) {
        const float phases = static_cast<float>(charge_state.optional_charger_phases.charger_phases);
        publish_sensor("charger_phases", phases);
    }

    // Update charge port latch lock (cable latch engaged/disengaged)
    if (charge_state.has_charge_port_latch) {
        // Engaged = locked (cable secured), Disengaged = unlocked (cable can be removed)
        const bool latch_engaged = (charge_state.charge_port_latch.which_type == CarServer_ChargePortLatchState_Engaged_tag);
        const bool latch_disengaged = (charge_state.charge_port_latch.which_type == CarServer_ChargePortLatchState_Disengaged_tag);
        if (charge_port_latch_lock_ != nullptr && (latch_engaged || latch_disengaged)) {
            auto new_state = latch_engaged ? lock::LOCK_STATE_LOCKED : lock::LOCK_STATE_UNLOCKED;
            if (charge_port_latch_lock_->state != new_state) {
                charge_port_latch_lock_->publish_state(new_state);
                ESP_LOGD(STATE_MANAGER_TAG, "Charge port latch: %s", latch_engaged ? "ENGAGED (locked)" : "DISENGAGED (unlocked)");
            }
        }
    }

}

void VehicleStateManager::update_climate_state(const CarServer_ClimateState& climate_state) {
    ESP_LOGD(STATE_MANAGER_TAG, "Updating climate state");
    // Inside temperature (used internally for climate entity)
    if (climate_state.which_optional_inside_temp_celsius) {
        const float temp = climate_state.optional_inside_temp_celsius.inside_temp_celsius;
        if (temp >= -40.0f && temp <= 60.0f && std::isfinite(temp)) {
            current_inside_temp_ = temp;
        }
    }
    
    // Outside temperature
    if (climate_state.which_optional_outside_temp_celsius) {
        const float temp = climate_state.optional_outside_temp_celsius.outside_temp_celsius;
        if (temp >= -50.0f && temp <= 60.0f && std::isfinite(temp)) {
            publish_sensor("outside_temp", temp);
        }
    }
    
    // Driver temperature setting (used for climate entity target temp)
    if (climate_state.which_optional_driver_temp_setting) {
        const float temp = climate_state.optional_driver_temp_setting.driver_temp_setting;
        if (temp >= 15.0f && temp <= 30.0f && std::isfinite(temp)) {
            target_temp_ = temp;
        }
    }
    
    // Climate on status (used internally for climate entity)
    if (climate_state.which_optional_is_climate_on) {
        climate_on_ = climate_state.optional_is_climate_on.is_climate_on;
    }
    
    // Steering wheel heater - sync switch state from vehicle
    if (climate_state.which_optional_steering_wheel_heater && steering_wheel_heat_switch_ != nullptr) {
        const bool heater_on = climate_state.optional_steering_wheel_heater.steering_wheel_heater;
        if (!steering_wheel_heat_switch_->has_state() || steering_wheel_heat_switch_->state != heater_on) {
            ESP_LOGD(STATE_MANAGER_TAG, "Syncing steering wheel heat switch to vehicle state: %s", heater_on ? "ON" : "OFF");
            publish_sensor_state(steering_wheel_heat_switch_, heater_on);
        }
    }
    
    // Update climate entity with current state
    if (auto* tesla_climate = static_cast<TeslaClimate*>(climate_)) {
        tesla_climate->update_state(climate_on_, current_inside_temp_, target_temp_);
    }

    update_seat_climate_state(climate_state);
    update_cabin_protection_state(climate_state);
    update_steering_wheel_heat_mode(climate_state);
}

void VehicleStateManager::set_seat_select(int seat, select::Select* sel) {
    if (seat < 0 || seat >= 16) {
        ESP_LOGW(STATE_MANAGER_TAG, "Ignoring seat select for invalid seat %d", seat);
        return;
    }
    seat_selects_[seat] = sel;
}

int VehicleStateManager::seat_cool_level(int seat) const {
    return seat >= 0 && seat < 16 ? seat_cool_levels_[seat] : -1;
}

bool VehicleStateManager::seat_auto_supported(int seat) const {
    return seat >= 0 && seat < 16 && seat_auto_observed_[seat];
}

// Seats report each field only when fitted, so the reported value is also the
// capability signal; the level arrays start at -1 (not reported).
void VehicleStateManager::update_seat_climate_state(const CarServer_ClimateState& climate_state) {
    struct SeatField {
        pb_size_t which_heater;
        const int32_t* heater;
        pb_size_t which_cooler;
        const int32_t* cooler;
        pb_size_t which_auto;
        const bool* auto_mode;
        int seat;
    };
    const SeatField fields[] = {
        {climate_state.which_optional_seat_heater_left, &climate_state.optional_seat_heater_left.seat_heater_left,
         climate_state.which_optional_seat_fan_front_left, &climate_state.optional_seat_fan_front_left.seat_fan_front_left,
         climate_state.which_optional_auto_seat_climate_left, &climate_state.optional_auto_seat_climate_left.auto_seat_climate_left,
         static_cast<int>(TeslaBLE::SeatPosition::FRONT_LEFT)},
        {climate_state.which_optional_seat_heater_right, &climate_state.optional_seat_heater_right.seat_heater_right,
         climate_state.which_optional_seat_fan_front_right, &climate_state.optional_seat_fan_front_right.seat_fan_front_right,
         climate_state.which_optional_auto_seat_climate_right, &climate_state.optional_auto_seat_climate_right.auto_seat_climate_right,
         static_cast<int>(TeslaBLE::SeatPosition::FRONT_RIGHT)},
        {climate_state.which_optional_seat_heater_rear_left, &climate_state.optional_seat_heater_rear_left.seat_heater_rear_left,
         0, nullptr, 0, nullptr, static_cast<int>(TeslaBLE::SeatPosition::REAR_LEFT)},
        {climate_state.which_optional_seat_heater_rear_right, &climate_state.optional_seat_heater_rear_right.seat_heater_rear_right,
         0, nullptr, 0, nullptr, static_cast<int>(TeslaBLE::SeatPosition::REAR_RIGHT)},
        {climate_state.which_optional_seat_heater_rear_center, &climate_state.optional_seat_heater_rear_center.seat_heater_rear_center,
         0, nullptr, 0, nullptr, static_cast<int>(TeslaBLE::SeatPosition::REAR_CENTER)},
        {climate_state.which_optional_seat_heater_rear_left_back, &climate_state.optional_seat_heater_rear_left_back.seat_heater_rear_left_back,
         0, nullptr, 0, nullptr, static_cast<int>(TeslaBLE::SeatPosition::REAR_LEFT_BACK)},
        {climate_state.which_optional_seat_heater_rear_right_back, &climate_state.optional_seat_heater_rear_right_back.seat_heater_rear_right_back,
         0, nullptr, 0, nullptr, static_cast<int>(TeslaBLE::SeatPosition::REAR_RIGHT_BACK)},
        {climate_state.which_optional_seat_heater_third_row_left, &climate_state.optional_seat_heater_third_row_left.seat_heater_third_row_left,
         0, nullptr, 0, nullptr, static_cast<int>(TeslaBLE::SeatPosition::THIRD_ROW_LEFT)},
        {climate_state.which_optional_seat_heater_third_row_right, &climate_state.optional_seat_heater_third_row_right.seat_heater_third_row_right,
         0, nullptr, 0, nullptr, static_cast<int>(TeslaBLE::SeatPosition::THIRD_ROW_RIGHT)},
    };

    for (const auto& field : fields) {
        auto* seat_select = seat_selects_[field.seat];
        if (seat_select == nullptr) {
            continue;
        }
        auto* tesla_select = static_cast<TeslaSeatClimateSelect*>(seat_select);
        const bool cooling_supported = tesla_select->cooling_supported();
        const bool auto_supported = tesla_select->auto_supported();
        if (field.which_heater) {
            seat_heat_levels_[field.seat] = *field.heater;
        }
        if (field.which_cooler) {
            seat_cool_levels_[field.seat] = *field.cooler;
        }
        if (field.which_auto) {
            seat_auto_observed_[field.seat] = true;
            seat_auto_modes_[field.seat] = *field.auto_mode;
        }
        const int index = seat_climate_option_index(seat_heat_levels_[field.seat], seat_cool_levels_[field.seat],
                                                    seat_auto_modes_[field.seat], cooling_supported, auto_supported);
        if (index >= 0 && seat_select->active_index() != static_cast<size_t>(index) &&
            seat_select->has_index(static_cast<size_t>(index))) {
            seat_select->publish_state(static_cast<size_t>(index));
        }
    }
}

void VehicleStateManager::update_cabin_protection_state(const CarServer_ClimateState& climate_state) {
    if (climate_state.which_optional_cabin_overheat_protection) {
        const int mode = climate_state.optional_cabin_overheat_protection.cabin_overheat_protection;
        if (cabin_protection_select_ != nullptr && mode >= 0 && mode <= 2 &&
            cabin_protection_select_->active_index() != static_cast<size_t>(mode) &&
            cabin_protection_select_->has_index(static_cast<size_t>(mode))) {
            cabin_protection_select_->publish_state(static_cast<size_t>(mode));
        }
    }
    if (climate_state.which_optional_cop_activation_temperature) {
        const int index = climate_state.optional_cop_activation_temperature.cop_activation_temperature - 1;
        if (cabin_temperature_select_ != nullptr && index >= 0 && index <= 2 &&
            cabin_temperature_select_->active_index() != static_cast<size_t>(index) &&
            cabin_temperature_select_->has_index(static_cast<size_t>(index))) {
            cabin_temperature_select_->publish_state(static_cast<size_t>(index));
        }
    }
}

// The vehicle reports Auto/Low/High separately from the on/off heater flag.
void VehicleStateManager::update_steering_wheel_heat_mode(const CarServer_ClimateState& climate_state) {
    if (climate_state.which_optional_auto_steering_wheel_heat &&
        climate_state.optional_auto_steering_wheel_heat.auto_steering_wheel_heat) {
        publish_text_sensor("steering_wheel_heat_mode", "Auto");
        return;
    }
    if (climate_state.which_optional_steering_wheel_heat_level) {
        switch (climate_state.optional_steering_wheel_heat_level.steering_wheel_heat_level) {
            case CarServer_StwHeatLevel_StwHeatLevel_Off:
                publish_text_sensor("steering_wheel_heat_mode", "Off");
                return;
            case CarServer_StwHeatLevel_StwHeatLevel_Low:
                publish_text_sensor("steering_wheel_heat_mode", "Low");
                return;
            case CarServer_StwHeatLevel_StwHeatLevel_High:
                publish_text_sensor("steering_wheel_heat_mode", "High");
                return;
            default:
                break;
        }
    }
    if (climate_state.which_optional_steering_wheel_heater) {
        publish_text_sensor("steering_wheel_heat_mode",
                            climate_state.optional_steering_wheel_heater.steering_wheel_heater ? "On" : "Off");
    }
}

void VehicleStateManager::update_drive_state(const CarServer_DriveState& drive_state) {
    ESP_LOGD(STATE_MANAGER_TAG, "Updating drive state");
    
    // Shift state
    if (drive_state.has_shift_state) {
        publish_text_sensor("shift_state", TeslaBLE::state_text::shift_state(drive_state.shift_state.which_type));
        
        // Parking brake sensor - true when in P
        const bool parked = TeslaBLE::state_text::is_parked(drive_state.shift_state.which_type);
        publish_binary_sensor("parking_brake", parked);
    }
    
    // Odometer (convert from hundredths of a mile to miles)
    if (drive_state.which_optional_odometer_in_hundredths_of_a_mile) {
        const float odometer = static_cast<float>(drive_state.optional_odometer_in_hundredths_of_a_mile.odometer_in_hundredths_of_a_mile) / 100.0f;
        if (odometer >= 0.0f && std::isfinite(odometer)) {
            publish_sensor("odometer", odometer);
        }
    }
}

void VehicleStateManager::update_tire_pressure_state(const CarServer_TirePressureState& tire_pressure_state) {
    ESP_LOGD(STATE_MANAGER_TAG, "Updating tire pressure state");
    
    // Tire pressures in bar
    if (tire_pressure_state.which_optional_tpms_pressure_fl) {
        const float pressure = tire_pressure_state.optional_tpms_pressure_fl.tpms_pressure_fl;
        if (pressure >= 0.0f && pressure <= 5.0f && std::isfinite(pressure)) {
            publish_sensor("tpms_front_left", pressure);
        }
    }
    
    if (tire_pressure_state.which_optional_tpms_pressure_fr) {
        const float pressure = tire_pressure_state.optional_tpms_pressure_fr.tpms_pressure_fr;
        if (pressure >= 0.0f && pressure <= 5.0f && std::isfinite(pressure)) {
            publish_sensor("tpms_front_right", pressure);
        }
    }
    
    if (tire_pressure_state.which_optional_tpms_pressure_rl) {
        const float pressure = tire_pressure_state.optional_tpms_pressure_rl.tpms_pressure_rl;
        if (pressure >= 0.0f && pressure <= 5.0f && std::isfinite(pressure)) {
            publish_sensor("tpms_rear_left", pressure);
        }
    }
    
    if (tire_pressure_state.which_optional_tpms_pressure_rr) {
        const float pressure = tire_pressure_state.optional_tpms_pressure_rr.tpms_pressure_rr;
        if (pressure >= 0.0f && pressure <= 5.0f && std::isfinite(pressure)) {
            publish_sensor("tpms_rear_right", pressure);
        }
    }
}

void VehicleStateManager::update_closures_state(const CarServer_ClosuresState& closures_state) {
    ESP_LOGD(STATE_MANAGER_TAG, "Updating closures state");
    
    // Doors - update individual binary sensors
    if (closures_state.which_optional_door_open_driver_front) {
        publish_binary_sensor("door_driver_front", closures_state.optional_door_open_driver_front.door_open_driver_front);
    }
    if (closures_state.which_optional_door_open_driver_rear) {
        publish_binary_sensor("door_driver_rear", closures_state.optional_door_open_driver_rear.door_open_driver_rear);
    }
    if (closures_state.which_optional_door_open_passenger_front) {
        publish_binary_sensor("door_passenger_front", closures_state.optional_door_open_passenger_front.door_open_passenger_front);
    }
    if (closures_state.which_optional_door_open_passenger_rear) {
        publish_binary_sensor("door_passenger_rear", closures_state.optional_door_open_passenger_rear.door_open_passenger_rear);
    }
    
    // Trunks - update cover entities
    if (closures_state.which_optional_door_open_trunk_front) {
        const bool frunk_open = closures_state.optional_door_open_trunk_front.door_open_trunk_front;
        if (frunk_cover_ != nullptr) {
            frunk_cover_->position = frunk_open ? cover::COVER_OPEN : cover::COVER_CLOSED;
            frunk_cover_->publish_state();
        }
    }
    if (closures_state.which_optional_door_open_trunk_rear) {
        const bool trunk_open = closures_state.optional_door_open_trunk_rear.door_open_trunk_rear;
        if (trunk_cover_ != nullptr) {
            trunk_cover_->position = trunk_open ? cover::COVER_OPEN : cover::COVER_CLOSED;
            trunk_cover_->publish_state();
        }
    }
    
    // Windows - update individual binary sensors and aggregate cover
    bool window_df = false, window_dr = false, window_pf = false, window_pr = false;
    if (closures_state.which_optional_window_open_driver_front) {
        window_df = closures_state.optional_window_open_driver_front.window_open_driver_front;
        publish_binary_sensor("window_driver_front", window_df);
    }
    if (closures_state.which_optional_window_open_driver_rear) {
        window_dr = closures_state.optional_window_open_driver_rear.window_open_driver_rear;
        publish_binary_sensor("window_driver_rear", window_dr);
    }
    if (closures_state.which_optional_window_open_passenger_front) {
        window_pf = closures_state.optional_window_open_passenger_front.window_open_passenger_front;
        publish_binary_sensor("window_passenger_front", window_pf);
    }
    if (closures_state.which_optional_window_open_passenger_rear) {
        window_pr = closures_state.optional_window_open_passenger_rear.window_open_passenger_rear;
        publish_binary_sensor("window_passenger_rear", window_pr);
    }
    const bool any_window_open = window_df || window_dr || window_pf || window_pr;
    
    if (windows_cover_ != nullptr) {
        windows_cover_->position = any_window_open ? cover::COVER_OPEN : cover::COVER_CLOSED;
        windows_cover_->publish_state();
    }
    
    // Sunroof (percent open; the cover publishes absolute position)
    if (closures_state.which_optional_sun_roof_percent_open && sunroof_cover_ != nullptr) {
        const int percent = closures_state.optional_sun_roof_percent_open.sun_roof_percent_open;
        const float position = static_cast<float>(percent < 0 ? 0 : percent > 100 ? 100 : percent) / 100.0f;
        if (sunroof_cover_->position != position) {
            sunroof_cover_->position = position;
            sunroof_cover_->publish_state();
        }
    }
    
    // Sentry mode - sync switch state from vehicle
    if (closures_state.has_sentry_mode_state && sentry_mode_switch_ != nullptr) {
        const bool sentry_active =
            TeslaBLE::state_text::sentry_mode_active(closures_state.sentry_mode_state.which_type);
        if (!sentry_mode_switch_->has_state() || sentry_mode_switch_->state != sentry_active) {
            ESP_LOGD(STATE_MANAGER_TAG, "Syncing sentry mode switch to vehicle state: %s", sentry_active ? "ON" : "OFF");
            publish_sensor_state(sentry_mode_switch_, sentry_active);
        }
    }
    
    // Locked state (update the doors lock entity from closures if available)
    if (closures_state.which_optional_locked) {
        update_unlocked(!closures_state.optional_locked.locked);
    }
}

// =============================================================================
// Direct state update methods
// =============================================================================

void VehicleStateManager::update_software_update_state(const CarServer_SoftwareUpdateState& update_state,
                                                       const std::string& version) {
    ESP_LOGD(STATE_MANAGER_TAG, "Updating software update state");
    if (update_state.has_status) {
        publish_text_sensor("software_update",
                            TeslaBLE::state_text::software_update_status(update_state.status.which_type));
    }
    publish_text_sensor("software_update_version", version);
}

void VehicleStateManager::update_asleep(bool asleep) {    if (publish_binary_sensor("asleep", asleep)) {
        ESP_LOGI(STATE_MANAGER_TAG, "Vehicle sleep state: %s", asleep ? "ASLEEP" : "AWAKE");
    }
}

void VehicleStateManager::update_unlocked(bool unlocked) {
    // Update doors lock entity
    if (doors_lock_ != nullptr) {
        auto new_state = unlocked ? lock::LOCK_STATE_UNLOCKED : lock::LOCK_STATE_LOCKED;
        if (doors_lock_->state != new_state) {
            doors_lock_->publish_state(new_state);
            ESP_LOGI(STATE_MANAGER_TAG, "Vehicle lock state: %s", unlocked ? "UNLOCKED" : "LOCKED");
        }
    }
}

void VehicleStateManager::update_user_present(bool present) {
    if (publish_binary_sensor("user_present", present)) {
        ESP_LOGI(STATE_MANAGER_TAG, "User presence: %s", present ? "PRESENT" : "NOT_PRESENT");
    }
}

void VehicleStateManager::update_charge_flap_open(bool open) {
    // Update charge port door cover entity with VCSEC data
    if (charge_port_door_cover_ != nullptr) {
        charge_port_door_cover_->position = open ? cover::COVER_OPEN : cover::COVER_CLOSED;
        charge_port_door_cover_->publish_state();
        ESP_LOGD(STATE_MANAGER_TAG, "Charge port door: %s (from VCSEC)", open ? "OPEN" : "CLOSED");
    }
}

void VehicleStateManager::update_charging_amps(float amps) {
    ESP_LOGD(STATE_MANAGER_TAG, "Charging amps setpoint from vehicle: %.1f A", amps);
    publish_sensor_state(charging_amps_number_, amps);
}

void VehicleStateManager::update_charging_limit(float limit) {
    publish_sensor_state(charging_limit_number_, limit);
}

void VehicleStateManager::update_charging_control_state(bool charging) {
    publish_sensor_state(charging_switch_, charging);
}

void VehicleStateManager::update_steering_wheel_heat(bool enabled) {
    publish_sensor_state(steering_wheel_heat_switch_, enabled);
}

void VehicleStateManager::update_sentry_mode(bool enabled) {
    publish_sensor_state(sentry_mode_switch_, enabled);
}

void VehicleStateManager::republish_charging_amps() {
    if (charging_amps_number_ != nullptr && charging_amps_number_->has_state()) {
        charging_amps_number_->publish_state(charging_amps_number_->state);
    }
}

void VehicleStateManager::republish_charging_limit() {
    if (charging_limit_number_ != nullptr && charging_limit_number_->has_state()) {
        charging_limit_number_->publish_state(charging_limit_number_->state);
    }
}

#if __has_include(<charging_power.h>)
void VehicleStateManager::update_charging_power(const TeslaBLE::ChargingPower& power) {
    publish_sensor("charger_power_estimated", power.is_ac == false ? NAN :
        static_cast<float>(power.power_w.value_or(NAN) / 1000.0));
    publish_sensor("charger_effective_phases", power.effective_phases ?
        static_cast<float>(*power.effective_phases) : NAN);
}
#endif

// =============================================================================
// State queries
// =============================================================================

bool VehicleStateManager::is_asleep() const {
    // Unknown (no state yet) counts as asleep: before the first VCSEC reply a
    // wake request must send the wake action, not a poll that cannot wake.
    auto* sensor = get_binary_sensor("asleep");
    return sensor == nullptr || !sensor->has_state() || sensor->state;
}

bool VehicleStateManager::is_sentry_mode() const {
    return sentry_mode_switch_ != nullptr && sentry_mode_switch_->state;
}

// =============================================================================
// Dynamic limits
// =============================================================================

void VehicleStateManager::update_charging_amps_max(int32_t new_max) {
    if (new_max <= 0) {
        ESP_LOGW(STATE_MANAGER_TAG, "Invalid max charging amps: %" PRId32 " A", new_max);
        return;
    }

    if (new_max == charging_amps_max_) {
        return;
    }

    charging_amps_max_ = new_max;

    if (parent_) {
        parent_->save_charging_amps_max_(new_max);
    }

    if (charging_amps_number_) {
        charging_amps_number_->traits.set_max_value(static_cast<float>(new_max));
#ifdef USE_API
        if (api::global_api_server != nullptr) {
            // ESPHome sends number traits only during API entity discovery.
            ESP_LOGI(STATE_MANAGER_TAG, "Reconnecting API clients to refresh charging amps limit");
            for (const auto &client : api::global_api_server->active_clients()) {
                client->on_fatal_error();
            }
        }
#endif
    }
    ESP_LOGI(STATE_MANAGER_TAG, "Updated max charging amps to %" PRId32 " A", new_max);
}

// =============================================================================
// Private helper methods
// =============================================================================

} // namespace tesla_ble_vehicle
} // namespace esphome
