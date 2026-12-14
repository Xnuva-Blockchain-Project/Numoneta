"""Evidence-derived historical reference, not native consensus or activation."""
import hashlib
import struct

GENESIS = "00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538"
MERKLE = "86f66413faa11cb678541c8b635a42845cefe9951ed528fb20e0306be22500d2"
GENESIS_TX = bytes.fromhex(
    "01000000010000000000000000000000000000000000000000000000000000000000000000"
    "ffffffff4904ffff001d0104415468652054696d65732031382f5365702f3230313720476f"
    "6f676c65204a6f696e7320496e646961277320636173686c657373207061796d656e747320"
    "72757368ffffffff016400000000000000434104678afdb0fe5548271967f1a67130b7105cd"
    "6a828e03909a67962e0ea1f61deb649f6bc3f4cef38c4f35504e51ec112de5c384df7ba0"
    "b8d578a4c702b6bf11d5fac00000000"
)
MAGIC = bytes.fromhex("0d1c8152")
P2P_PORT = 23247
P2PKH, P2SH, WIF = 65, 5, 193
XPUB, XPRV = bytes.fromhex("0488b21e"), bytes.fromhex("0488ade4")
SPACING, TIMESPAN = 60, 600
INTERVAL = TIMESPAN // SPACING
POW_LIMIT = int("00000000" + "ff" * 28, 16)
TIP_HEIGHT = 175168


def sha256d(data):
    return hashlib.sha256(hashlib.sha256(data).digest()).digest()


def genesis_header():
    return (struct.pack("<I", 1) + bytes(32) + sha256d(GENESIS_TX)
            + struct.pack("<III", 1505736000, 0x1d00ffff, 676078011))


def decode_compact(bits):
    if not 0 <= bits <= 0xffffffff:
        raise ValueError("invalid compact width")
    size, word = bits >> 24, bits & 0x007fffff
    if size <= 3:
        word >>= 8 * (3 - size)
        target = word
    else:
        target = word << (8 * (size - 3))
    negative = word != 0 and bool(bits & 0x00800000)
    overflow = word != 0 and (size > 34 or (word > 0xff and size > 33)
                              or (word > 0xffff and size > 32))
    if negative or overflow or not 0 < target <= POW_LIMIT:
        raise ValueError("invalid historical target")
    return target


def encode_compact(target):
    if not 0 <= target <= POW_LIMIT:
        raise ValueError("invalid target")
    size = (target.bit_length() + 7) // 8
    compact = target << (8 * (3-size)) if size <= 3 else target >> (8*(size-3))
    if compact & 0x00800000:
        compact >>= 8
        size += 1
    return compact | (size << 24)


def check_work(header, bits):
    if len(header) != 80 or struct.unpack_from("<I", header, 72)[0] != bits:
        return False
    try:
        return int.from_bytes(sha256d(header), "little") <= decode_compact(bits)
    except ValueError:
        return False


def next_bits(height, previous_bits, last_time, first_time=None):
    """Mainnet historical candidate height. Caller supplies authenticated times.
    At height divisible by 10, first_time is timestamp at height-10.
    No minimum-difficulty exception on historical mainnet.
    """
    if not 1 <= height <= TIP_HEIGHT:
        raise ValueError("outside historical reference scope")
    previous = decode_compact(previous_bits)
    if height % INTERVAL:
        return previous_bits
    if first_time is None:
        raise ValueError("missing interval ancestor")
    elapsed = max(TIMESPAN//4, min(TIMESPAN*4, last_time-first_time))
    # Product cannot overflow 256 bits under this 224-bit PoW limit and clamp.
    target = min(POW_LIMIT, previous * elapsed // TIMESPAN)
    return encode_compact(target)
