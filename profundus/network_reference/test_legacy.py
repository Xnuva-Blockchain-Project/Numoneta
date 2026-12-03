import unittest
import struct
from legacy import *


class HistoricalNetwork(unittest.TestCase):
    def test_genesis(self):
        header = genesis_header()
        self.assertEqual(len(header), 80)
        self.assertEqual(len(GENESIS_TX), 200)
        self.assertEqual(len(header + b"\x01" + GENESIS_TX), 281)
        self.assertEqual(sha256d(GENESIS_TX)[::-1].hex(), MERKLE)
        self.assertEqual(sha256d(header)[::-1].hex(), GENESIS)
        self.assertTrue(check_work(header, 0x1d00ffff))
        self.assertFalse(check_work(header, 0x1c00ffff))

    def test_network(self):
        self.assertEqual((MAGIC.hex(), P2P_PORT), ("0d1c8152",23247))
        self.assertEqual((P2PKH,P2SH,WIF),(65,5,193))
        self.assertEqual((XPUB.hex(),XPRV.hex()),("0488b21e","0488ade4"))
        self.assertEqual(INTERVAL,10)

    def test_compact(self):
        self.assertEqual(encode_compact(POW_LIMIT),0x1d00ffff)
        for bits in (0,0x1d80ffff,0x23000001,0x1d010000,0x01000001):
            with self.assertRaises(ValueError):
                decode_compact(bits)
        for bits in (0x1d00ffff,0x1c0ffff0,0x1c123456,0x1b0404cb):
            self.assertEqual(encode_compact(decode_compact(bits)),bits)

    def test_retarget(self):
        bits=0x1c0ffff0
        self.assertEqual(next_bits(9,bits,600),bits)
        self.assertEqual(next_bits(10,bits,600,0),bits)
        self.assertEqual(next_bits(10,bits,150,0),0x1c03fffc)
        self.assertEqual(next_bits(10,bits,-1,0),0x1c03fffc)
        self.assertEqual(next_bits(10,bits,2400,0),0x1c3fffc0)
        self.assertEqual(next_bits(10,bits,99999,0),0x1c3fffc0)
        self.assertEqual(next_bits(10,0x1d00ffff,2400,0),0x1d00ffff)
        with self.assertRaises(ValueError):
            next_bits(10,bits,600)
        with self.assertRaises(ValueError):
            next_bits(TIP_HEIGHT+1,bits,600,0)

if __name__ == "__main__":
    unittest.main()
