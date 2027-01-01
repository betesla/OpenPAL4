"""Decode a publisher-signed DanceBank into sparse, ordinary RW ANM clips."""
import ctypes as c
import math
import struct

import numpy as np


def expand(data, length):
    dll = c.WinDLL("cabinet.dll", use_last_error=True)
    handle, size = c.c_void_p(), c.c_size_t()
    if not dll.CreateDecompressor(2, None, c.byref(handle)):
        raise c.WinError()
    try:
        buf = c.create_string_buffer(length)
        if not dll.Decompress(handle, data, c.c_size_t(len(data)), buf, c.c_size_t(length), c.byref(size)):
            raise c.WinError()
        if size.value != length:
            raise ValueError("MSZIP length")
        return buf.raw
    finally:
        dll.CloseDecompressor(handle)


def animation(raw, *, expected_bones=172):
    magic, bones, count, active, root, groups = struct.unpack_from("<4s5I", raw)
    if (magic != b"DNC4" or not 1 <= bones <= 256 or bones != expected_bones or not 3 <= count <= 7000 or
            not 1 <= active <= 64 or root >= bones or groups > bones or
            struct.unpack_from("<I", raw, 56)[0] != len(raw)-60):
        raise ValueError("Unexpected dance recording")
    length = bones*36 + groups*12 + active*4 + count*(12+8*active)
    body = expand(raw[60:], length)
    offset = bones*8 + groups*12
    ids = np.frombuffer(body, "<i4", active, offset)
    if len(set(ids)) != active or ids.min() < 0 or ids.max() >= bones:
        raise ValueError("Invalid channels")
    offset += active*4
    bind = np.frombuffer(body, "<f4", bones*7, offset).reshape(bones, 7)
    offset += bones*28
    translation = np.frombuffer(body, "<f4", count*3, offset).reshape(count, 3)
    planes = np.frombuffer(body, "u1", offset=offset+count*12).reshape(active*8, count)
    deltas = planes.T.copy().view("<u2").reshape(count, active, 4)
    quat = deltas.cumsum(axis=0, dtype="<u2").view("<i2").astype("<f4")/32767.
    norm = np.linalg.norm(quat, axis=2)
    if not np.allclose(norm, 1, atol=.0001) or not np.isfinite(translation).all() or not np.isfinite(bind).all():
        raise ValueError("Invalid motion sample")
    quat /= norm[:, :, None]
    # RW consumes two initialization keys per bone, even for constant tracks.
    live = np.union1d(ids, [root])
    k = len(live)
    keys = np.zeros(bones*2 + (count-2)*k,
                    dtype=[("t","<f4"),("q","<f4",4),("p","<f4",3),("prev","<i4")])
    start, tail = keys[:2*bones].reshape(2,bones), keys[2*bones:].reshape(count-2,k)
    start["q"] = bind[:, :4]
    start["p"] = bind[:, 4:]
    start["q"][:, ids] = quat[:2]
    start["p"][:, root] = translation[:2]
    duration = (count-1)/30
    start["t"][1] = duration
    start["t"][1,live] = 1/30
    # HAnim reads signed byte offsets, not indices: C++ -1/36 is zero,
    # which would make frame 0 its own predecessor and report zero nodes.
    start["prev"][0] = -36
    start["prev"][1] = np.arange(bones)*36
    tail["t"] = np.arange(2,count)[:,None]/30
    tail["q"] = bind[live,:4]
    tail["q"][:,np.searchsorted(live,ids)] = quat[2:]
    tail["p"] = bind[live,4:]
    tail["p"][:,np.searchsorted(live,root)] = translation[2:]
    tail["prev"][0] = (bones+live)*36
    tail["prev"][1:] = 36*(2*bones+np.arange((count-3)*k).reshape(-1,k))
    header = struct.pack("<7If",27,20+keys.nbytes,469893221,256,1,keys.size,0,duration)
    return header+keys.tobytes(), duration


def camera(raw, duration):
    # The source .cam stores travelling durations but not cut wait commands.
    # Fit unrecorded waits to the remaining duration; preserve authored poses.
    n, = struct.unpack_from("<I",raw)
    if len(raw) != 4+312*n or not 1 <= n <= 512:
        raise ValueError("Camera records")
    shots = []
    for i in range(n):
        x,y,z,pitch,yaw,_,_,_,r,_,dt,cut,_ = struct.unpack_from("<6fIIfIfII",raw,12+i*312)
        p,h = math.radians(pitch),math.radians(yaw)
        eye = [x-r*math.sin(h)*math.cos(p), y+r*math.sin(p), z-r*math.cos(h)*math.cos(p)]
        shots.append((dt,cut,[*eye,x,y,z]))
    times = [dt if not cut else 0 for dt,cut,_ in shots[1:]]
    wait = max(.06,(duration-sum(times))/(1+times.count(0)))
    times = [dt or wait for dt in times]
    scale = min(1,(duration-.01)/max(.01,sum(times)))
    keys = [[0,*shots[0][2]]]
    at = 0.
    for gap,(_,cut,pose) in zip(times,shots[1:],strict=True):
        at += gap*scale
        if cut:
            keys.append([at-.001,*keys[-1][1:]])
        keys.append([at,*pose])
    return keys
