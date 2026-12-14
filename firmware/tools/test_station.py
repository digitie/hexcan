import unittest
from station import verify


class StationTest(unittest.TestCase):
    macs = dict(controller="020000000001", display="020000000002", debug="020000000003")
    line = ("HXINFO board=ws-c6-tpms-mock-v2 layout=c6-16m-ab4m-v1 role=1 "
            "mac=020000000001 release=4 slot=ota_0 confirmed=1 trust=1 err=0 stk=512 "
            "nodes=020000000001,020000000002,020000000003")

    def test_fixture_is_explicit(self):
        self.assertEqual(verify("controller", self.macs, self.line, True)["release"], "4")
        with self.assertRaises(ValueError):
            verify("controller", self.macs, self.line, False)

    def test_reject_mismatch(self):
        for old, new in [("confirmed=1", "confirmed=0"), ("trust=1", "trust=0"),
                         ("err=0", "err=1"), ("stk=512", "stk=511"),
                         ("000003", "000004"), ("role=1", "role=1 role=1"),
                         ("ota_0", "unknown"), ("release=4", "release=0")]:
            with self.subTest(field=old), self.assertRaises(ValueError):
                verify("controller", self.macs, self.line.replace(old, new), True)


if __name__ == "__main__":
    unittest.main()
