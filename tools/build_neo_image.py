"""Pack NeoPod into a valid Fosi DAP Neo firmware update image.

Takes a stock Fosi image as template (V1.62 by default), substitutes Module 0 with
NeoPod, updates module 0 metadata, sets version/date, syncs header copy, and fixes CRC32.

NeoPod comes from a freshly linked ELF (--elf), or from an earlier NeoPod image
(--from-image), which moves the same compiled code onto another stock base.
"""
import argparse
import datetime
import re
import struct, sys, hashlib
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parent
sys.path.insert(0, str(REPO / "third_party" / "nanitecfw"))
from rknano_fw import Image, rkcrc, TABLE_OFF, ENTRY_FIELDS
# Known stock templates. Layout differs between them, so nothing below may assume
# a firmware length: V137 ends at 0xC94000 and V162 at 0xCB8000.
STOCK_BASES = {
    '137': ('DP3_V137.img', 'fcc1cd3e35b46f1f8dbcb8da39fcc5eb3f1d469cdfade5e9c6ea3bd71ac6deef'),
    '162': ('DP3_V162-stock.img', 'ff201296d01f485dc7379c2505b95c78451955d49a06e9e5418ce072fe877aa0'),
}
DEFAULT_BASE = '162'
CODE_EXEC, DATA_EXEC, DATA_RAM_END = 0x03050000, 0x03004000, 0x0304C000
SECTOR = 512
AUX_GAP = 0x400
ELF_PATH = REPO / "build" / "neo" / "platform" / "device" / "echo_device.elf"
OUT_IMG = REPO / "release" / "DP3_V138.IMG"

sys.path.insert(0, str(TOOLS))
from make_image import Firmware, firmware_from_elf, overlay_from_elf, crc32


def checked_image(path, name):
    im = Image(path.read_bytes())
    if not im.header_copy_ok() or im.crc_stored() != im.crc_calc():
        raise ValueError(f'{name} integrity check failed')
    return im


def load_stock(base):
    file, digest = STOCK_BASES[base]
    path = REPO / 'assets' / file
    print(f"Reading stock image {path}...")
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError('Unexpected stock template SHA-256')
    return checked_image(path, 'Stock template')


def firmware_from_image(im):
    """Recover the linked NeoPod program from Module 0 of a NeoPod image."""
    m = im.modules[0]
    code_at, data_at = im.l2f(m['code_load']), im.l2f(m['data_load'])
    code = bytes(im.d[code_at:code_at + m['code_len']])
    data = bytes(im.d[data_at:data_at + m['data_len']])
    if (m['code_exec'], m['data_exec']) != (CODE_EXEC, DATA_EXEC) or \
            m['bss_exec'] != DATA_EXEC + len(data) or b'NeoPod v' not in code:
        raise ValueError('The source image does not hold NeoPod')
    return Firmware(code=code, data=data, bss_size=m['bss_len'])


def relabel(code, label):
    """Set the version shown on the player. The length must match: code follows it."""
    found = list(re.finditer(rb'NeoPod v\d+\.\d+\.\d+(?=\0)', code))
    new = b'NeoPod v' + label.encode('ascii')
    if len(found) != 1 or len(found[0][0]) != len(new):
        raise ValueError(f'Cannot set version label {label}')
    return code[:found[0].start()] + new + code[found[0].end():]


def place_auxiliary(im, programs):
    """Copy the SD companions into the unused area after the header copy.

    NeoPod itself loads them from the card. These copies are only a record of the
    matching build, so they are packed by size and must never touch stock payload.
    """
    start = im.fw_len + AUX_GAP
    offset = start
    for name, packed in programs:
        if offset + len(packed) > len(im.d) - 4:
            raise ValueError(f'{name} does not fit after the stock payload')
        im.d[offset:offset + len(packed)] = packed
        print(f"  {name} copy at 0x{offset:x}")
        offset = (offset + len(packed) + SECTOR - 1) // SECTOR * SECTOR

