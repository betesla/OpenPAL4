// Minimal protobuf wire-format codec for Steam3 CM / UnifiedMessages / depot manifests.
// All 64-bit integers are represented as bigint to preserve full uint64/fixed64 precision.

export interface PbField {
  field: number;
  wire: number; // 0 varint, 1 fixed64, 2 length-delimited, 5 fixed32
  varint: bigint;
  bytes: Uint8Array;
}

export class PbWriter {
  private parts: Uint8Array[] = [];

  private rawVarint(value: bigint): void {
    let v = value;
    const out: number[] = [];
    while (v >= 0x80n || v < 0n) {
      out.push(Number(v & 0x7fn) | 0x80);
      v >>= 7n;
    }
    out.push(Number(v & 0x7fn));
    this.parts.push(new Uint8Array(out));
  }

  private tag(field: number, wire: number): void {
    this.rawVarint((BigInt(field) << 3n) | BigInt(wire));
  }

  varint(field: number, value: number | bigint | boolean | string): void {
    if (typeof value === 'string') {
      this.str(field, value);
      return;
    }
    if (typeof value === 'boolean') {
      if (!value) return;
      this.tag(field, 0);
      this.rawVarint(1n);
      return;
    }
    if (value === 0 || value === 0n) return;
    const v = typeof value === 'bigint'
      ? (value < 0n ? value & 0xffffffffffffffffn : value)
      : (value < 0 ? BigInt(value >>> 0) : BigInt(value));
    if (v === 0n) return;
    this.tag(field, 0);
    this.rawVarint(v);
  }

  fixed64(field: number, value: bigint): void {
    if (value === 0n) return;
    this.tag(field, 1);
    const out = new Uint8Array(8);
    let v = value;
    for (let i = 0; i < 8; i++) {
      out[i] = Number(v & 0xffn);
      v >>= 8n;
    }
    this.parts.push(out);
  }

  fixed32(field: number, value: number): void {
    if (value === 0) return;
    this.tag(field, 5);
    const out = new Uint8Array(4);
    let v = value >>> 0;
    for (let i = 0; i < 4; i++) {
      out[i] = v & 0xff;
      v >>>= 8;
    }
    this.parts.push(out);
  }

  float(field: number, value: number): void {
    if (value === 0) return;
    const buf = new ArrayBuffer(4);
    new DataView(buf).setFloat32(0, value, true);
    this.tag(field, 5);
    this.parts.push(new Uint8Array(buf));
  }

  bytes(field: number, value: Uint8Array): void {
    if (value.length === 0) return;
    this.tag(field, 2);
    this.rawVarint(BigInt(value.length));
    this.parts.push(value);
  }

  str(field: number, value: string): void {
    if (value.length === 0) return;
    this.bytes(field, utf8Encode(value));
  }

  sub(field: number, writer: PbWriter): void {
    this.bytes(field, writer.toBytes());
  }

  toBytes(): Uint8Array {
    let total = 0;
    for (const p of this.parts) total += p.length;
    const out = new Uint8Array(total);
    let pos = 0;
    for (const p of this.parts) {
      out.set(p, pos);
      pos += p.length;
    }
    return out;
  }
}

export class PbReader {
  private fields: Map<number, PbField[]> = new Map();

  constructor(data: Uint8Array) {
    let pos = 0;
    const readVarint = (): bigint => {
      let val = 0n;
      let shift = 0n;
      while (pos < data.length) {
        const b = data[pos++];
        val |= BigInt(b & 0x7f) << shift;
        if ((b & 0x80) === 0) return val;
        shift += 7n;
        if (shift > 70n) throw new Error('protobuf varint overflow');
      }
      throw new Error('protobuf truncated varint');
    };
    while (pos < data.length) {
      const key = readVarint();
      const field = Number(key >> 3n);
      const wire = Number(key & 7n);
      if (field <= 0) throw new Error('protobuf invalid field number');
      let v: bigint = 0n;
      let b: Uint8Array = new Uint8Array(0);
      if (wire === 0) {
        v = readVarint();
      } else if (wire === 1) {
        if (pos + 8 > data.length) throw new Error('protobuf truncated fixed64');
        b = data.slice(pos, pos + 8);
        pos += 8;
      } else if (wire === 2) {
        const len = Number(readVarint());
        if (len < 0 || pos + len > data.length) throw new Error('protobuf truncated bytes');
        b = data.slice(pos, pos + len);
        pos += len;
      } else if (wire === 5) {
        if (pos + 4 > data.length) throw new Error('protobuf truncated fixed32');
        b = data.slice(pos, pos + 4);
        pos += 4;
      } else {
        throw new Error('protobuf unsupported wire type ' + wire);
      }
      const item: PbField = { field: field, wire: wire, varint: v, bytes: b };
      const list = this.fields.get(field);
      if (list) list.push(item);
      else this.fields.set(field, [item]);
    }
  }

  has(field: number): boolean {
    return this.fields.has(field);
  }

  all(field: number): PbField[] {
    return this.fields.get(field) ?? [];
  }

