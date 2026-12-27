import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import (
    binary_sensor,
    ble_client,
    button,
    climate,
    cover,
    esp32,
    lock,
    number,
    select,
    sensor,
    switch,
    text_sensor,
)
from esphome.const import (
    CONF_ACCURACY_DECIMALS,
    CONF_DEVICE_CLASS,
    CONF_DISABLED_BY_DEFAULT,
    CONF_ENTITY_CATEGORY,
    CONF_FORCE_UPDATE,
    CONF_ICON,
    CONF_ID,
    CONF_MODE,
    CONF_NAME,
    CONF_RESTORE_MODE,
    CONF_UNIT_OF_MEASUREMENT,
    ENTITY_CATEGORY_DIAGNOSTIC,
)
from esphome.const import (
    __version__ as ESPHOME_VERSION,
)

CODEOWNERS = ["@yoziru"]
DEPENDENCIES = ["ble_client"]
AUTO_LOAD = ["binary_sensor", "button", "switch", "number", "sensor", "text_sensor", "lock", "cover", "climate", "select"]

tesla_ble_vehicle_ns = cg.esphome_ns.namespace("tesla_ble_vehicle")
TeslaBLEVehicle = tesla_ble_vehicle_ns.class_(
    "TeslaBLEVehicle", cg.PollingComponent, ble_client.BLEClientNode
)

# Custom button classes - generated via macro in C++, just reference here
# The class name follows pattern: Tesla{Id}Button where Id is PascalCase of id
TeslaWakeButton = tesla_ble_vehicle_ns.class_("TeslaWakeButton", button.Button)
TeslaPairButton = tesla_ble_vehicle_ns.class_("TeslaPairButton", button.Button)
TeslaRegenerateKeyButton = tesla_ble_vehicle_ns.class_("TeslaRegenerateKeyButton", button.Button)
TeslaForceUpdateButton = tesla_ble_vehicle_ns.class_("TeslaForceUpdateButton", button.Button)
TeslaFlashLightsButton = tesla_ble_vehicle_ns.class_("TeslaFlashLightsButton", button.Button)
TeslaHonkHornButton = tesla_ble_vehicle_ns.class_("TeslaHonkHornButton", button.Button)
TeslaSoftwareUpdateInstallButton = tesla_ble_vehicle_ns.class_("TeslaSoftwareUpdateInstallButton", button.Button)
TeslaSoftwareUpdateCancelButton = tesla_ble_vehicle_ns.class_("TeslaSoftwareUpdateCancelButton", button.Button)
TeslaUnlatchDriverDoorButton = tesla_ble_vehicle_ns.class_("TeslaUnlatchDriverDoorButton", button.Button)

# Custom switch classes - generated via macro in C++, just reference here
TeslaChargingSwitch = tesla_ble_vehicle_ns.class_("TeslaChargingSwitch", switch.Switch)
TeslaSteeringWheelHeatSwitch = tesla_ble_vehicle_ns.class_("TeslaSteeringWheelHeatSwitch", switch.Switch)
TeslaSentryModeSwitch = tesla_ble_vehicle_ns.class_("TeslaSentryModeSwitch", switch.Switch)

# Custom lock classes
TeslaDoorsLock = tesla_ble_vehicle_ns.class_("TeslaDoorsLock", lock.Lock)
TeslaChargePortLatchLock = tesla_ble_vehicle_ns.class_("TeslaChargePortLatchLock", lock.Lock)

# Custom cover classes
TeslaTrunkCover = tesla_ble_vehicle_ns.class_("TeslaTrunkCover", cover.Cover)
TeslaFrunkCover = tesla_ble_vehicle_ns.class_("TeslaFrunkCover", cover.Cover)
TeslaWindowsCover = tesla_ble_vehicle_ns.class_("TeslaWindowsCover", cover.Cover)
TeslaChargePortDoorCover = tesla_ble_vehicle_ns.class_("TeslaChargePortDoorCover", cover.Cover)
TeslaSunroofCover = tesla_ble_vehicle_ns.class_("TeslaSunroofCover", cover.Cover)

# Custom select classes
TeslaSeatClimateSelect = tesla_ble_vehicle_ns.class_("TeslaSeatClimateSelect", select.Select)
TeslaCabinProtectionSelect = tesla_ble_vehicle_ns.class_("TeslaCabinProtectionSelect", select.Select)
TeslaCabinTemperatureSelect = tesla_ble_vehicle_ns.class_("TeslaCabinTemperatureSelect", select.Select)

# Custom climate class
TeslaClimate = tesla_ble_vehicle_ns.class_("TeslaClimate", climate.Climate)

