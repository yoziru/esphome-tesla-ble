#!/usr/bin/env python3
"""Generate real ESPHome C++ for the default and optional receipt packages."""

from pathlib import Path
import os
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent


def generate(fixture, device_name):
    config = ROOT / "tests" / fixture
    # Keep codegen isolated from firmware builds and their cached artifacts.
    with tempfile.TemporaryDirectory(prefix="tesla-ble-codegen-") as directory:
        subprocess.run(
            [sys.executable, "-m", "esphome", "compile", str(config), "--only-generate"],
            env={**os.environ, "ESPHOME_DATA_DIR": directory, "ESPHOME_BUILD_PATH": "build"},
            check=True,
        )
        source = (Path(directory) / "build" / device_name / "src" / "main.cpp").read_text()
    return re.sub(r"^\s*//.*$", "", source, flags=re.M)


def function_body(source, name):
    definition = re.search(r"static void " + name + r"\([^;]+?\) \{", source)
    if not definition:
        return None
    start = definition.start()
    return source[start:source.index("\n}", start)]


def main():
    for fixture, device_name, enabled in (
        ("charging_power_base.yml", "tesla-ble-power-default-test", False),
        ("charging_freshness.yml", "tesla-ble-freshness-test", True),
        ("charging_freshness_s3.yml", "ble-freshness-s3", True),
    ):
        source = generate(fixture, device_name)
        unit = "W" if fixture == "charging_freshness_s3.yml" else "kW"
        # ESPHome packs unit and device class into register_sensor() and
        # annotates the packed values in a trailing comment.
        assert re.search(
            r"(?:register|configure)_sensor\(tesla_charger_power_sensor,.*//.*\bdc:power\b.*\buom:" + unit + r"\b",
            source,
        ), fixture
        # The S3 override's filter must reach the opted-in sensor, too.
        charger_filters = re.findall(r"tesla_charger_power_sensor->add_filters?\(\{?(\w+)", source)
        if fixture == "charging_freshness_s3.yml":
            assert len(charger_filters) == 1, fixture
            # ESPHome 2026.12 turned a constant multiply into a generated apply function.
            assert re.search(
                r"new\(" + charger_filters[0] + r"\) sensor::MultiplyFilter\(\[\]\(\) -> float \{\s*return 1000\.0f;"
                r"|esphome__" + charger_filters[0] + r"__fn\(float x\) \{\s*return x \* 1000\.0f;",
                source,
            ), fixture
        else:
            assert not charger_filters, fixture
        assert re.search(r"sensor::Sensor \*const tesla_charger_power_sensor\b", source), fixture
        assert 'set_sensor("charger_power", tesla_charger_power_sensor)' in source, fixture
        expected = str(enabled).lower()
        assert f"set_charger_power_force_report({expected})" in source, fixture
        if enabled:
            # The actual package lambda must be attached to the native sensor,
            # use the shared clock and publish to this bridge's receipt entity.
            callback = re.search(
                r"tesla_charger_power_sensor->add_on_raw_state_callback\(TriggerForwarder<float>\{(\w+)\}\)",
                source,
            )
            if callback:
                actions = re.search(callback[1] + r"->add_actions\(\{(\w+)\}\)", source)
                assert actions, fixture
                action = actions[1]
                if f"new({action}) text_sensor::TextSensorPublishAction<float>(charger_power_received)" in source:
                    assert re.search(
                        action + r"->set_state\(\[\]\(float x\) -> std::string \{.*?homeassistant_time->utcnow\(\)",
                        source, re.S,
                    ), fixture
                else:
                    # ESPHome 2026.10.2 emits an ApplyAction instead of the
                    # TextSensorPublishAction class. Follow that exact action's
                    # function so an unrelated timestamp lambda cannot pass.
                    apply = re.search(r"new\(" + action + r"\) ApplyAction<(\w+), float>\(\)", source)
                    assert apply, fixture
                    definition = re.search(r"static void " + apply[1] + r"\([^;]+?\) \{", source)
                    assert definition, fixture
                    start = definition.start()
                    body = source[start:source.index("\n}", start)]
                    assert "::charger_power_received->publish_state(" in body, fixture
                    assert "homeassistant_time->utcnow()" in body, fixture
                    assert "!received.is_valid()" in body, fixture
                    assert 'received.strftime("%Y-%m-%dT%H:%M:%SZ")' in body, fixture
            else:
                # ESPHome 2026.11 attaches the action as a plain function.
                # Follow that exact function so an unrelated lambda cannot pass.
                direct = re.search(r"tesla_charger_power_sensor->add_on_raw_state_callback\((\w+)\);", source)
                assert direct, fixture
                body = function_body(source, direct[1])
                assert body is not None, fixture
                assert "::charger_power_received->publish_state(" in body, fixture
                assert "homeassistant_time->utcnow()" in body, fixture
                assert "!received.is_valid()" in body, fixture
                assert 'received.strftime("%Y-%m-%dT%H:%M:%SZ")' in body, fixture
            assert '!received.is_valid()' in source, fixture
            assert 'return std::string("unavailable")' in source, fixture
            assert 'received.strftime("%Y-%m-%dT%H:%M:%SZ")' in source, fixture
        else:
            assert "charger_power_received" not in source, fixture
    print("OK: default and opt-in IDs, unit and filter overrides, raw callback, shared clock and timestamp codegen")


if __name__ == "__main__":
    main()
