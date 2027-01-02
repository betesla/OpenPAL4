// Sandbox file I/O, Steam VZip/PKzip decompression and verified resume cache.
import { fileIo as fs } from '@kit.CoreFileKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import steamCodec from 'libsteam_codec.so';
import { concatBytes, hexOf, leUint32, readLeUint32 } from './SteamProto';
import { sha1, sha256, crc32, adler32, aesCbcDecryptPkcs7, aesEcbDecryptNoPad, HashStream } from './SteamCrypto';

const BLOCK: number = 256 * 1024;
// [PAL4_OHOS 修复] 与其他 Steam 模块统一使用 domain 0，避免非零 domain 的日志被系统过滤。
const DOMAIN: number = 0x0000;
const TAG: string = 'PAL4/SteamFiles';

export function ensureDir(path: string): void {
  // [PAL4_OHOS 修复] fs.accessSync 返回 boolean（false 表示路径不存在），
  // 不会因不存在而抛异常；必须检查返回值，否则目录从未被创建而后续判断误以为存在。
  try {
    if (fs.accessSync(path)) return;
  } catch (_) {}
  try {
    fs.mkdirSync(path, true);
  } catch (e) {
    // 并发 worker 可能同时创建同一目录，忽略 EEXIST。
    if (!String(e).includes('EEXIST') && !String(e).includes('exist')) {
      const err: Error = e instanceof Error ? e : new Error(String(e));
      throw err;
    }
  }
  if (!fs.accessSync(path)) throw new Error('创建 Steam 目录失败: ' + path);
}

export function exists(path: string): boolean {
  try {
    return fs.accessSync(path);
  } catch (_) {
    return false;
  }
}

export function fileSize(path: string): number {
  try {
    return fs.statSync(path).size;
  } catch (_) {
    return -1;
  }
}

export function removePath(path: string): void {
  try {
    fs.unlinkSync(path);
  } catch (_) {}
}

export function removeTree(path: string): void {
  if (!exists(path)) return;
  let items: string[];
  try {
    items = fs.listFileSync(path);
  } catch (_) {
    return;
  }
  for (const name of items) {
    const child = path + '/' + name;
    try {
      if (fs.statSync(child).isDirectory()) removeTree(child);
      else fs.unlinkSync(child);
    } catch (_) {}
  }
  try { fs.rmdirSync(path); } catch (_) {}
}

export function renamePath(from: string, to: string): void {
  if (exists(to)) removePath(to);
  fs.renameSync(from, to);
}

export function readFileBytes(path: string): Uint8Array {
  const fd = fs.openSync(path, fs.OpenMode.READ_ONLY);
  try {
    const size = fs.statSync(path).size;
    if (size <= 0) return new Uint8Array(0);
    const out = new Uint8Array(size);
    let pos = 0;
    while (pos < size) {
      const buf = new ArrayBuffer(Math.min(BLOCK, size - pos));
      const n = fs.readSync(fd.fd, buf, { offset: pos, length: buf.byteLength });
      if (n <= 0) break;
      out.set(new Uint8Array(buf, 0, n), pos);
      pos += n;
    }
    return out;
  } finally {
    fs.closeSync(fd.fd);
  }
}

export function writeFileBytes(path: string, data: Uint8Array): void {
  const fd = fs.openSync(path, fs.OpenMode.WRITE_ONLY | fs.OpenMode.CREATE | fs.OpenMode.TRUNC);
  try {
    let pos = 0;
    while (pos < data.length) {
      const len = Math.min(BLOCK, data.length - pos);
      const n = fs.writeSync(fd.fd, data.slice(pos, pos + len).buffer, { offset: pos, length: len });
      if (n <= 0) throw new Error('写入 Steam 文件失败');
      pos += n;
    }
  } finally {
    fs.closeSync(fd.fd);
  }
}

export function readAt(path: string, offset: number, length: number): Uint8Array {
  const fd = fs.openSync(path, fs.OpenMode.READ_ONLY);
  try {
    const out = new Uint8Array(length);
    let pos = 0;
    while (pos < length) {
      const buf = new ArrayBuffer(Math.min(BLOCK, length - pos));
      const n = fs.readSync(fd.fd, buf, { offset: offset + pos, length: buf.byteLength });
      if (n <= 0) break;
      out.set(new Uint8Array(buf, 0, n), pos);
      pos += n;
    }
    return pos === length ? out : out.slice(0, pos);
  } finally {
    fs.closeSync(fd.fd);
  }
}