# Custom number classes
TeslaChargingAmpsNumber = tesla_ble_vehicle_ns.class_("TeslaChargingAmpsNumber", number.Number)
TeslaChargingLimitNumber = tesla_ble_vehicle_ns.class_("TeslaChargingLimitNumber", number.Number)

# Actions
WakeAction = tesla_ble_vehicle_ns.class_("WakeAction", automation.Action)
PairAction = tesla_ble_vehicle_ns.class_("PairAction", automation.Action)
RegenerateKeyAction = tesla_ble_vehicle_ns.class_("RegenerateKeyAction", automation.Action)
ForceUpdateAction = tesla_ble_vehicle_ns.class_("ForceUpdateAction", automation.Action)
SetChargingAction = tesla_ble_vehicle_ns.class_("SetChargingAction", automation.Action)
SetChargingAmpsAction = tesla_ble_vehicle_ns.class_("SetChargingAmpsAction", automation.Action)
SetChargingLimitAction = tesla_ble_vehicle_ns.class_("SetChargingLimitAction", automation.Action)

# Configuration constants
CONF_VIN = "vin"
CONF_CHARGING_AMPS_MAX = "charging_amps_max"
DEFAULT_CHARGING_AMPS_MAX = 32
CONF_ROLE = "role"

# Polling configuration constants
CONF_VCSEC_POLL_INTERVAL = "vcsec_poll_interval"
CONF_INFOTAINMENT_POLL_INTERVAL_AWAKE = "infotainment_poll_interval_awake" 
CONF_INFOTAINMENT_POLL_INTERVAL_ACTIVE = "infotainment_poll_interval_active"
CONF_INFOTAINMENT_SLEEP_TIMEOUT = "infotainment_sleep_timeout"

# =============================================================================
# ENTITY DEFINITIONS - Add new sensors/controls here!
# =============================================================================
# Just add to these lists - no C++ changes needed unless custom logic is required.
# The sensor ID must match the ID used in vehicle_state_manager.cpp update methods.
#
# Each definition is a dict with:
#   - id: unique identifier (must match C++ usage)
#   - name: display name
#   - icon: MDI icon (optional)
#   - device_class: ESPHome device class (optional)
#   - unit: unit of measurement (optional, for sensors/numbers)
#   - accuracy_decimals: number of decimals for display precision (optional, for sensors only)
#   - disabled_by_default: whether disabled by default (optional, default False)
#   - entity_category: entity category (optional, e.g. "diagnostic")
#
# For buttons/switches, also include:
#   - class: the C++ class reference (e.g. TeslaWakeButton)
#   - setter: setter method name if needed for special handling (optional)
#
# For numbers, also include:
#   - min: minimum value
#   - max: maximum value (or "config" to use config value like charging_amps_max)
#   - step: step size

BINARY_SENSORS = [
    {"id": "pairing_required", "name": "Pairing Required", "device_class": "problem", "entity_category": "diagnostic", "setter": "set_pairing_required_binary_sensor"},
    # VCSEC sensors
    {"id": "asleep", "name": "Asleep", "icon": "mdi:sleep"},
    {"id": "user_present", "name": "User Present", "icon": "mdi:account-check", "device_class": "occupancy"},
    {"id": "charger", "name": "Charger", "icon": "mdi:power-plug", "device_class": "plug"},
    
    # Drive sensors
    {"id": "parking_brake", "name": "Parking Brake", "icon": "mdi:car-brake-parking"},
    
    # Individual closure sensors (disabled by default since covers/locks show aggregate state)
    {"id": "door_driver_front", "name": "Door Driver Front", "icon": "mdi:car-door", "device_class": "door", "disabled_by_default": True},
    {"id": "door_driver_rear", "name": "Door Driver Rear", "icon": "mdi:car-door", "device_class": "door", "disabled_by_default": True},
    {"id": "door_passenger_front", "name": "Door Passenger Front", "icon": "mdi:car-door", "device_class": "door", "disabled_by_default": True},
    {"id": "door_passenger_rear", "name": "Door Passenger Rear", "icon": "mdi:car-door", "device_class": "door", "disabled_by_default": True},
    {"id": "window_driver_front", "name": "Window Driver Front", "icon": "mdi:car-door", "device_class": "window", "disabled_by_default": True},
    {"id": "window_driver_rear", "name": "Window Driver Rear", "icon": "mdi:car-door", "device_class": "window", "disabled_by_default": True},
    {"id": "window_passenger_front", "name": "Window Passenger Front", "icon": "mdi:car-door", "device_class": "window", "disabled_by_default": True},
    {"id": "window_passenger_rear", "name": "Window Passenger Rear", "icon": "mdi:car-door", "device_class": "window", "disabled_by_default": True},

]

