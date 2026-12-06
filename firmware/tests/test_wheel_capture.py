"""Host regressions for silent adapter startup, raw capture and wheel comparisons."""
import io
import json
from pathlib import Path
import queue
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import can
from can.interfaces.pcan import basic

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from donor_bridge import DonorCapture, open_passive
from wheel_capture import FORMAT, Markers, record, write_record
from wheel_report import analyze


class PassiveAdapterTests(unittest.TestCase):
    def test_pcan_fails_before_open_or_shuts_down_after_bad_readback(self):
        args = SimpleNamespace(interface="pcan", channel="PCAN_USBBUS1", bitrate=500000)
        for fault in ("occupied", "preset", "pre-read", "post-read", "filter", "none"):
            with self.subTest(fault=fault), patch.object(basic, "PCANBasic") as api, patch.object(can, "Bus") as bus:
                instance = api.return_value
                instance.SetValue.return_value = int(fault == "preset")
                instance.GetValue.side_effect = [(0, 0 if fault=="occupied" else basic.PCAN_CHANNEL_AVAILABLE),
                    (0, int(fault!="pre-read")), (0, int(fault!="post-read")),
                    (0, 0 if fault=="filter" else basic.PCAN_FILTER_OPEN)]
                if fault == "none":
                    self.assertIs(open_passive(can,args), bus.return_value)
                    self.assertIs(bus.call_args.kwargs["state"], can.BusState.PASSIVE)
                else:
                    with self.assertRaises(RuntimeError):
                        open_passive(can,args)
                    if fault in ("filter", "post-read"):
                        bus.return_value.shutdown.assert_called_once()
                    else:
                        bus.assert_not_called()
        args.bitrate = 499999
        with patch.object(can, "Bus") as bus, self.assertRaises(ValueError):
            open_passive(can,args)
        bus.assert_not_called()

    def test_socketcan_requires_classic_listen_only(self):
        args = SimpleNamespace(interface="socketcan", channel="can0", bitrate=500000)
        for modes in ([], ["LISTEN-ONLY","LOOPBACK"], ["LISTEN-ONLY","FD"], ["LISTEN-ONLY"]):
            settings = dict(ctrlmode=modes, bittiming={"bitrate":500000}, state="ERROR-ACTIVE")
            device = dict(flags=["UP"], mtu=16, linkinfo=dict(info_kind="can",info_data=settings))
            with patch("donor_bridge.subprocess.check_output", return_value=json.dumps([device])), patch.object(can,"Bus") as bus:
                if modes == ["LISTEN-ONLY"]:
                    self.assertIs(open_passive(can,args),bus.return_value)
                else:
                    with self.assertRaises(RuntimeError):
                        open_passive(can,args)
                    bus.assert_not_called()


