// Authorized Steam depot manifest, CDN chunk transfer and resume cache.
import { fileIo as fs } from '@kit.CoreFileKit';
import { http } from '@kit.NetworkKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import { PbReader, PbWriter, hexOf, readLeUint32, utf8Decode, utf8Encode } from './SteamProto';
import { sha1, sha256, base64UrlDecode, aesCbcDecryptPkcs7, aesEcbDecryptNoPad, HashStream } from './SteamCrypto';
import { EMsg, SteamCmClient } from './SteamCm';
import {
  ensureDir, exists, fileSize, removePath, renamePath, readAt, writeAt,
  truncateFile, hashFile, readFileBytes, unzipSingleEntry, yieldToEventLoop,
  processDepotChunk, sha1Of, sha256Of, concat, u32Le
} from './SteamFiles';

const DOMAIN: number = 0x0000;
const TAG: string = 'PAL4/SteamDepot';
const APP: number = 681820;
const DEPOT: number = 681821;
const WORKERS: number = 3;
const MAX_MANIFEST: number = 8 * 1024 * 1024;
const MAX_CHUNK_COMPRESSED: number = 2 * 1024 * 1024;
const MAX_CHUNK_PLAIN: number = 1024 * 1024;

const PAYLOAD_MAGIC: number = 0x71f617d0;
const METADATA_MAGIC: number = 0x1f4812be;
const SIGNATURE_MAGIC: number = 0x1b81b817;
const ENDOFMANIFEST_MAGIC: number = 0x32c415ab;

export interface SteamChunk {
  sha: string;
  crc: number;
  offset: number;
  compressed: number;
  uncompressed: number;
}

export interface SteamFileEntry {
  path: string; // gamedata/...
  size: number;
  sha1: string;
  chunks: SteamChunk[];
}

export interface SteamDownloadProgress {
  status(text: string): void;
  downloaded(bytes: number, total: number, networkBytes: number): void;
}

export interface SteamDepotPlan {
  cm: SteamCmClient;
  gid: bigint;
  hosts: string[];
  files: Map<string, SteamFileEntry>; // selected resources
  depotKey: Uint8Array;
  cdn: SteamCdn; // [PAL4_OHOS 修复] 复用探测阶段已取得的 CDN 授权，避免正式下载 token 丢失
}

const EXTENSIONS: Map<string, string[]> = new Map([
  ['Common', ['hnt']],
  ['cursor', ['cur', 'curx', 'ani', 'ico']],
  ['Music', ['smp']],
  ['PALSound', ['mp3', 'wav']],
  ['PALWorld', ['cpk']]
]);

function invalid(message: string): never {
  throw new Error(message);
}

function regexGroup(m: RegExpMatchArray | null, index: number): string {
  if (!m || index >= m.length) return '';
  const value: string | undefined = m[index];
  return value === undefined ? '' : value;
}

async function attempt<T>(message: string, block: (n: number) => Promise<T>): Promise<T> {
  for (let n = 0; n < 4; n++) {
    if (n > 0) await new Promise<void>((r) => setTimeout(r, 250 << (n - 1)));
    try {
      return await block(n);
    } catch (e) {
      if (String(e).includes('已取消')) throw new Error(String(e));
    }
  }
  throw new Error(message);
}