export function writeAt(path: string, offset: number, data: Uint8Array): void {
  const idx = path.lastIndexOf('/');
  // [PAL4_OHOS 修复] 并发下载时父目录可能尚未就绪，创建前先确保目录存在，
  // 避免 openSync(CREATE) 直接抛 ENOENT 中断整个下载。
  if (idx > 0) ensureDir(path.slice(0, idx));
  // [PAL4_OHOS 修复] 新建文件使用 WRITE_ONLY|CREATE|TRUNC（与 writeNewFile 一致），
  // 已存在文件用 WRITE_ONLY|CREATE 保留断点内容；带 offset 的 writeSync 无需读权限。
  const createMode: number = exists(path)
    ? (fs.OpenMode.WRITE_ONLY | fs.OpenMode.CREATE)
    : (fs.OpenMode.WRITE_ONLY | fs.OpenMode.CREATE | fs.OpenMode.TRUNC);
  let fd: fs.File;
  try {
    fd = fs.openSync(path, createMode);
  } catch (e) {
    // [PAL4_OHOS 诊断] 探测父目录是否可写，区分目录权限与文件名/路径限制。
    const parent = idx > 0 ? path.slice(0, idx) : '';
    let parentWritable = 0;
    if (parent.length > 0) {
      const probe = parent + '/probe.tmp';
      try {
        const pfd = fs.openSync(probe, fs.OpenMode.WRITE_ONLY | fs.OpenMode.CREATE | fs.OpenMode.TRUNC);
        fs.closeSync(pfd.fd);
        fs.unlinkSync(probe);
        parentWritable = 1;
      } catch (_) {
        parentWritable = 0;
      }
    }
    hilog.error(DOMAIN, TAG,
      'writeAt open failed path=%{public}s len=%{public}d parentExists=%{public}d parentWritable=%{public}d err=%{public}s',
      path, path.length, parent.length > 0 && exists(parent) ? 1 : 0,
      parentWritable, String(e).slice(0, 160));
    if (parent.length > 0) ensureDir(parent);
    try {
      fd = fs.openSync(path, createMode);
    } catch (e2) {
      hilog.error(DOMAIN, TAG, 'writeAt retry failed path=%{public}s err=%{public}s',
        path, String(e2).slice(0, 160));
      const err: Error = e2 instanceof Error ? e2 : new Error(String(e2));
      throw err;
    }
  }
  try {
    let pos = 0;
    while (pos < data.length) {
      const len = Math.min(BLOCK, data.length - pos);
      const n = fs.writeSync(fd.fd, data.slice(pos, pos + len).buffer,
        { offset: offset + pos, length: len });
      if (n <= 0) throw new Error('写入 Steam 缓存失败');
      pos += n;
    }
  } finally {
    fs.closeSync(fd.fd);
  }
}

export function truncateFile(path: string, length: number): void {
  fs.truncateSync(path, length);
}

/** 让出 ArkTS 主线程，避免批量文件校验/写入触发 THREAD_BLOCK_6S appfreeze。 */
export function yieldToEventLoop(): Promise<void> {
  return new Promise<void>((resolve: () => void) => {
    setTimeout(resolve, 0);
  });
}

export async function hashFile(path: string, algorithm: 'SHA1' | 'SHA256', expectedSize: number,
  onProgress?: (done: number) => void): Promise<Uint8Array> {
  const fd = fs.openSync(path, fs.OpenMode.READ_ONLY);
  try {
    const md = algorithm === 'SHA1' ? 'SHA1' : 'SHA256';
    const hasher = new HashStream(md);
    const buffer = new ArrayBuffer(BLOCK);
    let done = 0;
    let ticks = 0;
    while (done < expectedSize) {
      const len = Math.min(BLOCK, expectedSize - done);
      const n = await fs.read(fd.fd, buffer, { offset: done, length: len });
      if (n <= 0) throw new Error('读取 Steam 文件时长度不足');
      hasher.update(new Uint8Array(buffer, 0, n));
      done += n;
      if (onProgress) onProgress(done);
      if (++ticks % 32 === 0) await yieldToEventLoop();
    }
    if (fs.statSync(path).size !== expectedSize) throw new Error('读取时 Steam 文件大小发生变化');
    return hasher.finish();
  } finally {
    fs.closeSync(fd.fd);
  }
}

