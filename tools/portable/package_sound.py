"""Build and audit a flat, raw PALSound CPK using the existing PAL4 toolkit.

The portable reader hashes ASCII-folded leaf names and limits the index to
32768 records. We intentionally reject subdirectories, unknown files and hash
collisions instead of producing an archive with unreachable members.
"""
from pathlib import Path
import struct
import subprocess

MASK = 0xffffffff
KEY = struct.unpack('<4I', b'Vampire.C.J at S')
BLOCK = 4096
TABLE_SIZE = 0x100000
LIMIT = 32768
BUFFER_SIZE = 1024 * 1024
MAX_SOUND_BYTES = 64 * BUFFER_SIZE


def _crc_table():
    table = []
    for i in range(256):
        value = i << 24
        for _ in range(8):
            value = ((value << 1) ^ (0x04c11db7 if value & 0x80000000 else 0)) & MASK
        table.append(value)
    return table


CRC_TABLE = _crc_table()


def portable_hash(name):
    # Existing PALSound names are ASCII; C++ reader applies bytewise tolower.
    raw = name.encode('ascii').lower()
    if not raw or len(raw) >= 324 or b'\0' in raw:
        raise ValueError(f'Invalid CPK sound member: {name!r}')
    value = (~int.from_bytes(raw[:4].ljust(4, b'\0'), 'big')) & MASK
    for byte in raw[4:]:
        value = CRC_TABLE[value >> 24] ^ (((value << 8) | byte) & MASK)
    return (~value) & MASK


def source_files(root):
    if not root.is_dir() or root.is_symlink():
        raise ValueError(f'Invalid sound directory: {root}')
    names, hashes = {}, {}
    for file in root.iterdir():
        if file.is_symlink() or not file.is_file() or file.suffix.lower() not in ('.wav', '.mp3'):
            raise ValueError(f'Unexpected sound entry: {file}')
        try:
            file.name.encode('ascii')
        except UnicodeEncodeError as error:
            raise ValueError(f'Non-ASCII sound filename cannot be safely matched: {file.name}') from error
        folded = file.name.lower()
        if folded in names:
            raise ValueError(f'Case-colliding sound names: {names[folded].name}, {file.name}')
        code = portable_hash(file.name)
        if code in hashes:
            raise ValueError(f'CPK hash collision: {hashes[code]}, {file.name}')
        if '..' in file.name or not 0 < file.stat().st_size <= MAX_SOUND_BYTES:
            raise ValueError(f'Sound name or size is unsupported by the game: {file}')
        names[folded], hashes[code] = file, file.name
    if not names or len(names) > LIMIT:
        raise ValueError(f'Invalid sound file count: {len(names)}')
    return names


def _decrypt_block(block):
    words = list(struct.unpack('<1024I', block))
    count = len(words)
    rounds = 6 + 52 // count
    total = (rounds * 0x9e3779b9) & MASK
    following = words[0]
    def mix(previous, following, index, selector):
        return (((((previous >> 5) ^ (following << 2)) + ((following >> 3) ^ (previous << 4))) & MASK) ^
                (((total ^ following) + (KEY[(index & 3) ^ selector] ^ previous)) & MASK)) & MASK
    for _ in range(rounds):
        selector = (total >> 2) & 3
        for i in range(count - 1, 0, -1):
            following = words[i] = (words[i] - mix(words[i-1], following, i, selector)) & MASK
        following = words[0] = (words[0] - mix(words[-1], following, 0, selector)) & MASK
        total = (total - 0x9e3779b9) & MASK
    return struct.pack('<1024I', *words)


def verify_archive(archive, names):
    size = archive.stat().st_size
    with archive.open('rb') as stream:
        header = stream.read(128)
        if len(header) != 128:
            raise ValueError('Truncated CPK header')
        words = struct.unpack_from('<12I', header)
        magic, version, offset, data, capacity, count, _, offset2, count2, capacity2, _, total = words
        if (magic != 0x1a545352 or version != 1 or offset != 128 or offset2 != 128 or
                capacity != LIMIT or capacity2 != capacity or count != count2 or count != len(names) or
                data != 128 + TABLE_SIZE or total != size or size > MASK):
            raise ValueError('Invalid sound CPK header or incomplete count')
        table = bytearray(stream.read(TABLE_SIZE))
        if len(table) != TABLE_SIZE:
            raise ValueError('Truncated sound CPK index')
        table[:BLOCK] = _decrypt_block(table[:BLOCK])
        end = TABLE_SIZE - BLOCK - 1
        table[end:end+BLOCK] = _decrypt_block(table[end:end+BLOCK])
        found, prior = set(), -1
        for i in range(count):
            code, flags, parent, start, packed, decoded, name_size, encryption = struct.unpack_from('<8I', table, i*32)
            if (code <= prior or flags != 0x10005 or parent != 0 or encryption != 0 or
                    start < data or packed != decoded or start + packed + name_size > size or
                    not 0 < name_size < 324):
                raise ValueError(f'Invalid sound CPK record {i}')
            prior = code
            stream.seek(start + packed)
            blob = stream.read(name_size)
            if b'\0' not in blob:
                raise ValueError(f'Unterminated sound CPK member name {i}')
            name = blob.split(b'\0', 1)[0].decode('ascii')
            folded = name.lower()
            if folded not in names or folded in found or portable_hash(name) != code:
                raise ValueError(f'Unexpected or duplicate sound CPK member: {name}')
            file = names[folded]
            if file.name != name or file.stat().st_size != decoded:
                raise ValueError(f'Sound filename or size changed: {file}')
            stream.seek(start)
            with file.open('rb') as source:
                remaining = decoded
                while remaining:
                    count_bytes = min(BUFFER_SIZE, remaining)
                    if stream.read(count_bytes) != source.read(count_bytes):
                        raise ValueError(f'Sound bytes differ: {file}')
                    remaining -= count_bytes
                if source.read(1):
                    raise ValueError(f'Sound source grew while packaging: {file}')
            found.add(folded)
        if found != names.keys():
            raise ValueError('Sound CPK is missing source members')
    return len(found)


def build_archive(source, output, tool):
    names = source_files(source)
    if not tool.is_file() or output.exists():
        raise ValueError('CPK writer missing or output already exists')
    subprocess.run([str(tool), 'pack', '--source-dir', str(source), '--output-cpk', str(output),
                    '--storage', 'store'], check=True, stdout=subprocess.DEVNULL)
    return verify_archive(output, names)


def main():
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cpk-tool', type=Path, required=True, help='existing PAL4 CPK writer')
    parser.add_argument('--source-dir', type=Path, required=True, help='flat PALSound source directory')
    parser.add_argument('--output-cpk', type=Path, required=True, help='new archive path; must not already exist')
    args = parser.parse_args()
    count = build_archive(args.source_dir, args.output_cpk, args.cpk_tool)
    print(f'{args.output_cpk}: verified {count} raw sound members')


if __name__ == '__main__':
    main()