SENSORS = [
    # Charge state sensors
    {"id": "battery_level", "name": "Battery", "icon": "mdi:battery", "unit": "%"},
    {"id": "range", "name": "Range", "icon": "mdi:map-marker-distance", "device_class": "distance", "unit": "mi"},
    {"id": "charger_power", "name": "Charger Power", "icon": "mdi:flash", "device_class": "power", "unit": "kW"},
    {"id": "charger_voltage", "name": "Charger Voltage", "icon": "mdi:lightning-bolt", "device_class": "voltage", "unit": "V"},
    {"id": "charger_current", "name": "Charger Current", "icon": "mdi:current-ac", "device_class": "current", "unit": "A"},
    {"id": "evse_max_current", "name": "Charger Max", "icon": "mdi:ev-plug-tesla", "device_class": "current", "unit": "A"},
    {"id": "charge_current_request", "name": "Requested Current", "icon": "mdi:current-ac", "device_class": "current", "unit": "A", "entity_category": "diagnostic", "disabled_by_default": True},
    {"id": "vehicle_max_charge_current", "name": "Car Max Acceptable", "icon": "mdi:car-battery", "device_class": "current", "unit": "A"},
    {"id": "charger_phases", "name": "Charger Phases", "icon": "mdi:sine-wave", "unit": "", "accuracy_decimals": 0},
    {"id": "charger_effective_phases", "name": "Charger Effective Phases", "icon": "mdi:sine-wave", "unit": "", "accuracy_decimals": 0},
    {"id": "charger_power_estimated", "name": "Charger Power Estimated", "icon": "mdi:flash", "device_class": "power", "unit": "kW", "accuracy_decimals": 2},
    {"id": "charging_rate", "name": "Charging Rate", "icon": "mdi:speedometer", "device_class": "speed", "unit": "mph", "accuracy_decimals": 1},
    {"id": "energy_added", "name": "Energy Added", "icon": "mdi:battery-charging", "device_class": "energy", "unit": "kWh", "accuracy_decimals": 1},
    {"id": "time_to_full", "name": "Time to Full", "icon": "mdi:clock-outline", "device_class": "duration", "unit": "min"},
    
    # Climate state sensors
    {"id": "outside_temp", "name": "Outside Temperature", "icon": "mdi:thermometer", "device_class": "temperature", "unit": "°C", "accuracy_decimals": 1},
    
    # Drive state sensors
    {"id": "odometer", "name": "Odometer", "icon": "mdi:counter", "device_class": "distance", "unit": "mi", "disabled_by_default": True},
    
    # Tire pressure sensors
    {"id": "tpms_front_left", "name": "TPMS Front Left", "icon": "mdi:car-tire-alert", "device_class": "pressure", "unit": "bar", "accuracy_decimals": 1},
    {"id": "tpms_front_right", "name": "TPMS Front Right", "icon": "mdi:car-tire-alert", "device_class": "pressure", "unit": "bar", "accuracy_decimals": 1},
    {"id": "tpms_rear_left", "name": "TPMS Rear Left", "icon": "mdi:car-tire-alert", "device_class": "pressure", "unit": "bar", "accuracy_decimals": 1},
    {"id": "tpms_rear_right", "name": "TPMS Rear Right", "icon": "mdi:car-tire-alert", "device_class": "pressure", "unit": "bar", "accuracy_decimals": 1},
]

TEXT_SENSORS = [
    {"id": "charging_state", "name": "Charging", "icon": "mdi:ev-station"},
    {"id": "iec61851_state", "name": "IEC 61851", "icon": "mdi:ev-plug-type2", "disabled_by_default": True},
    {"id": "shift_state", "name": "Shift State", "icon": "mdi:car-shift-pattern", "disabled_by_default": True},
    {"id": "charge_limit_reason", "name": "Charge Limit Reason", "icon": "mdi:ev-plug-tesla"},
    {"id": "charge_schedule_start", "name": "Charge Schedule Start", "icon": "mdi:clock-start", "disabled_by_default": True},
    {"id": "charge_schedule_end", "name": "Charge Schedule End", "icon": "mdi:clock-end", "disabled_by_default": True},
    {"id": "charge_schedule_days", "name": "Charge Schedule Days", "icon": "mdi:calendar-week", "disabled_by_default": True},
    {"id": "software_update", "name": "Software Update", "icon": "mdi:cellphone-arrow-down"},
    {"id": "software_update_version", "name": "Software Update Version", "icon": "mdi:information-outline", "entity_category": "diagnostic"},
    {"id": "steering_wheel_heat_mode", "name": "Steering Heat Mode", "icon": "mdi:steering", "entity_category": "diagnostic"},
    {"id": "last_command", "name": "Last Command", "icon": "mdi:history", "entity_category": "diagnostic", "disabled_by_default": True, "setter": "set_last_command_text_sensor"},
]