export async function fetchDepotPlan(cm: SteamCmClient,
  expectedCpk: Map<string, string>, progress: SteamDownloadProgress): Promise<SteamDepotPlan> {
  progress.status('正在获取 Steam 游戏授权和资源清单…');
  const keyReq = new PbWriter();
  keyReq.varint(1, DEPOT);
  keyReq.varint(2, APP);
  const keyResp = await attempt('获取 Steam 游戏授权失败', () =>
    cm.callProto(EMsg.CLIENT_GET_DEPOT_DECRYPTION_KEY,
      EMsg.CLIENT_GET_DEPOT_DECRYPTION_KEY_RESPONSE, keyReq, 45000));
  const depotKey = keyResp.bytes(3);
  if (keyResp.uint(1) !== 1 || keyResp.uint(2) !== DEPOT || depotKey.length !== 32) {
    invalid('Steam 未授予下载权限，请确认当前账号拥有《仙剑奇侠传四》');
  }

  let gid: bigint = 0n;
  try {
    gid = await attempt('读取 Steam 公开版本失败', async () => {
      const tokenReq = new PbWriter();
      tokenReq.varint(2, APP);
      const tokenResp = await cm.callProto(EMsg.CLIENT_PICS_ACCESS_TOKEN_REQUEST,
        EMsg.CLIENT_PICS_ACCESS_TOKEN_RESPONSE, tokenReq, 45000);
      let token = 0n;
      for (const item of tokenResp.all(3)) {
        const r = new PbReader(item.bytes);
        if (r.uint(1) === APP) token = r.big(2);
      }
      const picsReq = new PbWriter();
      const app = new PbWriter();
      app.varint(1, APP);
      app.varint(2, token);
      picsReq.sub(2, app);
      const picsResp = await cm.callProto(EMsg.CLIENT_PICS_PRODUCT_INFO_REQUEST,
        EMsg.CLIENT_PICS_PRODUCT_INFO_RESPONSE, picsReq, 45000);
      for (const item of picsResp.all(1)) {
        const r = new PbReader(item.bytes);
        if (r.uint(1) !== APP) continue;
        const kv = utf8Decode(r.bytes(5));
        const match = kv.match(/"depots"\s*\{\s*"681821"\s*\{[\s\S]*?"manifests"\s*\{\s*"public"\s*\{\s*(?:"gid"\s*"(\d+)"|"(\d+)")/);
        const raw = regexGroup(match, 1) || regexGroup(match, 2);
        if (raw && BigInt(raw) > 0n) return BigInt(raw);
      }
      throw new Error('PICS 中没有 public manifest gid');
    });
  } catch (e) {
    depotKey.fill(0);
    throw new Error(String(e));
  }

  const serversResp = await attempt('无法获取 Steam 内容服务器', () =>
    cm.callService('ContentServerDirectory.GetServersForSteamPipe#1',
      new PbWriter(), true, 45000));
  const hosts: string[] = [];
  for (const item of serversResp.all(1)) {
    const r = new PbReader(item.bytes);
    const type = r.str(1);
    if (r.uint(10) !== 0) continue; // use_as_proxy
    if (type !== 'CDN' && type !== 'SteamCache') continue;
    const allowed = r.all(13).map((x) => x.varint);
    if (allowed.length > 0 && !allowed.some((x) => x === BigInt(APP))) continue;
    const host = r.str(9).length > 0 ? r.str(9) : r.str(8);
    if (host.length > 0 && !hosts.includes(host)) hosts.push(host);
    // [PAL4_OHOS 修复] 多收集候选节点，再经 probeHosts 实测筛掉证书不匹配/403 的节点。
    if (hosts.length >= 16) break;
  }
  if (hosts.length === 0) {
    depotKey.fill(0);
    invalid('无法获取 Steam 内容服务器');
  }

  const codeResp = await attempt('Steam 未授予资源清单访问权限', () => {
    const req = new PbWriter();
    req.varint(1, APP);
    req.varint(2, DEPOT);
    req.varint(3, gid);
    req.varint(4, 'public');
    return cm.callService('ContentServerDirectory.GetManifestRequestCode#1', req, true, 45000);
  });
  const code = codeResp.big(1);
  if (code === 0n) {
    depotKey.fill(0);
    invalid('Steam 未授予资源清单访问权限');
  }

  const cdn = new SteamCdn(cm, hosts, depotKey);
  try {
    const manifest = await cdn.manifest(gid, code);
    const files = selectResources(manifest, expectedCpk);
    // [PAL4_OHOS 修复] Steam 返回的部分 CDN 节点 TLS 证书与域名不匹配或拒绝分块请求，
    // 下载前用真实 chunk 探测筛出当前网络可用的节点，避免分块下载反复失败。
    const good = await cdn.probeHosts(manifest);
    if (good.length > 0) {
      hosts.length = 0;
      for (const h of good) hosts.push(h);
    }
    hilog.info(DOMAIN, TAG, 'cdn hosts candidates=%{public}d usable=%{public}d list=%{public}s',
      cdn.hostCount(), good.length, hosts.join(','));
    return { cm, gid, hosts, files, depotKey, cdn };
  } catch (e) {
    depotKey.fill(0);
    throw new Error(String(e));
  }
}

interface RawManifestFile {
  size: number;
  sha1: Uint8Array;
  flags: number;
  linkTarget: string;
  chunks: SteamChunk[];
}

interface RawManifest {
  filenamesEncrypted: boolean;
  depotId: number;
  gid: bigint;
  files: Map<string, RawManifestFile>;
}

function parseManifest(data: Uint8Array, key: Uint8Array): RawManifest {
  const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
  let pos = 0;
  let payload: Uint8Array | null = null;
  let metadata: PbReader | null = null;
  while (pos + 4 <= data.length) {
    const magic = view.getUint32(pos, true);
    pos += 4;
    if (magic === ENDOFMANIFEST_MAGIC) break;
    if (pos + 4 > data.length) break;
    const len = view.getInt32(pos, true);
    pos += 4;
    if (len < 0 || pos + len > data.length) invalid('Steam 清单长度异常');
    const section = data.slice(pos, pos + len);
    pos += len;
    if (magic === PAYLOAD_MAGIC) payload = section;
    else if (magic === METADATA_MAGIC) metadata = new PbReader(section);
    else if (magic === SIGNATURE_MAGIC) continue;
    else invalid('Steam 清单格式不受支持 (magic=' + magic.toString(16) + ')');
  }
  if (!payload || !metadata) invalid('Steam 清单内容不完整');
  if (metadata.uint(1) !== DEPOT) invalid('Steam 清单 depot 不匹配');
  const encryptedNames = metadata.uint(4) !== 0;
  const result: RawManifest = {
    filenamesEncrypted: encryptedNames,
    depotId: metadata.uint(1),
    gid: metadata.big(2),
    files: new Map()
  };
  const payloadReader = new PbReader(payload);
  for (const item of payloadReader.all(1)) {
    const f = new PbReader(item.bytes);
    let name = f.str(1);
    if (encryptedNames) {
      name = decodeEncryptedName(name, key);
    }
    const chunks: SteamChunk[] = [];
    for (const c of f.all(6)) {
      const cr = new PbReader(c.bytes);
      chunks.push({
        sha: hexOf(cr.bytes(1)),
        crc: cr.fixed32(2),
        offset: cr.uint(3),
        uncompressed: cr.uint(4),
        compressed: cr.uint(5)
      });
    }
    result.files.set(name, {
      size: f.uint(2),
      flags: f.uint(3),
      linkTarget: f.str(7),
      sha1: f.bytes(5),
      chunks
    });
  }
  return result;
}

function decodeEncryptedName(encoded: string, key: Uint8Array): string {
  const bytes = base64UrlDecode(encoded);
  if (bytes.length < 32) invalid('Steam 加密文件名格式无效');
  const iv = aesEcbDecryptNoPad(key, bytes.slice(0, 16));
  const plain = aesCbcDecryptPkcs7(key, iv, bytes.slice(16));
  // [PAL4_OHOS 修复] Steam 清单的加密文件名明文是 NUL 结尾的 C 字符串，
  // 必须截掉尾部 NUL；否则扩展名会变成 'cpk\0'/'mp3\0'，导致全部文件被筛选跳过。
  let end = plain.length;
  while (end > 0 && plain[end - 1] === 0) end--;
  return utf8Decode(plain.slice(0, end));
}

function selectResources(manifest: RawManifest, expectedCpk: Map<string, string>): Map<string, SteamFileEntry> {
  const files = manifest.files;
  const hasSound = Array.from(files.keys()).some((p) =>
    p.replace(/\\/g, '/').toLowerCase().startsWith('gamedata/palsound/'));
  let rootCount: number = 0;
  let patchCount: number = 0;
  for (const p of files.keys()) {
    const low = p.replace(/\\/g, '/').toLowerCase();
    if (low.startsWith('gamedata/')) rootCount++;
    else if (low.startsWith('gamepatch/')) patchCount++;
  }
  hilog.info(DOMAIN, TAG,
    'manifest inspect files=%{public}d encrypted=%{public}d hasSound=%{public}d gamedata=%{public}d gamepatch=%{public}d sample=%{public}s',
    files.size, manifest.filenamesEncrypted ? 1 : 0, hasSound ? 1 : 0,
    rootCount, patchCount, Array.from(files.keys()).slice(0, 10).join(' | '));
  const part = /^[a-zA-Z0-9_-][a-zA-Z0-9_.-]{0,254}$/;
  const seen = new Set<string>();
  const result = new Map<string, SteamFileEntry>();
  for (const rawName of files.keys()) {
    const file: RawManifestFile = files.get(rawName)!;
    if ((file.flags & 64) !== 0) continue; // EDepotFileFlag.Directory
    const path = rawName.replace(/\\/g, '/');
    const lower = path.toLowerCase();
    let parts: string[];
    if (lower.startsWith('gamedata/')) parts = path.split('/').slice(1);
    else if (!hasSound && lower.startsWith('gamepatch/gamedata/palsound/')) parts = path.split('/').slice(2);
    else continue;
    const ext = parts[parts.length - 1].split('.').pop()?.toLowerCase() ?? '';
    let name: string;
    if (parts.length === 1 && ext === 'cpk') {
      name = parts[0].toLowerCase();
    } else {
      let dir: string | undefined;
      for (const key of EXTENSIONS.keys()) {
        if (key.toLowerCase() === parts[0].toLowerCase()) { dir = key; break; }
      }
      if (!dir || parts.length < 2 || !EXTENSIONS.get(dir)!.includes(ext)) continue;
      name = dir + '/' + parts.slice(1).join('/');
    }
    if ((file.flags & 512) !== 0 || file.linkTarget.length > 0 ||
      parts.some((p) => !part.test(p) || p.endsWith('.')) || path.length > 1024 ||
      seen.has(name.toLowerCase()) || file.sha1.length !== 20 ||
      file.size < 1 || file.size > 0x7fffffff) invalid('Steam 资源清单不完整或路径异常');
    seen.add(name.toLowerCase());
    file.chunks.sort((a, b) => a.offset - b.offset);
    let offset = 0;
    for (const c of file.chunks) {
      if (c.offset !== offset || c.sha.length !== 40 ||
        c.compressed < 1 || c.compressed > MAX_CHUNK_COMPRESSED ||
        c.uncompressed < 1 || c.uncompressed > MAX_CHUNK_PLAIN) invalid('Steam 分块信息异常');
      offset += c.uncompressed;
    }
    if (offset !== file.size) invalid('Steam 文件大小与分块不符');
    result.set('gamedata/' + name, {
      path: 'gamedata/' + name,
      size: file.size,
      sha1: hexOf(file.sha1),
      chunks: file.chunks
    });
  }
  const cpkNames = new Set<string>();
  for (const path of result.keys()) {
    if (!path.toLowerCase().endsWith('.cpk')) continue;
    const key = path.slice('gamedata/'.length).toLowerCase();
    if (expectedCpk.get(key) === undefined) invalid('Steam CPK 不在原版清单中：' + path);
    cpkNames.add(key);
  }
  if (cpkNames.size !== 85 || expectedCpk.size !== 85) {
    const missing: string[] = [];
    for (const key of expectedCpk.keys()) {
      if (!cpkNames.has(key)) missing.push(key);
      if (missing.length >= 20) break;
    }
    hilog.warn(DOMAIN, TAG,
      'cpk mismatch: manifestFiles=%{public}d selected=%{public}d cpk=%{public}d expected=%{public}d missing=%{public}s sample=%{public}s',
      files.size, result.size, cpkNames.size, expectedCpk.size,
      missing.join(','), Array.from(cpkNames).slice(0, 12).join(','));
    invalid('Steam 游戏版本与原版 CPK 清单不符');
  }
  for (const dir of EXTENSIONS.keys()) {
    if (!Array.from(seen).some((s) => s.startsWith(dir.toLowerCase() + '/'))) {
      invalid('Steam 资源清单缺少 ' + dir);
    }
  }
  return result;
}

export class SteamCdn {
  private cm: SteamCmClient;
  private hosts: string[];
  private key: Uint8Array;
  private tokens: Map<string, string> = new Map();
  // [PAL4_OHOS 修复] 并发 worker 共用同一 host 的授权申请，避免重复请求 CM 与旧 token 覆盖新 token。
  private pendingTokens: Map<string, Promise<string>> = new Map();
  private next: number = 0;

  constructor(cm: SteamCmClient, hosts: string[], key: Uint8Array) {
    this.cm = cm;
    this.hosts = hosts;
    this.key = key;
  }

  hostCount(): number {
    return this.hosts.length;
  }

  // [PAL4_OHOS 修复] 用真实 chunk 请求验证每个 CDN 节点，筛掉 TLS 证书不匹配或 403 的节点。
  async probeHosts(manifest: RawManifest): Promise<string[]> {
    let probe: SteamChunk | null = null;
    for (const f of manifest.files.values()) {
      for (const c of f.chunks) {
        if (c.compressed > 0 && c.compressed <= 1024 * 1024) { probe = c; break; }
      }
      if (probe) break;
    }
    if (!probe) return [];
    const probeSha: string = probe.sha;
    const probeSize: number = probe.compressed;
    const good: string[] = [];
    for (const host of this.hosts) {
      let ok = false;
      for (let n = 0; n < 2 && !ok; n++) {
        try {
          const token = await this.authToken(host, true);
          const data = await this.request(host, 'chunk/' + probeSha, token, probeSize, undefined, 8000);
          if (data && data.length === probeSize) ok = true;
        } catch (e) {
          hilog.warn(DOMAIN, TAG, 'cdn probe failed host=%{public}s err=%{public}s',
            host, String(e).slice(0, 160));
        }
      }
      if (ok) {
        good.push(host);
        hilog.info(DOMAIN, TAG, 'cdn probe ok host=%{public}s', host);
      } else {
        hilog.warn(DOMAIN, TAG, 'cdn probe unusable host=%{public}s', host);
      }
    }
    return good;
  }

  async manifest(gid: bigint, code: bigint): Promise<RawManifest> {
    const zip = await attempt('下载或校验 Steam 资源清单失败', (n) =>
      this.fetch(this.hosts[n % this.hosts.length],
        'manifest/' + gid.toString() + '/5/' + code.toString(), MAX_MANIFEST));
    const raw = unzipSingleEntry(zip, MAX_MANIFEST);
    const manifest = parseManifest(raw, this.key);
    if (manifest.depotId !== DEPOT || manifest.gid !== gid) invalid('Steam 清单标识不匹配');
    return manifest;
  }

  async chunk(info: SteamChunk, countNetwork: (bytes: number) => void): Promise<Uint8Array> {
    const first = this.next++;
    return attempt('Steam 资源分块下载或校验失败，请检查网络后重试', async (n) => {
      const host = this.hosts[(first + n) % this.hosts.length];
      const data = await this.fetch(host, 'chunk/' + info.sha, info.compressed, countNetwork);
      if (data.length !== info.compressed) {
        throw new Error('Steam 分块大小不符: got=' + data.length + ' want=' + info.compressed);
      }
      let plain: Uint8Array;
      try {
        plain = processDepotChunk(data, info.uncompressed, this.key, info.crc);
      } catch (e) {
        hilog.warn(DOMAIN, TAG, 'chunk decode failed sha=%{public}s host=%{public}s size=%{public}d/%{public}d crc=%{public}u err=%{public}s',
          info.sha.slice(0, 16), host, info.compressed, info.uncompressed, info.crc, String(e).slice(0, 180));
        throw new Error(String(e));
      }
      const digest = hexOf(sha1(plain));
      if (digest !== info.sha) {
        hilog.warn(DOMAIN, TAG, 'chunk sha1 mismatch sha=%{public}s want=%{public}s got=%{public}s',
          info.sha.slice(0, 16), info.sha.slice(0, 16), digest.slice(0, 16));
        throw new Error('Steam 分块 SHA-1 校验失败');
      }
      return plain;
    });
  }

  // [PAL4_OHOS 修复] 统一申请并缓存 CDN 授权：host 为 string 字段（PbWriter.varint 会自动按 string 编码）；
  // 并发请求共享同一个 Promise，403/401 时刷新 token 后重试。
  private async authToken(host: string, force: boolean): Promise<string> {
    if (!force) {
      const cached = this.tokens.get(host);
      if (cached && cached.length > 0) return cached;
      const pending = this.pendingTokens.get(host);
      if (pending) return await pending;
    }
    const task = (async (): Promise<string> => {
      const tokenReq = new PbWriter();
      tokenReq.varint(1, DEPOT);
      tokenReq.varint(2, host);
      tokenReq.varint(3, APP);
      const tokenResp = await this.cm.callService(
        'ContentServerDirectory.GetCDNAuthToken#1', tokenReq, true, 45000);
      // CContentServerDirectory_GetCDNAuthToken_Response: field 1 = token (string).
      const token = tokenResp.str(1).replace(/^\?/, '');
      if (token.length === 0) invalid('Steam CDN 授权为空 host=' + host);
      this.tokens.set(host, token);
      hilog.info(DOMAIN, TAG, 'cdn auth token host=%{public}s len=%{public}d',
        host, token.length);
      return token;
    })();
    this.pendingTokens.set(host, task);
    try {
      return await task;
    } finally {
      if (this.pendingTokens.get(host) === task) this.pendingTokens.delete(host);
    }
  }

  private async fetch(host: string, path: string, limit: number,
    countNetwork?: (bytes: number) => void): Promise<Uint8Array> {
    const token = await this.authToken(host, false);
    let data = await this.request(host, path, token, limit, countNetwork);
    if (data) return data;
    // 403/401 说明旧 token 已失效或不属于该 host，强制刷新一次再请求。
    const fresh = await this.authToken(host, true);
    data = await this.request(host, path, fresh, limit, countNetwork);
    if (!data) invalid('Steam CDN 拒绝访问 host=' + host);
    return data;
  }

  private async request(host: string, path: string, token: string | undefined, limit: number,
    countNetwork?: (bytes: number) => void, timeoutMs: number = 30000): Promise<Uint8Array | null> {
    const url = 'https://' + host + '/depot/' + DEPOT + '/' + path +
      (token ? (token.includes('?') ? '&' : '?') + token : '');
    const client = http.createHttp();
    try {
      const resp = await client.request(url, {
        method: http.RequestMethod.GET,
        header: { 'User-Agent': 'OpenPAL4-HarmonyOS' },
        expectDataType: http.HttpDataType.ARRAY_BUFFER,
        connectTimeout: timeoutMs,
        readTimeout: timeoutMs
      });
      if (resp.responseCode !== 200) {
        let body = '';
        try {
          if (typeof resp.result === 'string') body = resp.result.slice(0, 120);
          else if (resp.result instanceof ArrayBuffer) {
            body = utf8Decode(new Uint8Array(resp.result).slice(0, 120));
          }
        } catch (_) {}
        hilog.warn(DOMAIN, TAG, 'cdn http %{public}d host=%{public}s path=%{public}s body=%{public}s',
          resp.responseCode, host, path.slice(0, 80), body);
        return null;
      }
      const bytes = new Uint8Array(resp.result as ArrayBuffer);
      if (bytes.length > limit) invalid('Steam 响应超过大小限制');
      if (countNetwork) countNetwork(bytes.length);
      return bytes;
    } catch (e) {
      const msg = String(e);
      hilog.warn(DOMAIN, TAG, 'cdn request failed host=%{public}s path=%{public}s err=%{public}s',
        host, path.slice(0, 80), msg.slice(0, 160));
      if (msg.includes('403') || msg.includes('401')) return null;
      throw new Error(msg);
    } finally {
      client.destroy();
    }
  }
}

export interface DepotDownloadOptions {
  installedRoot?: string;
  expectedCpk?: Map<string, string>;
}

export async function downloadDepotFiles(plan: SteamDepotPlan, stageRoot: string,
  progress: SteamDownloadProgress, options: DepotDownloadOptions = {}): Promise<void> {
  // [PAL4_OHOS 修复] 复用 fetchDepotPlan 中的 SteamCdn，保留 probeHosts 已验证的 CDN token。
  const cdn = plan.cdn;
  const queue = Array.from(plan.files.values()).sort((a, b) => b.size - a.size);
  let index = 0;
  let done = 0;
  let failed: Error | null = null;
  let abort = false;
  const total = queue.reduce((s, f) => s + f.size, 0);
  const report = (bytes: number, network: number): void => {
    done += bytes;
    progress.downloaded(done, total, network);
  };
  const worker = async (): Promise<void> => {
    while (!abort) {
      const entry = queue[index++];
      if (!entry) return;
      try {
        if (options.installedRoot) {
          const installed = options.installedRoot + '/' + entry.path;
          const cpkName = entry.path.toLowerCase().endsWith('.cpk')
            ? entry.path.slice('gamedata/'.length).toLowerCase() : '';
          const sha256 = cpkName && options.expectedCpk ? options.expectedCpk.get(cpkName) : undefined;
          if (await verifyInstalledFile(installed, entry, sha256)) {
            report(entry.size, 0);
            continue;
          }
        }
        await receiveFile(entry, stageRoot, cdn, report);
        // [PAL4_OHOS 修复] 复用缓存时几乎全是文件 I/O，定期让出主线程，
        // 避免连续同步操作触发 THREAD_BLOCK_6S 应用冻结。
        await yieldToEventLoop();
      } catch (e) {
        if (failed === null) {
          failed = e instanceof Error ? e : new Error(String(e));
          abort = true;
        }
        return;
      }
    }
  };
  // [PAL4_OHOS 修复] 等所有 worker 退出后再抛错，避免 SteamTransfer.finally 清理 stageRoot
  // 时仍有 worker 读写 resume-*.part，导致 ENOENT 次生错误覆盖真实失败原因。
  await Promise.all([worker(), worker(), worker()]);
  if (failed !== null) {
    const err: Error = failed;
    throw err;
  }
}

async function receiveFile(entry: SteamFileEntry, stageRoot: string, cdn: SteamCdn,
  report: (bytes: number, network: number) => void): Promise<void> {
  if (!entry.path.startsWith('gamedata/')) invalid('Steam 下载路径无效');
  const target = stageRoot + '/' + entry.path;
  // [PAL4_OHOS 修复] 复用已下载文件时改用异步校验，避免同步 hashFile 连续占用主线程。
  if (await verifyInstalledFile(target, entry)) {
    report(entry.size, 0);
    return;
  }
  const parts = entry.path.split('/');
  let dir = stageRoot;
  for (let i = 0; i < parts.length - 1; i++) {
    dir += '/' + parts[i];
    ensureDir(dir);
  }
  // [PAL4_OHOS 修复] 缩短断点缓存文件名（16 位 hex 对 7361 个文件已足够唯一），
  // 排除沙盒文件系统对长文件名/长路径的限制。
  const tag = hexOf(sha256(utf8Encode(entry.path))).slice(0, 16);
  const part = stageRoot + '/resume-' + tag + '.part';
  if (exists(part) && fileSize(part) > entry.size) truncateFile(part, entry.size);
  const digest = new HashStream('SHA1');
  let networkBytes = 0;
  for (const chunk of entry.chunks) {
    let cached = readVerifiedChunk(part, chunk);
    if (!cached) {
      cached = await cdn.chunk(chunk, (n) => { networkBytes += n; });
      writeAt(part, chunk.offset, cached);
    }
    digest.update(cached);
    report(cached.length, networkBytes);
    networkBytes = 0;
  }
  if (hexOf(digest.finish()) !== entry.sha1) invalid('Steam 文件完整性校验失败: ' + entry.path);
  if (exists(part)) truncateFile(part, entry.size);
  renamePath(part, target);
}

function readVerifiedChunk(path: string, chunk: SteamChunk): Uint8Array | null {
  if (!exists(path) || fileSize(path) < chunk.offset + chunk.uncompressed) return null;
  // [PAL4_OHOS 修复] 断点缓存文件被并发清理或尚未落盘时，读取失败只当作无缓存，
  // 交由 writeAt 重建，避免 ENOENT 覆盖真正的下载失败原因。
  try {
    const data = readAt(path, chunk.offset, chunk.uncompressed);
    return data.length === chunk.uncompressed && hexOf(sha1Of(data)) === chunk.sha ? data : null;
  } catch (e) {
    hilog.warn(DOMAIN, TAG, 'resume cache read failed path=%{public}s err=%{public}s',
      path, String(e).slice(0, 120));
    return null;
  }
}

export async function verifyInstalledFile(path: string, entry: SteamFileEntry,
  expectedSha256?: string): Promise<boolean> {
  // [PAL4_OHOS 修复] 首次下载时 installedRoot 中尚无资源文件，直接 openSync 会抛 ENOENT
  // 中断整个下载流程；先检查存在性和大小，不存在则交由 CDN 下载。
  if (!exists(path) || fileSize(path) !== entry.size) return false;
  const md = new HashStream(expectedSha256 ? 'SHA256' : 'SHA1');
  const fd = fs.openSync(path, fs.OpenMode.READ_ONLY);
  try {
    const buf = new ArrayBuffer(1024 * 1024);
    let done = 0;
    let ticks = 0;
    while (done < entry.size) {
      const len = Math.min(buf.byteLength, entry.size - done);
      const n = await fs.read(fd.fd, buf, { offset: done, length: len });
      if (n <= 0) return false;
      md.update(new Uint8Array(buf, 0, n));
      done += n;
      if (++ticks % 8 === 0) await yieldToEventLoop();
    }
    const digest = hexOf(md.finish());
    return expectedSha256 ? digest === expectedSha256 : digest === entry.sha1;
  } finally {
    fs.closeSync(fd.fd);
  }
}

export function resumeCachePath(stageRoot: string, path: string): string {
  return stageRoot + '/resume-' + hexOf(sha256(utf8Encode(path))) + '.part';
}