// Single-entry ZIP reader for Steam's CDN manifest archive.
export function unzipSingleEntry(zip: Uint8Array, maxSize: number): Uint8Array {
  if (zip.length < 30 || readLeUint32(zip, 0) !== 0x04034b50) throw new Error('Steam 清单压缩包无效');
  const method = new DataView(zip.buffer, zip.byteOffset + 8, 2).getUint16(0, true);
  const compressedSize = readLeUint32(zip, 18);
  const uncompressedSize = readLeUint32(zip, 22);
  const nameLen = new DataView(zip.buffer, zip.byteOffset + 26, 2).getUint16(0, true);
  const extraLen = new DataView(zip.buffer, zip.byteOffset + 28, 2).getUint16(0, true);
  const start = 30 + nameLen + extraLen;
  if (uncompressedSize <= 0 || uncompressedSize > maxSize || start + compressedSize > zip.length) {
    throw new Error('Steam 清单压缩条目无效');
  }
  const data = zip.slice(start, start + compressedSize);
  if (method === 0) return data;
  if (method !== 8) throw new Error('不支持的 Steam 清单压缩方式');
  return new Uint8Array(steamCodec.rawInflate(uncompressedSize, data));
}

// Steam VZip (LZMA1) or PKzip (raw deflate) chunk decompression + depot key decrypt.
export function processDepotChunk(encrypted: Uint8Array, expectedSize: number,
  depotKey: Uint8Array, expectedCrc: number): Uint8Array {
  if (encrypted.length < 32 || depotKey.length !== 32) throw new Error('Steam 分块数据无效');
  const iv = aesEcbDecryptNoPad(depotKey, encrypted.slice(0, 16));
  const plain = aesCbcDecryptPkcs7(depotKey, iv, encrypted.slice(16));
  if (plain.length < 16) throw new Error('Steam 分块解密结果过短');
  let out: Uint8Array;
  if (plain[0] === 0x56 && plain[1] === 0x5a && plain[2] === 0x61) {
    // "VZa": 7-byte VZip header + 5-byte LZMA properties + stream + 10-byte footer.
    if (plain.length < 22) throw new Error('Steam VZip 分块过短');
    const props = plain.slice(7, 12);
    const footer = plain.length - 10;
    const size = readLeUint32(plain, footer + 4);
    if (size !== expectedSize) throw new Error('Steam VZip 解压尺寸不符');
    out = new Uint8Array(steamCodec.lzmaDecompress(props, expectedSize, plain.slice(12, footer)));
  } else if (plain[0] === 0x50 && plain[1] === 0x4b && plain[2] === 0x03 && plain[3] === 0x04) {
    if (plain.length < 30) throw new Error('Steam PKzip 分块过短');
    const compressedSize = readLeUint32(plain, 18);
    const nameLen = new DataView(plain.buffer, plain.byteOffset + 26, 2).getUint16(0, true);
    const extraLen = new DataView(plain.buffer, plain.byteOffset + 28, 2).getUint16(0, true);
    const start = 30 + nameLen + extraLen;
    if (start + compressedSize > plain.length) throw new Error('Steam PKzip 分块数据截断');
    out = new Uint8Array(steamCodec.rawInflate(expectedSize, plain.slice(start, start + compressedSize)));
  } else {
    throw new Error('不支持的 Steam 分块压缩格式: ' + hexOf(plain.slice(0, 4)));
  }
  if (out.length !== expectedSize) throw new Error('Steam 分块解压长度不符');
  if (expectedCrc !== 0 && adler32(out) !== (expectedCrc >>> 0)) {
    throw new Error('Steam 分块 Adler32 校验失败');
  }
  return out;
}

export function crc32Of(data: Uint8Array): number {
  return crc32(data);
}

export function sha1Of(data: Uint8Array): Uint8Array {
  return sha1(data);
}

export function sha256Of(data: Uint8Array): Uint8Array {
  return sha256(data);
}

export function concat(...parts: Uint8Array[]): Uint8Array {
  return concatBytes(parts);
}

export function u32Le(value: number): Uint8Array {
  return leUint32(value);
}
