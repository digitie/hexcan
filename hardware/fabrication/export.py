"""Export one current board using KiCad 10's Python (pcbnew) and kicad-cli."""
import argparse
import csv
import hashlib
import io
import re
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

import pcbnew


def write_csv(path, columns, rows):
    with path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.writer(stream)
        writer.writerow(columns)
        writer.writerows(rows)


def assembly(out, parts, positions):
    out.mkdir(exist_ok=True)
    grouped = {}
    placements = []
    for pos in positions:
        ref = pos["Ref"]
        value, footprint, code = parts[ref]
        external = ref == "L102" and not code and value == "74438335022 2.2uH"
        if not external and not re.fullmatch(r"C[0-9]+", code):
            raise ValueError(f"{ref}: invalid LCSC code {code}")
        grouped.setdefault((value, footprint, code), []).append(ref)
        placements.append((ref, pos["PosX"], pos["PosY"], pos["Side"].capitalize(),
                           f"{float(pos['Rot']) % 360:.6f}"))
    write_csv(out / "BOM.csv", ["Comment", "Designator", "Footprint", "LCSC Part #", "Quantity"],
              [(v, ",".join(refs), fp, code, len(refs)) for (v, fp, code), refs in grouped.items()])
    write_csv(out / "CPL.csv", ["Designator", "Mid X", "Mid Y", "Layer", "Rotation"], placements)


def export(tag, cli, tmp, out):
    root = Path(__file__).resolve().parents[1]
    name = "twocan" if tag == "TwoCAN" else "Gateway_" + tag
    project = root / "TwoCAN" if tag == "TwoCAN" else root / "HexCAN" / name
    board_file = project / (name + ".kicad_pcb")
    sch = board_file.with_suffix(".kicad_sch")
    board = pcbnew.LoadBoard(str(board_file))
    if board.GetCopperLayerCount() != 4:
        raise ValueError(f"{tag}: expected a four-layer board")
    origin = board.GetDesignSettings().GetAuxOrigin()
    def xy(point):
        return (pcbnew.ToMM(point.x - origin.x), pcbnew.ToMM(origin.y - point.y))
    def run(*args):
        subprocess.run([str(cli), *map(str, args)], check=True)
    cam = tmp / "gerber"
    cam.mkdir()
    run("pcb", "export", "gerbers", "--disable-aperture-macros", "--use-drill-file-origin",
        "--layers", "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Mask,B.Mask,F.Paste,B.Paste,F.Silkscreen,B.Silkscreen,Edge.Cuts",
        "-o", cam, board_file)
    run("pcb", "export", "drill", "--excellon-separate-th", "--drill-origin", "plot",
        "-o", cam, board_file)
    run("sch", "export", "netlist", "--format", "kicadxml", "-o", tmp / "net.xml", sch)
    run("pcb", "export", "pos", "--format", "csv", "--units", "mm", "--exclude-dnp",
        "--use-drill-file-origin", "-o", tmp / "pos.csv", board_file)
    positions = list(csv.DictReader(io.StringIO((tmp / "pos.csv").read_text("utf-8-sig"))))
    parts = {}
    for comp in ET.parse(tmp / "net.xml").findall("./components/comp"):
        ref = comp.get("ref")
        if comp.find("property[@name='dnp']") is not None:
            continue
        # These are artwork (test lands, pigtails and normally open solder jumpers).
        if ref.startswith("TP") or (tag == "Base" and ref in {"J101", "J104"}) or (
            tag == "Addon" and ref in {"JP201", "JP202", "JP203"}
        ):
            continue
        parts[ref] = (comp.findtext("value"), comp.findtext("footprint"),
                      comp.findtext("fields/field[@name='LCSC']", ""))
    refs = [pos["Ref"] for pos in positions]
    if len(set(refs)) != len(refs) or set(parts) != set(refs):
        raise ValueError(f"{tag}: ambiguous BOM/CPL membership: {set(parts) ^ set(refs)}")
    pin_rows = []
    for pos in positions:
        fp = board.FindFootprintByReference(pos["Ref"])
        x, y = xy(fp.GetPosition())
        side = "bottom" if fp.GetLayer() == pcbnew.B_Cu else "top"
        if abs(x-float(pos["PosX"])) > 0.00001 or abs(y-float(pos["PosY"])) > 0.00001 or side != pos["Side"]:
            raise ValueError(f"{pos['Ref']}: position or side differs from PCB")
        pad = fp.FindPadByNumber("1")
        if pad:
            px, py = xy(pad.GetPosition())
            pin_rows.append((pos["Ref"], side, f"{px:.6f}", f"{py:.6f}"))
    if tag in ("Addon", "TwoCAN"):
        if parts["U201"][0::2] != ("STM32G474CEU6", "C1235412"):
            raise ValueError("U201 must be the 512 KiB UFQFPN G474")
    if tag == "TwoCAN":
        if not {"D302", "R304", "C303"} <= parts.keys():
            raise ValueError("TwoCAN release requires the LIN commander parts")
        if not parts["L102"][2]:
            print("TwoCAN L102 needs global sourcing for Würth 74438335022 before assembly")
    if tag == "Addon":
        buffers = {"U208", "U209", "U210"}
        if not all(parts.get(ref, ("", "", ""))[2] == "C5217868" for ref in buffers):
            raise ValueError("Bidirectional Add-on requires C5217868 at U208, U209 and U210")
    out.mkdir(exist_ok=True, parents=True)
    assembly(out, parts, positions)
    write_csv(out / "pad1-reference.csv", ["Designator", "Layer", "Pad 1 X (mm)", "Pad 1 Y (mm)"], pin_rows)
    for side, layer in (("top", "F.Fab"), ("bottom", "B.Fab")):
        run("pcb", "export", "pdf", "--mode-single", "--layers", layer + ",Edge.Cuts",
            "--sketch-pads-on-fab-layers", "--exclude-value", "--black-and-white",
            *(["--mirror"] if side == "bottom" else []), "-o", out / (side + "-assembly.pdf"), board_file)
    copper = {path.suffix for path in cam.iterdir()} & {".gtl", ".g1", ".g2", ".gbl"}
    if len(copper) != 4:
        raise ValueError(f"{tag}: missing copper Gerbers, found {sorted(copper)}")
    with ZipFile(out / (tag + "-PCB.zip"), "w", ZIP_DEFLATED) as z:
        for path in sorted(cam.iterdir()):
            z.write(path, path.name)
    print(f"{tag}: {len(parts)} placements, board SHA-256 {hashlib.sha256(board_file.read_bytes()).hexdigest()}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("board", choices=["Base", "Addon", "TwoCAN"])
    parser.add_argument("--cli", default=shutil.which("kicad-cli") or "kicad-cli")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as stage:
        export(args.board, args.cli, Path(stage), Path(__file__).resolve().parent / args.board)
