// Read-only Steam Cloud save snapshot download.
import { http } from '@kit.NetworkKit';
import { PbReader, PbWriter, hexOf, utf8Decode } from './SteamProto';
import { sha1, utf8 } from './SteamCrypto';
import { SteamCmClient } from './SteamCm';
import { SteamDownloadProgress } from './SteamDepot';
import { ensureDir, writeFileBytes, unzipSingleEntry } from './SteamFiles';

const APP: number = 681820;
const MAX_FILE: number = 64 * 1024 * 1024;
const SAVE_NAME: RegExp = /^(?:%GameInstall%\/?|)save\/([0-9]{1,4})\.(dat|png|bmp|jpg|jpeg)$/i;

interface CloudEntry {
  remote: string;
  local: string;
  size: number;
  sha: string;
}

export async function downloadCloudSaves(cm: SteamCmClient, cloudRoot: string,
  progress: SteamDownloadProgress): Promise<number> {
  progress.status('正在读取 Steam 云存档清单…');
  const listReq = new PbWriter();
  listReq.varint(1, APP);
  listReq.varint(2, 0);
  const manifest = await cm.callService('Cloud.GetAppFileChangelist#1', listReq, true, 30000);
  // CCloud_GetAppFileChangelist_Response: field 1 = current_change_number,
  // field 3 = is_only_delta. A full snapshot must not be a delta.
  if (manifest.uint(3) !== 0) {
    throw new Error('无法获取完整的 Steam 云存档列表');
  }
  const prefixes: string[] = [];
  for (const p of manifest.all(4)) prefixes.push(utf8Decode(p.bytes));
  const entries: CloudEntry[] = [];
  const seen = new Set<string>();
  for (const item of manifest.all(2)) {
    const r = new PbReader(item.bytes);
    if (r.uint(5) !== 0) continue; // persistState != 0
    const prefixIndex = r.has(7) ? r.uint(7) : -1;
    const prefix = prefixIndex >= 0
      ? (prefixIndex < prefixes.length ? prefixes[prefixIndex] : '')
      : '';
    const separator = prefix.length === 0 || prefix.endsWith('/') || prefix.endsWith('\\') ||
      prefix.endsWith('%') ? '' : '/';
    const remote = prefix + separator + r.str(1);
    const match: RegExpMatchArray | null = remote.replace(/\\/g, '/').match(SAVE_NAME);
    if (!match) continue;
    const local = match[1] + '.' + match[2].toLowerCase();
    if (seen.has(local)) throw new Error('Steam 云存档存在重复槽位');
    seen.add(local);
    const size = r.uint(4);
    const sha = r.bytes(2);
    if (size < 1 || size > MAX_FILE || sha.length !== 20) {
      throw new Error('Steam 云存档信息无效');
    }
    entries.push({ remote, local, size, sha: hexOf(sha) });
  }
  const slots = new Set(entries.filter((e) => e.local.endsWith('.dat'))
    .map((e) => e.local.substring(0, e.local.indexOf('.'))));
  if (slots.size === 0) throw new Error('Steam 云端没有找到仙剑四存档');
  const selected = entries.filter((e) => e.local.endsWith('.dat') ||
    slots.has(e.local.substring(0, e.local.indexOf('.'))));
  const total = selected.reduce((s, e) => s + e.size, 0);
  const saveDir = cloudRoot + '/save';
  ensureDir(saveDir);
  let done = 0;
  let network = 0;
  for (const entry of selected) {
    const req = new PbWriter();
    req.varint(1, APP);
    req.varint(2, entry.remote);
    const resp = await cm.callService('Cloud.ClientFileDownload#1', req, true, 30000);
    // CCloud_ClientFileDownload_Response: field 1 = appid.
    if (resp.uint(1) !== APP) throw new Error('获取 Steam 云存档下载信息失败');
    const info = resp;
    if (info.uint(6) !== 0 || info.uint(11) !== 0 || info.uint(9) === 0) {
      throw new Error('Steam 云存档下载信息无效或已发生变化');
    }
    const fileSize = info.uint(2);
    if (info.has(3) && info.uint(3) !== entry.size) {
      throw new Error('Steam 云存档大小校验失败');
    }
    if (info.has(4) && hexOf(info.bytes(4)) !== entry.sha) {
      throw new Error('Steam 云存档 SHA-1 校验失败');
    }
    const host = info.str(7);
    const path = info.str(8);
    if (host.length === 0 || path.length === 0 || host.includes('@')) {
      throw new Error('Steam 云存档下载地址无效');
    }
    const headers: Record<string, string> = {};
    for (const h of info.all(10)) {
      const hr = new PbReader(h.bytes);
      const name = hr.str(1);
      const value = hr.str(2);
      if (name.includes('\r') || name.includes('\n') || value.includes('\r') || value.includes('\n')) {
        throw new Error('Steam 云存档下载信息无效');
      }
      headers[name] = value;
    }
    const data = await fetchHttps('https://' + host + path, headers);
    network += data.length;
    let plain = data;
    if (fileSize !== entry.size) {
      plain = unzipSingleEntry(data, entry.size);
    }
    if (plain.length !== entry.size || hexOf(sha1(plain)) !== entry.sha) {
      throw new Error('Steam 云存档完整性校验失败');
    }
    writeFileBytes(saveDir + '/' + entry.local, plain);
    done += entry.size;
    progress.downloaded(done, total, network);
  }
  return selected.length;
}

async function fetchHttps(url: string, headers: Record<string, string>): Promise<Uint8Array> {
  const client = http.createHttp();
  try {
    const resp = await client.request(url, {
      method: http.RequestMethod.GET,
      header: headers,
      expectDataType: http.HttpDataType.ARRAY_BUFFER,
      connectTimeout: 30000,
      readTimeout: 30000
    });
    if (resp.responseCode !== 200) throw new Error('Steam 云存档下载失败');
    return new Uint8Array(resp.result as ArrayBuffer);
  } finally {
    client.destroy();
  }
}
