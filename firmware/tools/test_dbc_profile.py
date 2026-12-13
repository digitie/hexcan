import json
from pathlib import Path
import unittest
from dbc_profile import generate

folder = Path(__file__).resolve().parents[1] / "tpms-viewer/profile"
source = (folder / "bench.dbc").read_text()
selection = json.loads((folder / "bench.json").read_text())


class ProfileTests(unittest.TestCase):
    def test_reject(self):
        for old, new in (("16@1", "33@1"), ("23|16", "63|16"), ("Current :", "Current m1 :"),
                         ("0.1,0", "0,0"), ("0.1,0", "1e999,0"), ("Voltage", "Unknown"),
                         ("[0|800]", "[800|0]"), ("1440", "2048")):
            with self.subTest(new=new), self.assertRaises(ValueError):
                generate(source.replace(old, new), selection)
        for entries in ([], selection * 2, [dict(selection[0], label='bad"')], [dict(selection[0], timeout_ms=-1)]):
            with self.assertRaises(ValueError):
                generate(source, entries)
        for extra in (source, "SIG_VALTYPE_ 1440 Voltage : 1;", "SG_MUL_VAL_ 1440 Current M 1-3;"):
            with self.assertRaises(ValueError):
                generate(source + extra, selection)

    def test_boundaries(self):
        tabbed = source.replace("BO_ ", "BO_\t").replace("SG_ ", "SG_\t")
        self.assertEqual(generate(tabbed, selection), generate(source, selection))
        with self.assertRaises(ValueError):
            generate(source.replace("BO_ 1440", "BO_ 1440 A: 8 Test\nBO_\t1450"), selection)

    def test_extended(self):
        code = generate(source.replace("1440", str(0x80000001)),
                        [dict(selection[0], message=0x80000001, port="B.HS1")])
        self.assertIn(".ports=8, .format=2, .id=1u", code)


if __name__ == "__main__":
    unittest.main()
