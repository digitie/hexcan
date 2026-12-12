"""Run the production slot discovery against simulated SPI mailboxes with a host C compiler."""
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    tests = Path(__file__).resolve().parent
    firmware = tests.parents[1]
    common = firmware / "third_party/canview/shared"
    slot = firmware / "components/hexcan_slot"
    gateway = firmware / "components/hexcan_gateway"
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        for name in ("sdkconfig.h", "driver/gpio.h", "esp_random.h",
                     "esp_timer.h", "driver/spi_master.h", "esp_attr.h", "esp_rom_gpio.h",
                     "esp_rom_sys.h", "soc/spi_periph.h", "soc/gpio_sig_map.h", "freertos/semphr.h",
                     "freertos/FreeRTOS.h", "freertos/task.h", "hexcan_ota.h"):
            header = root / name
            header.parent.mkdir(parents=True, exist_ok=True)
            header.write_text("/* SDK services are provided by the test. */\n")
        include = [root, tests.parent / "interface", tests.parent / "platform/esp32c6",
                   slot / "include", gateway / "include", common / "interface", common / "protocol/include",
                   firmware / "components/hexcan_watchdog/include"]
        exe = root / ("spi-bus.exe" if os.name == "nt" else "spi-bus")
        subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-Wno-unused-parameter", *["-I" + str(path) for path in include],
                        str(tests / "test_spi_bus.c"), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
        for profile in ("OFF", "A", "B", "DUAL", "PARK"):
            config = (["-DCONFIG_HEXCAN_SLOT_DUAL", "-DCONFIG_HEXCAN_PARK_POWER"]
                      if profile == "PARK" else ["-DCONFIG_HEXCAN_SLOT_" + profile])
            exe = root / ("inventory.exe" if os.name == "nt" else "inventory")
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra",
                            "-Werror", "-Wno-unused-parameter", *config,
                            *["-I" + str(path) for path in include], str(tests / "test_inventory.c"),
                            str(slot / "slot.c"), str(gateway / "wire.c"), str(gateway / "gateway.c"),
                            str(gateway / "id_wire.c"), str(gateway / "id_inventory.c"),
                            str(common / "protocol/src/canview_wire.c"),
                            "-o", str(exe)], check=True)
            subprocess.run([str(exe), "power-lease"] if profile == "PARK" else [str(exe)], check=True)
            if profile not in ("OFF", "PARK"):
                for fault in ("short-write", "read-error", "late-error", "stalled", "irq"):
                    subprocess.run([str(exe), fault], check=True)
            if profile == "DUAL":
                subprocess.run([str(exe), "gateway"], check=True)
            print(profile, "OK", flush=True)
        (root / "esp_err.h").write_text("typedef int esp_err_t;\n")
        exe = root / ("park-power.exe" if os.name == "nt" else "park-power")
        subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-DCONFIG_HEXCAN_PARK_POWER=1", *["-I" + str(path) for path in include],
                        "-I" + str(firmware / "components/hexcan_pair/include"),
                        "-I" + str(firmware / "third_party/canview/protocol"), str(tests / "test_park_power.c"),
                        str(common / "protocol/src/canview_wire.c"), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
        module = tests.parent / "module"
        include = [tests.parent / "interface", module, firmware / "components/hexcan_ota/include",
                   slot / "include", common / "interface", common / "protocol/include"]
        exe = root / ("stm-update.exe" if os.name == "nt" else "stm-update")
        subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                        *["-I" + str(path) for path in include], str(tests / "test_stm_rom.c"),
                        str(module / "stm_rom.c"), str(module / "stm_program.c"),
                        str(common / "protocol/src/canview_wire.c"),
                        "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