BUTTONS = [
    {"id": "wake", "name": "Wake up", "class": TeslaWakeButton, "setter": "set_wake_button", "icon": "mdi:sleep-off"},
    {"id": "pair", "name": "Pair BLE Key", "class": TeslaPairButton, "setter": "set_pair_button", "icon": "mdi:key-wireless", "entity_category": "diagnostic"},
    {"id": "regenerate_key", "name": "Regenerate key", "class": TeslaRegenerateKeyButton, "setter": "set_regenerate_key_button", "icon": "mdi:key-change", "entity_category": "diagnostic", "disabled_by_default": True},
    {"id": "force_update", "name": "Force data update", "class": TeslaForceUpdateButton, "setter": "set_force_update_button", "icon": "mdi:database-sync", "entity_category": "diagnostic"},
    # Unique actions (not part of combined entities)
    {"id": "unlatch_driver_door", "name": "Unlatch Driver Door", "class": TeslaUnlatchDriverDoorButton, "setter": None, "icon": "mdi:car-door", "disabled_by_default": True},
    # Vehicle controls
    {"id": "flash_lights", "name": "Flash Lights", "class": TeslaFlashLightsButton, "setter": None, "icon": "mdi:car-light-high"},
    {"id": "honk_horn", "name": "Sound Horn", "class": TeslaHonkHornButton, "setter": None, "icon": "mdi:bullhorn"},
    {"id": "software_update_install", "name": "Install Software Update", "class": TeslaSoftwareUpdateInstallButton, "setter": None, "icon": "mdi:cellphone-arrow-down"},
    {"id": "software_update_cancel", "name": "Cancel Software Update", "class": TeslaSoftwareUpdateCancelButton, "setter": None, "icon": "mdi:close-circle-outline"},
]

SWITCHES = [
    {"id": "charging", "name": "Charger", "class": TeslaChargingSwitch, "setter": "set_charging_switch", "icon": "mdi:ev-station"},
    {"id": "steering_wheel_heat", "name": "Heated Steering", "class": TeslaSteeringWheelHeatSwitch, "setter": "set_steering_wheel_heat_switch", "icon": "mdi:steering"},
    {"id": "sentry_mode", "name": "Sentry Mode", "class": TeslaSentryModeSwitch, "setter": "set_sentry_mode_switch", "icon": "mdi:shield-car"},
]

# Lock entities (combined sensor + control)
LOCKS = [
    {"id": "doors", "name": "Doors", "class": TeslaDoorsLock, "setter": "set_doors_lock", "icon": "mdi:car-door-lock"},
    {"id": "charge_port_latch", "name": "Charge Port Latch", "class": TeslaChargePortLatchLock, "setter": "set_charge_port_latch_lock", "icon": "mdi:ev-plug-tesla"},
]

# Cover entities (combined sensor + control)
COVERS = [
    {"id": "trunk", "name": "Trunk", "class": TeslaTrunkCover, "setter": "set_trunk_cover", "icon": "mdi:car-back", "device_class": "door"},
    {"id": "frunk", "name": "Frunk", "class": TeslaFrunkCover, "setter": "set_frunk_cover", "icon": "mdi:car", "device_class": "door"},
    {"id": "windows", "name": "Windows", "class": TeslaWindowsCover, "setter": "set_windows_cover", "icon": "mdi:car-door", "device_class": "awning"},
    {"id": "charge_port_door", "name": "Charge Port Door", "class": TeslaChargePortDoorCover, "setter": "set_charge_port_door_cover", "icon": "mdi:ev-plug-tesla", "device_class": "door"},
    {"id": "sunroof", "name": "Sunroof", "class": TeslaSunroofCover, "setter": "set_sunroof_cover", "icon": "mdi:car-select", "device_class": "window", "disabled_by_default": True},
]

# =============================================================================
# SELECTS - one seat climate control per seat, cabin overheat protection
# =============================================================================
# The option order is canonical and must match seat_climate_policy.h:
#   0 Off | 1-3 Low/Medium/High heat | 4-6 Low/Medium/High cool | 7 Auto
# A seat has one control: the same levels are heating or cooling, never both,
# so cooling and Auto options appear only on the seats that support them.
# "seat" values must match TeslaBLE::SeatPosition in the shared library.

