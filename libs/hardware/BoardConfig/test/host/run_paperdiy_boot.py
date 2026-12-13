#!/usr/bin/env python3
"""PaperDIY bring-up (PaperDiyBoard.h) against a model M5PM1, built with sanitizers."""
from pathlib import Path
import os
import subprocess
import tempfile

here = Path(__file__).resolve().parent
hardware = here.parents[2]
stubs = hardware / "BatteryMonitor/test/host/stubs"
SCENARIOS = ("healthy", "led-off-at-bring-up", "snapshot-text", "snapshot-reads", "snapshot-bus-failure", "snapshot-schedule", "press-timer",
             "press-timer-at-start", "epd-power", "lit-rail-stays-up", "retries-after-failure", "button-config-failure", "charge-enable-failure", "charger-status-failure", "panel-supply-failure", "display-request-retries", "display-request-gives-up",
             "long-press-retried", "wake-read-failure", "charging", "power-button", "power-button-clock-wrap",
             "power-button-broken-bus", "power-button-rate", "power-button-at-start", "double-off-not-fatal", "double-off-disabled", "double-off-retried", "power-button-level", "status-led",
             "status-led-broken-bus")

with tempfile.TemporaryDirectory(prefix="paperdiy-boot-") as temporary:
    exe = Path(temporary) / "paperdiy_boot"
    args = [os.environ.get("CXX", "c++"), "-std=c++20", "-O0", "-g", "-Wall", "-Wextra", "-Werror",
            "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-DFREEINK_DEVICE_PAPERDIY=1",
            "-I", str(stubs), "-I", str(hardware / "BoardConfig/include")]
    subprocess.run([*args, str(here / "paperdiy_boot_test.cpp"), "-o", str(exe)], check=True)
    for scenario in SCENARIOS:
        subprocess.run([str(exe), scenario], check=True)
