"""Verify the packed K10 firmware, initial vectors and archived v8 app headers."""
import struct
from pathlib import Path
from zlib import crc32

root = Path(__file__).resolve().parents[2]
build = root / "build/Fusion"
data = (build / "f4hwn.fusion.bin").read_bytes()
tag, length, size, checksum = struct.unpack("<4sIII", data[-16:])
assert tag == b"FWAT" and len(data) == length + size + 16
assert length <= 0x1e000 and size <= 0x4000 and crc32(data[:-16]) == checksum
image, pack = data[:length], data[length:-16]
stack, reset = struct.unpack_from("<II", image)
assert stack == 0x20004000 and reset & 1 and 0x08002000 < reset < 0x08002000 + length
magic, version, header, payload, crc, ident = struct.unpack("<4sHHII16s", pack[:32])
assert (magic, version, header, payload, crc) == (b"FWA1", 1, 32, size-32, crc32(pack[32:]))
assert ident in image and b'GOGUFW v0.1.3' in image and b'v8.0 GOGU 0.1.3' in image
assert b'GOGUFW APPS' in data and not any(x in data for x in (b'APCall',b'F4HWN', b'AprsRx', b'AprsAk', b'AprsBn'))
assert all(label in pack for label in (b'APBcn',b'APPos', b'APFix', b'APPwr', b'NO GPS FIX'))
assert bytes.fromhex('48 68 58 48 00 09 0d 0b 09') in pack
print("PASS: APRS position source, fixed coordinates, power, NO GPS FIX and sleep glyph in asset pack")
print("PASS: vectors, version, image and asset identifiers, CRCs, free image bytes", 0x1e000-length)
cache = (build / "build.ninja").read_text()
caps = 32
for key, bit in [('FMRADIO',1), ('FEAT_F4HWN_OVERLAY_INFO',8), ('FEAT_F4HWN_OVERLAY_BEAM',16),
                 ('USB',64), ('FEAT_F4HWN_EXT_FLASH_RW',128)]:
    if '-DENABLE_'+key+' ' in cache:
        caps |= bit
catalog = root / "archive/apps/v8.0.0"
if not catalog.exists():
    print("SKIP: optional external Fusion 8.0.0 app archive is absent")
    raise SystemExit(0)
apps = sorted(catalog.glob("*.app"))
assert apps
unsupported = []
for app in apps:
    blob = app.read_bytes()
    magic, hv, abi, api, n, crc, entry, flags, name, ver, vma, need, a, ac = struct.unpack_from("<4sHBBIIHH16s16sIIHH",blob)
    paged = flags & 0x1000
    assert (magic,hv,abi,vma) == (b'FAP1',2,1,0x20000280) and 1 <= api <= 5, app
    assert flags & 1 and (not paged or api >= 5) and entry % 2 == 0 and entry <= n-2, app
    assert n <= (262144 if paged else 4096) and len(blob) == 64+n+a, app
    assert (n+4095)//4096 + (max(0,a-3840)+4095)//4096 + ((flags>>4)&15) <= 64, app
    assert crc32(blob[64:64+n]) == crc and crc32(blob[64+n:]) & 65535 == ac, app
    if need & ~caps or app.stem in ('APRS','RFLog'):
        unsupported.append(app.stem)
print("PASS: checked",len(apps),"app headers, ABI, VMA, sizes and CRCs. Service exclusions:",unsupported)
assert set(unsupported) == {'APRS','RFLog'}