  uint(field: number): number {
    const list = this.fields.get(field);
    return list && list.length > 0 ? Number(list[list.length - 1].varint) : 0;
  }

  big(field: number): bigint {
    const list = this.fields.get(field);
    return list && list.length > 0 ? list[list.length - 1].varint : 0n;
  }

  bytes(field: number): Uint8Array {
    const list = this.fields.get(field);
    return list && list.length > 0 ? list[list.length - 1].bytes : new Uint8Array(0);
  }

  int32(field: number): number {
    const v = this.big(field);
    return Number(v > 0x7fffffffn ? v - 0x100000000n : v);
  }

  str(field: number): string {
    return utf8Decode(this.bytes(field));
  }

  fixed64(field: number): bigint {
    const b = this.bytes(field);
    if (b.length !== 8) return 0n;
    const view = new DataView(b.buffer, b.byteOffset, 8);
    return view.getBigUint64(0, true);
  }

  fixed32(field: number): number {
    const b = this.bytes(field);
    if (b.length !== 4) return 0;
    const view = new DataView(b.buffer, b.byteOffset, 4);
    return view.getUint32(0, true);
  }

  float(field: number): number {
    const b = this.bytes(field);
    if (b.length !== 4) return 0;
    const view = new DataView(b.buffer, b.byteOffset, 4);
    return view.getFloat32(0, true);
  }
}

export function leUint32(value: number): Uint8Array {
  const out = new Uint8Array(4);
  new DataView(out.buffer).setUint32(0, value >>> 0, true);
  return out;
}

export function leUint64(value: bigint): Uint8Array {
  const out = new Uint8Array(8);
  new DataView(out.buffer).setBigUint64(0, value, true);
  return out;
}

export function readLeUint32(data: Uint8Array, offset: number): number {
  return new DataView(data.buffer, data.byteOffset + offset, 4).getUint32(0, true);
}

export function concatBytes(parts: Uint8Array[]): Uint8Array {
  let total = 0;
  for (const p of parts) total += p.length;
  const out = new Uint8Array(total);
  let pos = 0;
  for (const p of parts) {
    out.set(p, pos);
    pos += p.length;
  }
  return out;
}

// ArkTS does not expose TextEncoder/TextDecoder; implement strict UTF-8 codecs.
export function utf8Encode(value: string): Uint8Array {
  const out: number[] = [];
  for (let i = 0; i < value.length; i++) {
    const cp = value.charCodeAt(i);
    if (cp < 0x80) {
      out.push(cp);
    } else if (cp < 0x800) {
      out.push(0xc0 | (cp >> 6), 0x80 | (cp & 0x3f));
    } else if (cp >= 0xd800 && cp <= 0xdbff && i + 1 < value.length) {
      const low = value.charCodeAt(i + 1);
      if (low >= 0xdc00 && low <= 0xdfff) {
        i++;
        const point = 0x10000 + (((cp & 0x3ff) << 10) | (low & 0x3ff));
        out.push(0xf0 | (point >> 18), 0x80 | ((point >> 12) & 0x3f),
          0x80 | ((point >> 6) & 0x3f), 0x80 | (point & 0x3f));
      } else {
        out.push(0xef, 0xbf, 0xbd);
      }
    } else if (cp >= 0xd800 && cp <= 0xdfff) {
      out.push(0xef, 0xbf, 0xbd);
    } else {
      out.push(0xe0 | (cp >> 12), 0x80 | ((cp >> 6) & 0x3f), 0x80 | (cp & 0x3f));
    }
  }
  return new Uint8Array(out);
}

export function utf8Decode(data: Uint8Array): string {
  let out = '';
  let i = 0;
  while (i < data.length) {
    const first = data[i++];
    if (first < 0x80) {
      out += String.fromCharCode(first);
      continue;
    }
    let more = 0;
    let point = 0;
    if (first >= 0xc2 && first <= 0xdf) { more = 1; point = first & 0x1f; }
    else if (first >= 0xe0 && first <= 0xef) { more = 2; point = first & 0x0f; }
    else if (first >= 0xf0 && first <= 0xf4) { more = 3; point = first & 0x07; }
    else { out += '\uFFFD'; continue; }
    if (i + more > data.length) { out += '\uFFFD'; break; }
    let valid = true;
    for (let k = 0; k < more; k++) {
      const b = data[i++];
      if ((b & 0xc0) !== 0x80) { valid = false; break; }
      point = (point << 6) | (b & 0x3f);
    }
    if (!valid || point > 0x10ffff || (point >= 0xd800 && point <= 0xdfff)) {
      out += '\uFFFD';
      continue;
    }
    if (point < 0x10000) {
      out += String.fromCharCode(point);
    } else {
      const v = point - 0x10000;
      out += String.fromCharCode(0xd800 + (v >> 10), 0xdc00 + (v & 0x3ff));
    }
  }
  return out;
}

export function hexOf(data: Uint8Array): string {
  let out = '';
  for (let i = 0; i < data.length; i++) out += (data[i] & 0xff).toString(16).padStart(2, '0');
  return out;
}
