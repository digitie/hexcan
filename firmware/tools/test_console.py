from gateway_capture import parse_record
from gateway_config import envelope,decode,restore,export
from replay import replay
import json
import unittest


class ConsoleTests(unittest.TestCase):
    def test_config(self):
        raw=b"G\x03"+bytes(421)
        doc=envelope(raw)
        self.assertEqual(decode(doc),raw)
        with self.assertRaises(ValueError):
            decode(dict(doc,crc="00000000"))
        class Echo:
            def write(self,command):
                if command.endswith(b"EXPORT\n"):
                    self.lines=[f"HXPROFILE BEGIN 423 {doc['crc']}".encode(),
                                b"HXPROFILE DATA 0 "+raw.hex().encode()]
                else:
                    self.lines=[]
                self.lines.append(b"HXPROFILE OK")
                return len(command)
            def readline(self,n):
                return self.lines.pop(0)
        self.assertEqual(export(Echo()),doc)
        restore(Echo(),doc)

    def test_replay(self):
        first=parse_record("HXFRAME 1 2 1 1200 400 A.HS1 00 00 000005a0 2 CAFE")
        second=dict(first,sequence=5,controller_us=2200)
        marker=dict(type="gap",session=1,previous=2,next=5,lost=2)
        loss=parse_record("HXLOSS 1 1 A.HS1 1 2 3 4 5")
        frames=[]
        stats=replay(map(json.dumps,[first,loss,marker,second]),0,frames.append)
        self.assertEqual(frames,[first,second])
        self.assertEqual(stats["gaps"],2)
        self.assertEqual(stats["last_loss"]["A.HS1"]["slot_tx_refused"],5)
        for fail in (dict(loss,session=5),first,dict(second,generation=2),dict(second,data="ff"),marker):
            with self.assertRaises(ValueError):
                replay(map(json.dumps,[first,fail]),0,frames.append)


if __name__=="__main__":
    unittest.main()
