"""Check the Rev D interlock against a KiCad XML netlist. No third-party modules."""
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

board = Path(__file__).resolve().parents[2] / "TwoCAN" / "twocan.kicad_sch"
with tempfile.TemporaryDirectory() as tmp:
    export = Path(tmp) / "circuit.xml"
    subprocess.run([sys.argv[1] if len(sys.argv) > 1 else "kicad-cli", "sch", "export",
                    "netlist", "--format", "kicadxml", "-o", str(export), str(board)], check=True)
    xml = ET.parse(export)

nets = {net.get("name").lstrip("/"): {f"{n.get('ref')}.{n.get('pin')}" for n in net.findall("node")}
        for net in xml.findall(".//nets/net")}
values = {part.get("ref"): part.findtext("value") for part in xml.findall(".//components/comp")}


def check(name, pins):
    delta = set(pins.split()) ^ nets.get(name, set())
    if delta:
        raise ValueError(f"{name} unexpected or missing: {sorted(delta)}")
    print(name, pins)


check("STM_HB", "U201.18 U401.2 R403.1")
check("ESP_HB", "U104.19 U401.10 R404.1")
check("ESP_GRANT", "U104.24 U403.6 R405.1")
check("RUN_OK", "U402.4 U401.3 U401.11")
check("STM_ALIVE", "U401.13 U403.1")
check("ESP_ALIVE", "U401.5 U403.3")
check("TX_OE", "U403.4 R406.1 U404.5 U405.5 U406.5")
check("MCU_NRST", "U201.7 J202.5 R201.2 C201.1 R253.1 U101.4 U102.8 U402.2 U103.3")
check("ESP_EN", "C112.1 R110.2 TP102.1 U104.8 U105.3")
for index, (ref, cap, delay, top, trim, low) in enumerate((
    ("U103", "C109", "C114", "R116", "R117", "R118"),
    ("U105", "C113", "C115", "R119", "R120", "R121"),
), 1):
    expected = {ref: "TPS3842A011DRLRQ1", cap: "100n", delay: "6.8n",
                top: "160k 0.1%", trim: "470R 0.1%", low: "47.5k 0.1%"}
    if any(values[r] != v for r, v in expected.items()):
        raise ValueError(ref)
    check(f"UV{index}", f"{ref}.2 {trim}.2 {low}.1")
    check(f"DIV{index}", f"{top}.2 {trim}.1")
    check(f"DLY{index}", f"{ref}.6 {delay}.1")
    if not {f"{ref}.1", f"{cap}.1", f"{top}.1"} <= nets["3V3_SYS"]:
        raise ValueError(f"{ref} supply")
    if not {f"{ref}.5", f"{cap}.2", f"{delay}.2", f"{low}.2"} <= nets["GND"]:
        raise ValueError(f"{ref} ground")
    if not any(n.startswith("unconnected-") and pins == {f"{ref}.4"} for n, pins in nets.items()):
        raise ValueError(f"{ref} CTS must be open")
check("CT1", "C401.1 U401.14")
check("RC1", "C401.2 R401.2 U401.15")
check("CT2", "C402.1 U401.6")
check("RC2", "C402.2 R402.2 U401.7")
for i, (name, pin, output, phy, pull) in enumerate([
    ("HS1_TX_MCU", 34, "HS1_TXD", "U202.1", "R240"),
    ("HS2_TX_MCU", 44, "HS2_TXD", "U215.1", "R241"),
    ("LIN_TX", 10, "LIN_TXD", "U301.4", "R303"),
]):
    gate = f"U{404+i}"
    check(name, f"U201.{pin} {gate}.3 R{407+i}.2")
    check(output, f"{gate}.4 {phy} {pull}.2")
    if values[gate] != "TXU0101DCKR" or values[pull] != "10k":
        raise ValueError(gate)
    if not {f"{pull}.1", f"R{407+i}.1", f"{gate}.1", f"{gate}.6"} <= nets["3V3_SYS"]:
        raise ValueError(f"{gate} bias")
    if f"{gate}.2" not in nets["GND"]:
        raise ValueError(f"{gate} ground")

for r in ("R403", "R404", "R405", "R406"):
    if values[r] != "10k" or f"{r}.2" not in nets["GND"]:
        raise ValueError(f"{r} pull-down")
check("SPI_CS_N", "U104.26 U201.12 R113.2")
check("SCK_SRC", "U104.27 R115.1")
check("SPI_SCK", "R115.2 U201.13")
check("SPI_MISO", "U104.28 U201.14")
check("SPI_MOSI", "U104.29 U201.15")
check("IRQ_N", "U104.25 U201.17 R114.2")
print("PASS: schematic pin topology only. Electrical behavior and timing require bench tests.")