SEAT_POSITIONS = {
    "front_left": 7,
    "front_right": 8,
    "rear_left": 9,
    "rear_left_back": 10,
    "rear_center": 11,
    "rear_right": 12,
    "rear_right_back": 13,
    "third_row_left": 14,
    "third_row_right": 15,
}

HEAT_OPTIONS = ["Low heat", "Medium heat", "High heat"]
COOL_OPTIONS = ["Low cool", "Medium cool", "High cool"]


def seat_options(cooling, auto):
    options = ["Off"] + HEAT_OPTIONS
    if cooling:
        options += COOL_OPTIONS
    if auto:
        options.append("Auto")
    return options


SELECTS = [
    {"id": "seat_climate_left", "name": "Front Left Seat Climate", "class": TeslaSeatClimateSelect,
     "seat": "front_left", "cooling": True, "auto": True, "icon": "mdi:car-seat", "options": seat_options(True, True)},
    {"id": "seat_climate_right", "name": "Front Right Seat Climate", "class": TeslaSeatClimateSelect,
     "seat": "front_right", "cooling": True, "auto": True, "icon": "mdi:car-seat", "options": seat_options(True, True)},
    {"id": "seat_climate_rear_left", "name": "Rear Left Seat Heat", "class": TeslaSeatClimateSelect,
     "seat": "rear_left", "icon": "mdi:car-seat", "options": seat_options(False, False)},
    {"id": "seat_climate_rear_right", "name": "Rear Right Seat Heat", "class": TeslaSeatClimateSelect,
     "seat": "rear_right", "icon": "mdi:car-seat", "options": seat_options(False, False)},
    {"id": "seat_climate_rear_center", "name": "Rear Center Seat Heat", "class": TeslaSeatClimateSelect,
     "seat": "rear_center", "icon": "mdi:car-seat", "options": seat_options(False, False), "disabled_by_default": True},
    {"id": "seat_climate_rear_left_back", "name": "Rear Left Backrest Heat", "class": TeslaSeatClimateSelect,
     "seat": "rear_left_back", "icon": "mdi:car-seat", "options": seat_options(False, False), "disabled_by_default": True},
    {"id": "seat_climate_rear_right_back", "name": "Rear Right Backrest Heat", "class": TeslaSeatClimateSelect,
     "seat": "rear_right_back", "icon": "mdi:car-seat", "options": seat_options(False, False), "disabled_by_default": True},
    {"id": "seat_climate_third_row_left", "name": "Third Row Left Seat Heat", "class": TeslaSeatClimateSelect,
     "seat": "third_row_left", "icon": "mdi:car-seat", "options": seat_options(False, False), "disabled_by_default": True},
    {"id": "seat_climate_third_row_right", "name": "Third Row Right Seat Heat", "class": TeslaSeatClimateSelect,
     "seat": "third_row_right", "icon": "mdi:car-seat", "options": seat_options(False, False), "disabled_by_default": True},
    {"id": "cabin_overheat_protection", "name": "Cabin Overheat Protection", "class": TeslaCabinProtectionSelect,
     "setter": "set_cabin_protection_select", "icon": "mdi:car-defrost-front", "options": ["Off", "On", "Fan only"]},
    {"id": "cop_activation_temperature", "name": "Cabin Overheat Temperature", "class": TeslaCabinTemperatureSelect,
     "setter": "set_cabin_temperature_select", "icon": "mdi:thermometer", "options": ["Low", "Medium", "High"]},
]

# Climate entity
CLIMATE = {
    "id": "climate",
    "name": "Climate",
    "class": TeslaClimate,
    "setter": "set_climate",
}

NUMBERS = [
    {
        "id": "charging_amps",
        "name": "Charging Amps",
        "class": TeslaChargingAmpsNumber,
        "setter": "set_charging_amps_number",
        "icon": "mdi:current-ac",
        "unit": "A",
        "min": 0,
        "max": "config",  # Will use charging_amps_max from config
        "step": 1,
    },
    {
        "id": "charging_limit",
        "name": "Charging Limit",
        "class": TeslaChargingLimitNumber,
        "setter": "set_charging_limit_number",
        "icon": "mdi:battery-charging-100",
        "unit": "%",
        "min": 50,
        "max": 100,
        "step": 1,
    },
]