def build():
    global ELF_PATH, OUT_IMG
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version', type=int, default=138)
    parser.add_argument('--sd-output', type=Path)
    parser.add_argument('--base', choices=sorted(STOCK_BASES), default=DEFAULT_BASE,
                        help='stock firmware used as template')
    parser.add_argument('--date', default=datetime.date.today().strftime('%Y%m%d'),
                        help='build date YYYYMMDD; must be newer than the stock base')
    source = parser.add_mutually_exclusive_group()
    source.add_argument('--elf', type=Path, default=ELF_PATH)
    source.add_argument('--from-image', type=Path,
                        help='reuse the compiled program of an existing NeoPod image')
    parser.add_argument('--companions', type=Path,
                        help='with --from-image: its packed sd-card/.echo directory')
    parser.add_argument('--label', help='with --from-image: version shown on the player, e.g. 1.8.4')
    parser.add_argument('--output', type=Path, default=OUT_IMG)
    parser.add_argument('--overlay', type=Path)
    parser.add_argument('--core1-mp3', type=Path)
    parser.add_argument('--core1-flac', type=Path)
    parser.add_argument('--core1-aac', type=Path)
    parser.add_argument('--core1-opus', type=Path)
    args = parser.parse_args()
    ELF_PATH, OUT_IMG = args.elf, args.output
    if not 138 <= args.version <= 599:
        raise ValueError('Neo update version must be 138..599')
    if args.sd_output:
        args.sd_output.mkdir(parents=True, exist_ok=True)
    if not re.fullmatch(r'\d{8}', args.date):
        raise ValueError('The build date must be YYYYMMDD')
    datetime.datetime.strptime(args.date, '%Y%m%d')
    im = load_stock(args.base)
    stock_size = len(im.d)
    # With two different slots, the stock loader keeps the one with the newer date.
    # An older NeoPod date would let stock firmware win after a one-slot install.
    if args.date <= im.date:
        raise ValueError(f'Build date {args.date} must be newer than stock {im.date}')

    if args.from_image:
        if not args.companions:
            raise ValueError('--from-image needs --companions')
        print(f"Reading NeoPod image {args.from_image}...")
        fw = firmware_from_image(checked_image(args.from_image, 'Source image'))
        if args.label:
            fw = Firmware(relabel(fw.code, args.label), fw.data, fw.bss_size)
    else:
        if args.label or args.companions:
            raise ValueError('--label and --companions need --from-image')
        print(f"Reading ELF {ELF_PATH}...")
        fw = firmware_from_elf(ELF_PATH.read_bytes())

    code = fw.code
    data = fw.data
    bss_size = fw.bss_size
    
    print(f"Firmware code size: {len(code)} bytes, data: {len(data)} bytes, bss: {bss_size} bytes")
    
    mod0 = im.modules[0]
    code_file_off = im.l2f(mod0["code_load"])
    data_file_off = im.l2f(mod0["data_load"])
    
    print(f"Module 0 code file offset: 0x{code_file_off:x}, max len: 0x{mod0['code_len']:x}")
    print(f"Module 0 data file offset: 0x{data_file_off:x}, max len: 0x{mod0['data_len']:x}")
    
    if len(code) > mod0["code_len"]:
        raise ValueError(f"Code size {len(code)} exceeds mod0 capacity {mod0['code_len']}")
    if len(data) > mod0["data_len"]:
        raise ValueError(f"Data size {len(data)} exceeds mod0 capacity {mod0['data_len']}")
        
    # Write code into Module 0 slot (zero out the rest of the old code)
    im.d[code_file_off:code_file_off + len(code)] = code
    im.d[code_file_off + len(code):code_file_off + mod0["code_len"]] = b"\x00" * (mod0["code_len"] - len(code))
    
    # Write data into Module 0 slot
    im.d[data_file_off:data_file_off + len(data)] = data
    im.d[data_file_off + len(data):data_file_off + mod0["data_len"]] = b"\x00" * (mod0["data_len"] - len(data))
    
    # Describe the replacement module, including its larger BSS.
    values = (mod0['code_load'], CODE_EXEC, len(code),
              mod0['data_load'], DATA_EXEC, len(data),
              DATA_EXEC + len(data), bss_size)
    if values[6] + bss_size > DATA_RAM_END:
        raise ValueError('Firmware BSS exceeds data RAM')
    struct.pack_into('<8I', im.d, TABLE_OFF + 8, *values)
    embedded = []
    if args.from_image:
        for name in ('neo_scan.bin', 'neo_mp3.bin', 'neo_flac.bin'):
            embedded.append((name, (args.companions / name).read_bytes()))
    if args.overlay:
        overlay = overlay_from_elf(args.overlay.read_bytes())
        if not 16 <= len(overlay) <= 0x25000:
            raise ValueError('Rescan overlay exceeds Neo allocation')
        packed = b'EOVL' + struct.pack('<III', len(overlay), crc32(overlay[16:]), 0) + overlay[16:]
        if args.sd_output:
            (args.sd_output / 'neo_scan.bin').write_bytes(packed)
        embedded.append(('neo_scan.bin', packed))
    programs = [
        (args.core1_mp3, True, 'neo_mp3.bin'),
        (args.core1_flac, True, 'neo_flac.bin'),
        (args.core1_aac, False, 'neo_aac.bin'),
        (args.core1_opus, False, 'neo_opus.bin')
    ]
    for source, embed, name in programs:
        if source:
            program = source.read_bytes()
            if not 0 < len(program) <= 0x20000:
                raise ValueError(f'Core 1 program {name} exceeds Neo allocation ({len(program)} bytes)')
            packed = b'EC1M' + struct.pack('<III', len(program), crc32(program), 0) + bytes(496) + program
            if args.sd_output:
                (args.sd_output / name).write_bytes(packed)
            if embed:
                embedded.append((name, packed))
    place_auxiliary(im, embedded)

    im.set_date(args.date)
    
    # Update version field in header at 0x4 (version 1.38 = 0x01, 0x26 = 38)
    struct.pack_into("<HH", im.d, 0x4, 0x0100, args.version - 100)
    
    # Finalize: copy header to the stock firmware length and calculate CRC
    im.finalize()
    
    if len(im.d) != stock_size or not im.header_copy_ok() or im.crc_stored() != im.crc_calc():
        raise ValueError('Generated image integrity check failed')
    OUT_IMG.parent.mkdir(parents=True, exist_ok=True)
    OUT_IMG.write_bytes(im.d)
    rknano_img = OUT_IMG.parent / "RKNANOFW.IMG"
    rknano_img.write_bytes(im.d)
    print(f"Successfully generated Neo firmware image: {OUT_IMG}")
    print(f"Also written: {rknano_img}")
    print(f"Size: {len(im.d)} bytes (0x{len(im.d):x})")
    print(f"CRC-32: 0x{im.crc_stored():08x} (calc: 0x{im.crc_calc():08x})")
    print(f"SHA-256: {hashlib.sha256(im.d).hexdigest()}")

if __name__ == "__main__":
    build()
