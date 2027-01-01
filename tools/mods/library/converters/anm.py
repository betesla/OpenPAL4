"""Losslessly canonicalize the predecessor links of dense RW HAnim exports."""
import math
from struct import Struct, pack_into, unpack_from

KEY = Struct("<8fi")
HEADER = Struct("<8I")


def dense_cycles(data: bytes) -> bytes:
    """Close round-robin HAnim cycles without guessing names, joints or poses.

    A zero predecessor on every first sample is ambiguous with index zero.
    Only accept this export convention when the *entire* interleaved layout
    proves the skeleton cardinality and predecessor of every later sample.
    """
    if len(data) < HEADER.size:
        raise ValueError("short ANM header")
    chunk, size, _, version, kind, count, flags, _ = HEADER.unpack_from(data)
    end = unpack_from("<f", data, 28)[0]
    if (chunk != 0x1B or size != len(data) - 12 or version != 256 or kind != 1 or flags
            or not 2 <= count <= 2_000_000 or len(data) != HEADER.size + count * KEY.size
            or not math.isfinite(end) or end <= 0):
        raise ValueError("unsupported dense animation header")
    width = 0
    for i in range(min(count, 1025)):
        if unpack_from("<f", data, HEADER.size + KEY.size * i)[0] != 0:
            break
        width += 1
    if not 1 <= width <= 1024 or count % width or count < width * 2:
        raise ValueError("incomplete first or final pose")
    step = -1.0
    zero = cyclic = True
    for i, sample in enumerate(KEY.iter_unpack(memoryview(data)[HEADER.size:])):
        time = sample[0]
        if not all(map(math.isfinite, sample[:8])) or abs(sum(q*q for q in sample[1:5]) - 1) >= .01:
            raise ValueError("nonfinite pose or invalid rotation")
        if i % width == 0:
            if not step < time <= end + .001:
                raise ValueError("invalid ANM sample sequence")
            step = time
        elif time != step:
            raise ValueError("not a dense pose")
        if i < width:
            zero &= sample[8] == 0
            cyclic &= sample[8] == (count - width + i) * KEY.size
        elif sample[8] != (i - width) * KEY.size:
            raise ValueError("unexpected predecessor")
    if abs(step - end) > .001 or not (zero or cyclic):
        raise ValueError("incomplete cycle or inconsistent initial links")
    if cyclic:
        return data
    output = bytearray(data)
    for i in range(width):
        pack_into("<i", output, HEADER.size + i * KEY.size + 32, (count - width + i) * KEY.size)
    return bytes(output)