# =============================================================================
# CONFIG SCHEMA
# =============================================================================

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(CONF_ID): cv.declare_id(TeslaBLEVehicle),
            cv.Required(CONF_VIN): cv.string,
            cv.Optional(CONF_CHARGING_AMPS_MAX, default=DEFAULT_CHARGING_AMPS_MAX): cv.int_range(min=1, max=48),
            # C++ start_pairing() maps these roles to Keys_Role_* enums.
            cv.Optional("charger_power"): sensor.sensor_schema(),
            cv.Optional(CONF_ROLE, default="DRIVER"): cv.one_of("DRIVER", "CHARGING_MANAGER", upper=True),
            # Polling intervals (in seconds)
            cv.Optional(CONF_VCSEC_POLL_INTERVAL, default=10): cv.int_range(min=5, max=300),
            cv.Optional(CONF_INFOTAINMENT_POLL_INTERVAL_AWAKE, default=30): cv.int_range(min=10, max=600), 
            cv.Optional(CONF_INFOTAINMENT_POLL_INTERVAL_ACTIVE, default=10): cv.int_range(min=5, max=120),
            cv.Optional(CONF_INFOTAINMENT_SLEEP_TIMEOUT, default=660): cv.int_range(min=60, max=3600),
        },
    )
    .extend(cv.polling_component_schema("10s"))
    .extend(ble_client.BLE_CLIENT_SCHEMA)
)


# =============================================================================
# HELPER FUNCTIONS
# =============================================================================

def get_device_class_const(component_module, device_class_str):
    """Convert device class string to the actual constant."""
    if device_class_str is None:
        return None
    return getattr(component_module, f"DEVICE_CLASS_{device_class_str.upper()}", None)


def _base_config(definition, id_type, suffix):
    config = {
        CONF_ID: cv.declare_id(id_type)(f"tesla_{definition['id']}_{suffix}"),
        CONF_NAME: definition["name"],
        CONF_DISABLED_BY_DEFAULT: definition.get("disabled_by_default", False),
    }
    if "icon" in definition:
        config[CONF_ICON] = definition["icon"]
    if definition.get("entity_category") == "diagnostic":
        config[CONF_ENTITY_CATEGORY] = ENTITY_CATEGORY_DIAGNOSTIC
    return config


def _with_device_class(config, module, definition):
    if "device_class" in definition:
        dc = get_device_class_const(module, definition["device_class"])
        if dc:
            config[CONF_DEVICE_CLASS] = dc
    return config


def _attach(var, entity, definition):
    cg.add(entity.set_parent(var))
    if definition.get("setter"):
        cg.add(getattr(var, definition["setter"])(entity))
    return entity


async def create_binary_sensor(var, definition):
    """Create a binary sensor and register with TeslaBLEVehicle using generic setter."""
    config = _with_device_class(
        _base_config(definition, binary_sensor.BinarySensor, "sensor"),
        binary_sensor, definition)
    sens = await binary_sensor.new_binary_sensor(config)
    cg.add(var.set_binary_sensor(definition["id"], sens))
    return sens


async def create_sensor(var, definition, overrides=None):
    """Create a sensor and register with TeslaBLEVehicle using generic setter."""
    config = _base_config(definition, sensor.Sensor, "sensor")
    config[CONF_FORCE_UPDATE] = False
    if "unit" in definition:
        config[CONF_UNIT_OF_MEASUREMENT] = definition["unit"]
    if "accuracy_decimals" in definition:
        config[CONF_ACCURACY_DECIMALS] = definition["accuracy_decimals"]
    config = _with_device_class(config, sensor, definition)
    if overrides:
        # Explicit user settings win over the definition's defaults, but
        # sensor_schema() supplies a generated ID; keep the component's stable ID.
        config.update({key: value for key, value in overrides.items() if key != CONF_ID})
    sens = await sensor.new_sensor(config)
    cg.add(var.set_sensor(definition["id"], sens))
    return sens


async def create_text_sensor(var, definition):
    """Create a text sensor and register with TeslaBLEVehicle using generic setter."""
    config = _base_config(definition, text_sensor.TextSensor, "sensor")
    config[CONF_FORCE_UPDATE] = False
    sens = await text_sensor.new_text_sensor(config)
    if definition.get("setter"):
        cg.add(getattr(var, definition["setter"])(sens))
    else:
        cg.add(var.set_text_sensor(definition["id"], sens))
    return sens


async def create_button(var, definition):
    """Create a button and register with TeslaBLEVehicle."""
    return _attach(var, await button.new_button(
        _base_config(definition, definition["class"], "button")), definition)


async def create_switch(var, definition):
    """Create a switch and register with TeslaBLEVehicle."""
    config = _base_config(definition, definition["class"], "switch")
    config[CONF_RESTORE_MODE] = switch.RESTORE_MODES['RESTORE_DEFAULT_OFF']
    return _attach(var, await switch.new_switch(config), definition)


