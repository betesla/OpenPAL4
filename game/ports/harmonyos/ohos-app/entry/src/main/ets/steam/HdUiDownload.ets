// Pinned HD UI archive downloader: Gitee first, GitHub Releases fallback.
// Mirrors game/ports/android/.../HdUiDownload.kt: the release identity is pinned
// by the bundled hd-ui.json, never by a remote release API response.
import { http } from '@kit.NetworkKit';
import { fileIo as fs } from '@kit.CoreFileKit';
import { ensureDir, exists, fileSize, hashFile, removePath, writeAt, yieldToEventLoop } from './SteamFiles';
import { hexOf } from './SteamProto';

const DOMAIN: number = 0x0000;
const TAG: string = 'PAL4/HdUi';
const REPO: string = 'betesla/OpenPAL4';
const LIMIT: number = 512 * 1024 * 1024;
const CHUNK: number = 4 * 1024 * 1024;
const SAFE_PART: RegExp = /^[A-Za-z0-9][A-Za-z0-9._-]{0,99}$/;

export interface HdUiPin {
  version: string;
  size: number;
  sha256: string;
  indexSha256: string;
}

interface HdUiPinFile {
  version: string;
  size: number;
  sha256: string;
  indexSha256: string;
}

export function parseHdUiPin(text: string): HdUiPin {
  const obj = JSON.parse(text) as HdUiPinFile;
  const version = obj.version;
  const sha256 = obj.sha256;
  const indexSha256 = obj.indexSha256;
  const size = obj.size;
  if (typeof version !== 'string' || !/^[0-9]+\.[0-9]+\.[0-9]+$/.test(version) ||
      typeof sha256 !== 'string' || !/^[0-9a-f]{64}$/.test(sha256) ||
      typeof indexSha256 !== 'string' || !/^[0-9a-f]{64}$/.test(indexSha256) ||
      typeof size !== 'number' || !Number.isSafeInteger(size) || size < 1 || size > LIMIT) {
    throw new Error('高清界面版本清单无效');
  }
  const pin: HdUiPin = { version: version, size: size, sha256: sha256, indexSha256: indexSha256 };
  return pin;
}

function trustedUrl(url: string, tag: string, name: string): boolean {
  if (!url.startsWith('https://') || url.includes('?') || url.includes('#')) return false;
  const expected = 'https://gitee.com/' + REPO + '/releases/download/' + tag + '/' + name;
  const fallback = 'https://github.com/' + REPO + '/releases/download/' + tag + '/' + name;
  return url === expected || url === fallback;
}

async function validArchive(path: string, pin: HdUiPin): Promise<boolean> {
  if (!exists(path) || fileSize(path) !== pin.size) return false;
  return hexOf(await hashFile(path, 'SHA256', pin.size)) === pin.sha256;
}

/** Range-download into part with a constant 4 MiB memory budget. */
async function transferRange(url: string, part: string, size: number,
  offset: number, onProgress: (done: number, total: number) => void): Promise<number> {
  const end = Math.min(offset + CHUNK - 1, size - 1);
  const client = http.createHttp();
  try {
    const response = await client.request(url, {
      method: http.RequestMethod.GET,
      header: { 'Range': 'bytes=' + offset + '-' + end, 'Accept-Encoding': 'identity' },
      expectDataType: http.HttpDataType.ARRAY_BUFFER,
      connectTimeout: 10000,
      readTimeout: 60000,
      maxLimit: size + 4096
    });
    if (response.responseCode !== 200 && response.responseCode !== 206) {
      throw new Error('高清资源服务器返回 HTTP ' + response.responseCode);
    }
    if (!(response.result instanceof ArrayBuffer)) {
      throw new Error('高清资源响应类型无效');
    }
    const bytes = new Uint8Array(response.result as ArrayBuffer);
    if (response.responseCode === 200 && offset === 0) {
      // Some mirrors ignore Range and return the whole archive in one response.
      if (bytes.length !== size) throw new Error('高清资源长度不匹配');
      writeAt(part, 0, bytes);
      onProgress(size, size);
      return size;
    }
    if (response.responseCode !== 206) throw new Error('高清资源服务器拒绝续传范围');
    const want = end - offset + 1;
    if (bytes.length !== want) throw new Error('高清资源分块长度不匹配');
    writeAt(part, offset, bytes);
    onProgress(offset + want, size);
    return offset + want;
  } finally {
    client.destroy();
  }
}

/** Download and verify the pinned HD UI ZIP; try Gitee first, then GitHub Releases. */
export async function fetchHdUiArchive(stageDir: string, pin: HdUiPin,
  onProgress: (done: number, total: number) => void): Promise<string> {
  if (!SAFE_PART.test(pin.version)) throw new Error('高清界面版本名无效');
  const name = 'OpenPAL4-HD-UI-' + pin.version + '.zip';
  const tag = 'hd-ui-v' + pin.version;
  const complete = stageDir + '/' + name;
  ensureDir(stageDir);
  if (await validArchive(complete, pin)) {
    onProgress(pin.size, pin.size);
    return complete;
  }
  removePath(complete);
  const part = stageDir + '/' + name + '.part';
  const urls = [
    'https://gitee.com/' + REPO + '/releases/download/' + tag + '/' + name,
    'https://github.com/' + REPO + '/releases/download/' + tag + '/' + name
  ];
  let lastError: string = '';
  for (const url of urls) {
    if (!trustedUrl(url, tag, name)) continue;
    removePath(part);
    let offset = 0;
    try {
      onProgress(0, pin.size);
      while (offset < pin.size) {
        offset = await transferRange(url, part, pin.size, offset, onProgress);
        if (offset % (4 * CHUNK) === 0) await yieldToEventLoop();
      }
      if (!await validArchive(part, pin)) {
        lastError = url + ' SHA-256 校验失败';
        removePath(part);
        continue;
      }
      if (exists(complete)) removePath(complete);
      // fs.renameSync 在同一 stageDir 内为元数据操作
      fs.renameSync(part, complete);
      onProgress(pin.size, pin.size);
      return complete;
    } catch (e) {
      lastError = url + ' ' + String(e);
      removePath(part);
    }
  }
  throw new Error('高清界面下载失败（Gitee 与 GitHub 均已尝试）：' + lastError);
}