class CaptureTests(unittest.TestCase):
    def test_donor_evidence_preserves_layouts_and_separates_incomplete_responses(self):
        file = io.StringIO()
        write_record(file, "session", format=FORMAT, source="fixture")
        frames = [(0x593, "a01901234567"), (0x7d6, "022106"),
                  (0x7de, "1022610600000000"), (0x7de, "10126106b65f0000"),
                  (0x7de, "21c6630000b35400"), (0x7de, "2200b05000003535"),
                  (0x7de, "10126106b65f0000"), (0x7de, "2200b05000003535")]
        for i, (identifier, data) in enumerate(frames):
            write_record(file, "frame", host_ns=i*1000000, bus_ns=i*1000000, id=identifier,
                         dlc=len(data)//2, data=data, rx=True, ext=False, fd=False, rtr=False, error=False)
        write_record(file, "end", frames=len(frames))
        result = self.analyze_text(file.getvalue())["donor_evidence"]
        self.assertEqual(result["last_tpms11_candidate"], dict(bus_ns=0, raw=frames[0][1],
                         tpms_lamp_code=0, tread_lamp_code=0, position_warning_nibble=10,
                         status=1, unit_code=3, pressure_bytes=[1,35,69,103]))
        self.assertEqual(result["observed_read_requests"], 1)
        self.assertEqual(result["positive_first_frame_lengths"], {34:1, 18:2})
        self.assertEqual(result["complete_18_byte_candidates"], 1)
        self.assertEqual(result["last_18_byte_payload"], "6106b65f0000c6630000b3540000b0500000")
        self.assertEqual(result["streams"]["0x7de"]["frames"], 6)
        self.assertEqual(result["streams"]["0x316"]["frames"], 0)

    def test_diagnostic_deadline_and_raw_dlc(self):
        first, second, third = map(bytes.fromhex, ("10126106b65f0000", "21c6630000b35400",
                                                   "2200b05000003535"))
        stamp = 1796500000123456000
        for dlc, delta, valid in ((8, 65000000, True), (8, 65000001, False), (9, 100, False)):
            capture = DonorCapture()
            capture.diagnostic_frames(first, 8, stamp)
            capture.diagnostic_frames(second, dlc, stamp + 1)
            self.assertEqual(bool(capture.diagnostic_frames(third, 8, stamp + delta)), valid)

    def analyze_text(self, text, *bounds):
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp)/"run.jsonl"
            log.write_text(text, encoding="utf-8")
            return analyze(log,*bounds)

    def test_recorder_keeps_unknown_and_excluded_frames_and_decodes_1f1(self):
        commands = queue.SimpleQueue()
        commands.put((0, "begin FL forward"))
        file = io.StringIO()
        write_record(file,"session",format=FORMAT,source="donor-can")
        data = bytes.fromhex("dead23614589c7ab")
        messages = [can.Message(arbitration_id=0x1f1, data=data, is_extended_id=False, timestamp=t)
                    for t in (1.0,1.01,1.03)]
        for flag in ("is_extended_id","is_remote_frame","is_error_frame","is_fd","is_rx"):
            options = {"is_extended_id":False, flag:flag!="is_rx"}
            messages.append(can.Message(arbitration_id=0x1f1, **options))
        messages.append(can.Message(arbitration_id=0x555, data=b"\x81", is_extended_id=False))

        def recv(timeout):
            if messages:
                return messages.pop(0)
            commands.put((10**18, "end 2"))
            commands.put((10**18, "quit"))
            return None

        record(SimpleNamespace(recv=recv), file, commands)
        result = self.analyze_text(file.getvalue())
        self.assertEqual(result["frames"],9)
        self.assertEqual(len(result["inventory"]),7)
        self.assertEqual(result["targets"]["0x1f1"]["dlc"],{8:3})
        self.assertEqual(result["targets"]["0x1f1"]["cadence_by_dlc"][8],
                         dict(median_ms=15, p95_ms=20, max_ms=20, intervals=2))
        self.assertEqual(result["turns"][0]["candidate_speed_kmh_min_max"]["0x1f1"],
                         dict(FL=[29.1]*2, FR=[111.0]*2, RL=[192.9]*2, RR=[274.8]*2))
        self.assertIn('"data":"81"',file.getvalue())

    def test_pulse_estimate_requires_coverage_and_unambiguous_delta(self):
        fixture = Path(__file__).resolve().parents[1]/"espnow-mock/tests/wheel-capture-com3.jsonl"
        original = [json.loads(line) for line in fixture.read_text().splitlines()]
        for case in ("good","missing-bounds","gap","equal","mixed","incomplete","high-rate",
                     "rate-violation","half-wrap","lag"):
            with self.subTest(case=case):
                rows = [dict(r) for r in original]
                pulses = [r for r in rows if r.get("id")==0x387]
                if case=="gap":
                    pulses[2]["bus_ns"] += 100_000_000
                elif case=="equal":
                    pulses[1]["bus_ns"] = pulses[0]["bus_ns"]
                elif case=="mixed":
                    pulses[1].update(dlc=8,data=pulses[1]["data"]+"0000")
                elif case=="incomplete":
                    rows.pop()
                elif case=="half-wrap":
                    pulses[1]["data"] = "7c"+pulses[1]["data"][2:]
                elif case=="lag":
                    rows[0]["source"] = "donor-can"
                    for p in pulses:
                        p["host_epoch_ns"] = p["bus_ns"] + 1_000_000_000
                rate = {"missing-bounds":None,"high-rate":7000,"rate-violation":200}.get(case,600)
                result = self.analyze_text("\n".join(map(json.dumps,rows)),25,rate)
                lane = result["turns"][0]["candidate_pulse_by_dlc"]["6"]["FL"]
                self.assertEqual(lane["candidate_raw_per_marked_turn"],10 if case=="good" else None)
        rows = original + [original[0]]
        with self.assertRaises(ValueError):
            self.analyze_text("\n".join(map(json.dumps,rows)))

    def test_marker_errors_preserve_open_turn(self):
        marks, file = Markers(), io.StringIO()
        marks.command("begin RR reverse",10,file)
        for command in ("begin FL forward","end nan","end -1","end 0"):
            with self.assertRaises(ValueError):
                marks.command(command,15,file)
        marks.command("end 1.5",20,file)
        self.assertEqual(json.loads(file.getvalue()),dict(kind="turn",wheel="RR",direction="reverse",
                                                         turns=1.5,start_ns=10,end_ns=20))

    def test_classic_raw_dlc12_is_preserved_without_decoding_its_eight_bytes(self):
        file = io.StringIO()
        write_record(file,"session",format=FORMAT,source="fixture")
        count = 0
        for tick in range(3):
            for identifier in (0x1f1, 0x386, 0x387):
                dlc = 6 if identifier == 0x387 and tick != 1 else 12
                write_record(file,"frame",id=identifier,dlc=dlc,data="11"*min(dlc,8),
                             bus_ns=tick*1_000_000,host_ns=tick*1_000_000,
                             ext=False,fd=False,rtr=False,error=False,rx=True)
                count += 1
        write_record(file,"turn",wheel="RL",direction="reverse",turns=1,start_ns=0,end_ns=3_000_000)
        write_record(file,"end",frames=count)
        turn = self.analyze_text(file.getvalue(),5,100)["turns"][0]
        for identifier in ("0x1f1", "0x386"):
            self.assertEqual(turn["targets"][identifier]["cadence_by_dlc"][12]["intervals"],2)
        self.assertEqual(turn["candidate_speed_kmh_min_max"],{})
        self.assertEqual(turn["targets"]["0x387"]["dlc"],{6:2,12:1})
        self.assertIsNone(turn["targets"]["0x387"]["cadence_by_dlc"][6])
        self.assertEqual(set(turn["candidate_pulse_by_dlc"]),{"6"})
        self.assertIsNone(turn["candidate_pulse_by_dlc"]["6"]["RL"]["candidate_raw_per_marked_turn"])


if __name__ == "__main__":
    unittest.main()