async def create_number(var, definition, config):
    """Create a number and register with TeslaBLEVehicle."""
    max_val = definition["max"]
    if max_val == "config":
        max_val = config.get(CONF_CHARGING_AMPS_MAX, DEFAULT_CHARGING_AMPS_MAX)
    num_config = _base_config(definition, definition["class"], "number")
    num_config[CONF_MODE] = number.NUMBER_MODES['AUTO']
    if "unit" in definition:
        num_config[CONF_UNIT_OF_MEASUREMENT] = definition["unit"]
    num = await number.new_number(
        num_config,
        min_value=definition["min"],
        max_value=max_val,
        step=definition["step"]
    )
    return _attach(var, num, definition)


async def create_lock(var, definition):
    """Create a lock and register with TeslaBLEVehicle."""
    config = _base_config(definition, definition["class"], "lock")
    lck = cg.new_Pvariable(config[CONF_ID])
    await lock.register_lock(lck, config)
    return _attach(var, lck, definition)


async def create_cover(var, definition):
    """Create a cover and register with TeslaBLEVehicle."""
    config = _base_config(definition, definition["class"], "cover")
    if "device_class" in definition:
        config[CONF_DEVICE_CLASS] = definition["device_class"]
    cvr = cg.new_Pvariable(config[CONF_ID])
    await cover.register_cover(cvr, config)
    return _attach(var, cvr, definition)


async def create_climate_entity(var, definition):
    """Create a climate entity and register with TeslaBLEVehicle."""
    from esphome.components.climate import CONF_VISUAL
    config = _base_config(definition, definition["class"], "climate")
    config.update({CONF_VISUAL: {}, CONF_ACCURACY_DECIMALS: 1})
    clm = cg.new_Pvariable(config[CONF_ID])
    await climate.register_climate(clm, config)
    return _attach(var, clm, definition)


async def create_select(var, definition):
    """Create a select and register with TeslaBLEVehicle."""
    config = _base_config(definition, definition["class"], "select")
    sel = await select.new_select(config, options=definition["options"])
    cg.add(sel.set_parent(var))
    if "seat" in definition:
        seat = SEAT_POSITIONS[definition["seat"]]
        cg.add(sel.set_seat(seat))
        cg.add(sel.set_cooling_supported(definition.get("cooling", False)))
        cg.add(sel.set_auto_supported(definition.get("auto", False)))
        cg.add(var.set_seat_select(seat, sel))
    elif definition.get("setter"):
        cg.add(getattr(var, definition["setter"])(sel))
    return sel

# =============================================================================
# CODE GENERATION
# =============================================================================

async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await ble_client.register_ble_node(var, config)

    # tesla-ble stores its private key with mbedtls_pk_write_key_pem; without a
    # TLS user ESPHome 2026.10+ compiles PEM writing (and the rest of TLS) out.
    # require_mbedtls_tls() arrived in the same release; older versions keep PEM on.
    if cv.Version.parse(ESPHOME_VERSION) >= cv.Version(2026, 10, 0):
        esp32.require_mbedtls_tls()

    cg.add(var.set_vin(config[CONF_VIN]))
    
    role = config[CONF_ROLE]
    charging_amps_max = config[CONF_CHARGING_AMPS_MAX]
    vcsec_interval_seconds = config[CONF_VCSEC_POLL_INTERVAL]
    
    cg.add(var.set_update_interval(vcsec_interval_seconds * 1000))
    cg.add(var.set_role(role))
    cg.add(var.set_charging_amps_max(charging_amps_max))
    cg.add(var.set_charger_power_force_report("charger_power" in config))
    
    # Set polling intervals (convert from seconds to milliseconds)
    cg.add(var.set_vcsec_poll_interval(vcsec_interval_seconds * 1000))
    cg.add(var.set_infotainment_poll_interval_awake(config[CONF_INFOTAINMENT_POLL_INTERVAL_AWAKE] * 1000))
    cg.add(var.set_infotainment_poll_interval_active(config[CONF_INFOTAINMENT_POLL_INTERVAL_ACTIVE] * 1000))
    cg.add(var.set_infotainment_sleep_timeout(config[CONF_INFOTAINMENT_SLEEP_TIMEOUT] * 1000))
    
    for creators in (
        (BINARY_SENSORS, create_binary_sensor),
        (SENSORS, create_sensor),
        (TEXT_SENSORS, create_text_sensor),
        (BUTTONS, create_button),
        (SWITCHES, create_switch),
        (LOCKS, create_lock),
        (COVERS, create_cover),
        (SELECTS, create_select),
    ):
        for definition in creators[0]:
            if creators[1] is create_sensor and definition["id"] == "charger_power":
                await create_sensor(var, definition, config.get("charger_power"))
            else:
                await creators[1](var, definition)

    for definition in NUMBERS:
        await create_number(var, definition, config)

    await create_climate_entity(var, CLIMATE)


