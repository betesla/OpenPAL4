"""Shared NACP recording policy for PAL4 NROs and installed HOME applications."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

NACP_SIZE = 0x4000
SCREENSHOT_OFFSET = 0x3034
VIDEO_CAPTURE_OFFSET = 0x3035


def capture_flags(data):
    if len(data) != NACP_SIZE:
        raise ValueError('Expected a complete 0x4000-byte control.nacp')
    return dict(screenshot=data[SCREENSHOT_OFFSET], video_capture=data[VIDEO_CAPTURE_OFFSET])


def enable_capture(path):
    path = Path(path)
    data = bytearray(path.read_bytes())
    capture_flags(data)
    data[SCREENSHOT_OFFSET] = 0  # Allowed
    data[VIDEO_CAPTURE_OFFSET] = 2  # Automatic; hbloader reserves recording memory.
    path.write_bytes(data)
    return capture_flags(data)


def require_capture(data):
    flags = capture_flags(data)
    if flags != dict(screenshot=0, video_capture=2):
        raise ValueError('NACP must allow screenshots and Automatic video capture')
    return flags


def nro_metadata(data):
    if len(data) < 0x80 or data[0x10:0x14] != b'NRO0':
        raise ValueError('Expected an NRO0 executable')
    executable_size = struct.unpack_from('<I', data, 0x18)[0]
    if executable_size < 0x80 or executable_size + 0x38 > len(data) or data[executable_size:executable_size+4] != b'ASET':
        raise ValueError('Missing or truncated NRO asset header')
    offset, size = struct.unpack_from('<QQ', data, executable_size + 0x18)
    if size != NACP_SIZE or offset < 0x38 or executable_size + offset + size > len(data):
        raise ValueError('Invalid embedded NACP bounds')
    return executable_size, executable_size + offset


def enable_nro(source, output):
    source, output = Path(source), Path(output)
    if source.resolve() == output.resolve():
        raise ValueError('Use a separate output NRO; preserve the source build')
    data = bytearray(source.read_bytes())
    executable_size, offset = nro_metadata(data)
    executable_sha256 = hashlib.sha256(data[:executable_size]).hexdigest()
    data[offset + SCREENSHOT_OFFSET] = 0
    data[offset + VIDEO_CAPTURE_OFFSET] = 2
    flags = require_capture(data[offset:offset+NACP_SIZE])
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(data)
    return dict(path=str(output), source=str(source), **flags,
                executable_sha256=executable_sha256, executable_unchanged=True,
                sha256=hashlib.sha256(data).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('enable', 'check', 'enable-nro'))
    parser.add_argument('path', type=Path)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.action == 'enable-nro':
        if not args.output:
            parser.error('enable-nro requires --output')
        print(json.dumps(enable_nro(args.path, args.output)))
        return
    if args.action == 'enable':
        enable_capture(args.path)
    data = args.path.read_bytes()
    print(json.dumps(dict(path=str(args.path), **require_capture(data),
                         sha256=hashlib.sha256(data).hexdigest())))


if __name__ == '__main__':
    main()
