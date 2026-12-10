"""Run the production slot discovery against simulated UARTs with a host C compiler."""
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    tests = Path(__file__).resolve().parent
    firmware = tests.parents[1]
    common = firmware / "third_party/canview/shared"
    slot = firmware / "components/hexcan_slot"
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        for name in ("sdkconfig.h", "driver/gpio.h", "driver/uart.h", "esp_random.h",
                     "esp_timer.h", "freertos/FreeRTOS.h", "freertos/task.h", "hexcan_ota.h"):
            header = root / name
            header.parent.mkdir(parents=True, exist_ok=True)
            header.write_text("/* SDK services are provided by the test. */\n")
        include = [root, tests.parent / "interface", tests.parent / "platform/esp32c6",
                   slot / "include", common / "interface", common / "protocol/include",
                   firmware / "components/hexcan_watchdog/include"]
        for profile in ("OFF", "A", "B", "DUAL"):
            exe = root / ("inventory.exe" if os.name == "nt" else "inventory")
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra",
                            "-Werror", "-Wno-unused-parameter", "-DCONFIG_HEXCAN_SLOT_" + profile,
                            "-DCONFIG_ESP_CONSOLE_USB_SERIAL_JTAG", "-DCONFIG_ESP_CONSOLE_SECONDARY_NONE",
                            *["-I" + str(path) for path in include], str(tests / "test_inventory.c"),
                            str(slot / "slot.c"), str(common / "protocol/src/canview_wire.c"),
                            "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
            if profile != "OFF":
                for fault in ("short-write", "read-error", "late-error", "stalled"):
                    subprocess.run([str(exe), fault], check=True)
            print(profile, "OK", flush=True)


if __name__ == "__main__":
    main()