# =============================================================================
# ACTION SCHEMAS
# =============================================================================

_SIMPLE_ACTION_SCHEMA = cv.Schema({
    cv.Required(CONF_ID): cv.use_id(TeslaBLEVehicle),
})

TESLA_WAKE_ACTION_SCHEMA = _SIMPLE_ACTION_SCHEMA
TESLA_PAIR_ACTION_SCHEMA = _SIMPLE_ACTION_SCHEMA
TESLA_REGENERATE_KEY_ACTION_SCHEMA = _SIMPLE_ACTION_SCHEMA
TESLA_FORCE_UPDATE_ACTION_SCHEMA = _SIMPLE_ACTION_SCHEMA

TESLA_SET_CHARGING_ACTION_SCHEMA = cv.Schema({
    cv.Required(CONF_ID): cv.use_id(TeslaBLEVehicle),
    cv.Required("state"): cv.templatable(cv.boolean),
})

TESLA_SET_CHARGING_AMPS_ACTION_SCHEMA = cv.Schema({
    cv.Required(CONF_ID): cv.use_id(TeslaBLEVehicle),
    cv.Required("amps"): cv.templatable(cv.int_range(min=0, max=80)),
})

TESLA_SET_CHARGING_LIMIT_ACTION_SCHEMA = cv.Schema({
    cv.Required(CONF_ID): cv.use_id(TeslaBLEVehicle),
    cv.Required("limit"): cv.templatable(cv.int_range(min=50, max=100)),
})


# =============================================================================
# ACTION REGISTRATION
# =============================================================================

async def _simple_to_code(config, action_id, template_arg):
    paren = await cg.get_variable(config[CONF_ID])
    return cg.new_Pvariable(action_id, template_arg, paren)


async def _param_to_code(config, action_id, template_arg, args, key, setter, ctype):
    paren = await cg.get_variable(config[CONF_ID])
    var = cg.new_Pvariable(action_id, template_arg, paren)
    template_ = await cg.templatable(config[key], args, ctype)
    cg.add(getattr(var, setter)(template_))
    return var


@automation.register_action(
    "tesla_ble_vehicle.wake", WakeAction, TESLA_WAKE_ACTION_SCHEMA, synchronous=True
)
async def tesla_wake_to_code(config, action_id, template_arg, args):
    return await _simple_to_code(config, action_id, template_arg)


@automation.register_action(
    "tesla_ble_vehicle.pair", PairAction, TESLA_PAIR_ACTION_SCHEMA, synchronous=True
)
async def tesla_pair_to_code(config, action_id, template_arg, args):
    return await _simple_to_code(config, action_id, template_arg)


@automation.register_action(
    "tesla_ble_vehicle.regenerate_key", RegenerateKeyAction, TESLA_REGENERATE_KEY_ACTION_SCHEMA, synchronous=True
)
async def tesla_regenerate_key_to_code(config, action_id, template_arg, args):
    return await _simple_to_code(config, action_id, template_arg)


@automation.register_action(
    "tesla_ble_vehicle.force_update", ForceUpdateAction, TESLA_FORCE_UPDATE_ACTION_SCHEMA, synchronous=True
)
async def tesla_force_update_to_code(config, action_id, template_arg, args):
    return await _simple_to_code(config, action_id, template_arg)


@automation.register_action(
    "tesla_ble_vehicle.set_charging", SetChargingAction, TESLA_SET_CHARGING_ACTION_SCHEMA, synchronous=True
)
async def tesla_set_charging_to_code(config, action_id, template_arg, args):
    return await _param_to_code(config, action_id, template_arg, args, "state", "set_state", bool)


@automation.register_action(
    "tesla_ble_vehicle.set_charging_amps", SetChargingAmpsAction, TESLA_SET_CHARGING_AMPS_ACTION_SCHEMA, synchronous=True
)
async def tesla_set_charging_amps_to_code(config, action_id, template_arg, args):
    return await _param_to_code(config, action_id, template_arg, args, "amps", "set_amps", int)


@automation.register_action(
    "tesla_ble_vehicle.set_charging_limit", SetChargingLimitAction, TESLA_SET_CHARGING_LIMIT_ACTION_SCHEMA, synchronous=True
)
async def tesla_set_charging_limit_to_code(config, action_id, template_arg, args):
    return await _param_to_code(config, action_id, template_arg, args, "limit", "set_limit", int)
