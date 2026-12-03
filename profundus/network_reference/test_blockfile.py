import hashlib
import io
import struct
import unittest
from audit_blockfile import audit
from legacy import MAGIC, GENESIS, GENESIS_TX, genesis_header


class BlockfileAudit(unittest.TestCase):
    def setUp(self):
        payload = genesis_header() + b"\x01" + GENESIS_TX
        self.raw = MAGIC + struct.pack("<I", len(payload)) + payload
        self.kw = dict(expected_height=0, expected_tip=GENESIS,
                       expected_work=f"{0x100010001:064x}",
                       expected_digest=hashlib.sha256(self.raw).hexdigest())

    def test_valid_genesis_fixture(self):
        self.assertEqual(audit(io.BytesIO(self.raw), **self.kw)["records"], 1)

    def test_corruption(self):
        for data in (b"", self.raw[:-1], b"\0"+self.raw[1:],
                     self.raw[:-1]+b"\x01", self.raw+self.raw):
            with self.subTest(length=len(data)):
                with self.assertRaises(ValueError):
                    audit(io.BytesIO(data), **self.kw)

    def test_wrong_expected_digest(self):
        with self.assertRaises(ValueError):
            audit(io.BytesIO(self.raw), **dict(self.kw, expected_digest="0"*64))

if __name__ == "__main__":
    unittest.main()
