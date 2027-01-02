"""Audit critical MirrorIMS connections from a fresh KiCad XML netlist."""
from pathlib import Path
import csv
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

board = Path(__file__).resolve().parents[2] / "MirrorIMS"
with tempfile.TemporaryDirectory() as tmp:
    xml = Path(tmp) / "mirror.xml"
    subprocess.run([sys.argv[1] if len(sys.argv) > 1 else "kicad-cli",
                    "sch", "export", "netlist", "--format", "kicadxml",
                    "-o", str(xml), str(board / "MirrorIMS.kicad_sch")], check=True)
    tree = ET.parse(xml)
nets = {net.get("name").lstrip("/"):
        {node.get("ref") + "." + node.get("pin") for node in net.findall("node")}
        for net in tree.findall(".//nets/net")}
expected = {
    "BATT": "J101.1 D101.1 C101.1 Q101.5 U101.5 C102.2 R101.1 R103.1",
    "SRC": "Q101.1 Q101.2 Q101.3 Q102.1 Q102.2 Q102.3 U101.8",
    "GATE": "Q101.4 Q102.4 U101.6",
    "VM": "Q102.5 D102.1 C103.1 U102.2 U102.3 C104.1 C105.1 R203.1 U301.7 C302.1 U401.5 C401.1 C402.1",
    "LIN": "J101.3 D301.2 C301.1 U301.6",
    "LIN_TX": "U301.4 R302.2 U201.19",
    "LIN_RX": "U301.1 R301.2 U201.21",
    "ID_L_N": "U201.22 R205.1",
    "ID_R_N": "U201.23 R206.1",
    "LIN_EN": "U301.2 R303.1 U201.17",
    "NRST": "U504.1 U102.4 U202.1 U201.6 J201.5 U501.3 C203.1 R201.2",
    "SWCLK": "U201.25 J201.4 R202.1",
    "SWDIO": "U201.24 J201.3",
    "HB": "U201.16 U501.2 R502.1",
    "WD_OK": "U501.5 U502.6",
    "ARM": "U201.29 U502.1 R503.1",
    "COIL": "U201.20 U502.2 R504.1",
    "AXIS": "U201.14 U502.3 R505.1",
    "DRIVE_X": "U502.10 D501.2",
    "DRIVE_Y": "U502.14 D502.2",
    "WAKE": "U504.4 D501.1 D502.1 R411.1 U401.11",
    "RST_CMD": "U502.13 R413.1",
    "SET_CMD": "U502.9 R412.1",
    "RST_K": "Q402.3 K401.7 D402.2",
    "SET_K": "Q401.3 K401.12 D401.2",
    "M_COM": "U401.6 J401.1",
    "M_SEL": "U401.8 K401.4",
    "M_Y": "K401.3 J401.2",
    "M_X": "K401.5 J401.3",
    "FB_X_N": "K401.8 R416.2 U201.18",
    "FB_Y_N": "K401.10 R417.2 U201.15",
    "X_RAW": "J402.2 D403.2 D405.1",
    "Y_RAW": "J402.3 D404.2 D406.1",
    "X_HOME_ADC": "R418.2 R420.2 C404.1 U201.11",
    "Y_HOME_ADC": "R419.2 R421.2 C405.1 U201.12",
    "RC_DRV": "U401.3 R404.2 R408.1",
    "RC_MCU": "U201.9 R408.2",
    "FAULT_N": "U504.2 U401.4 U201.10 R405.2",
    "PWM": "U401.13 U504.8 R409.1",
    "DIR": "U401.12 U504.11 R410.1",
    "REARM": "U201.27 U503.1 R506.1",
    "PWM_REQ": "U201.13 U504.9 R507.1",
    "DIR_REQ": "U201.28 U504.12 R508.1",
    "CLR_N": "U504.6 U503.6",
    "SAFE_N": "U504.3 U504.5",
    "PERMIT": "U503.5 U504.10 U504.13",
    "SDA": "U201.31 U401.14 R407.2",
    "SCL": "U201.30 U401.15 R406.2",
}
errors = []
for name, pins in expected.items():
    differences = set(pins.split()) ^ nets.get(name, set())
    if differences:
        errors.append(f"{name} mismatch {sorted(differences)}")
components = {part.get("ref"): part for part in tree.findall("./components/comp")}
for ref in ("R205", "R206"):
    part = components[ref]
    if (ref + ".2" not in nets["GND"] or part.findtext("value") != "1k"
            or part.findtext("footprint") != "Resistor_SMD:R_0402_1005Metric"
            or (part.find("./property[@name='dnp']") is not None) != (ref == "R206")):
        errors.append(f"{ref} ground, value, package or default stuffing mismatch")
common = {ref for ref in components if not ref.startswith(("J", "#"))} - {"R205", "R206"}
for side, selected in (("LH", "R205"), ("RH", "R206")):
    with (board / f"{side}-assembly.csv").open(encoding="utf-8-sig") as src:
        items = list(csv.DictReader(src))
    if len(items) != len(common) + 1 or {r["Ref"] for r in items} != common | {selected}:
        errors.append(f"{side} assembly selection mismatch")
    for row in items:
        if row["Val"] != components[row["Ref"]].findtext("value"):
            errors.append(f"{side} {row['Ref']} value mismatch")
if errors:
    sys.exit("\n".join(errors))
print(f"PASS {len(expected)} complete nets and {sum(len(nets[n]) for n in expected)} pin assignments")
