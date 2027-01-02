// Pinned HD UI preparation: reuse verified installed files, otherwise download
// the independent release ZIP (Gitee -> GitHub) and verify every member against
// the bundled ui.tsv before any file is published into the game sandbox.
import { common } from '@kit.AbilityKit';
import { fileIo as fs } from '@kit.CoreFileKit';
import { zlib } from '@kit.BasicServicesKit';
import { cryptoFramework } from '@kit.CryptoArchitectureKit';
import { hexOf, utf8Decode, utf8Encode } from './SteamProto';
import {
  crc32Of, ensureDir, exists, fileSize, hashFile, readFileBytes,
  removeTree, sha256Of, writeFileBytes, yieldToEventLoop
} from './SteamFiles';
import { fetchHdUiArchive, parseHdUiPin } from './HdUiDownload';

const UI_PREFIX: string = 'mods/openpal4/gamedatas/ui/';

export interface HdUiItem {
  size: number;
  sha256: string;
  crc: number;
  name: string;
}

export interface HdUiPrepareResult {
  items: HdUiItem[];
  installed: boolean;
}

function assert(ok: boolean, message: string): void {
  if (!ok) throw new Error(message);
}

function parentOf(path: string): string {
  const idx = path.lastIndexOf('/');
  return idx > 0 ? path.substring(0, idx) : path;
}

export function parseUiIndex(text: string): HdUiItem[] {
  const items: HdUiItem[] = [];
  const names = new Set<string>();
  for (const line of text.split('\n')) {
    if (line.length === 0) continue;
    const parts = line.split('\t');
    assert(parts.length === 4 && /^(0|[1-9][0-9]*)$/.test(parts[0]) &&
      /^[0-9a-f]{64}$/.test(parts[1]) && /^(0|[1-9][0-9]*)$/.test(parts[2]),
      'Steam UI 清单无效');
    const size = Number(parts[0]);
    const crc = Number(parts[2]);
    assert(Number.isSafeInteger(size) && Number.isSafeInteger(crc) &&
      size > 0 && size <= 32 * 1024 * 1024 && crc <= 0xffffffff &&
      parts[3].length > 0 && !parts[3].startsWith('/') && !parts[3].includes('\\') &&
      parts[3].split('/').every((p) => p.length > 0 && p !== '.' && p !== '..') &&
      !names.has(parts[3].toLowerCase()), 'Steam UI 路径或大小无效：' + parts[3]);
    names.add(parts[3].toLowerCase());
    items.push({ size: size, sha256: parts[1], crc: crc, name: parts[3] });
  }
  assert(items.length > 0, 'Steam UI 清单为空');
  return items;
}

async function matchesFile(path: string, item: HdUiItem): Promise<boolean> {
  if (!exists(path) || fileSize(path) !== item.size) return false;
  return hexOf(await hashFile(path, 'SHA256', item.size)) === item.sha256;
}

function sha256Text(text: string): string {
  const md = cryptoFramework.createMd('SHA256');
  md.updateSync({ data: utf8Encode(text) });
  return hexOf(new Uint8Array(md.digestSync().data));
}

async function installedIsComplete(uiRoot: string, items: HdUiItem[]): Promise<boolean> {
  if (!exists(uiRoot)) return false;
  for (let i = 0; i < items.length; i++) {
    if (!await matchesFile(uiRoot + items[i].name, items[i])) return false;
    if (i % 64 === 0) await yieldToEventLoop();
  }
  return true;
}

/** Prepare HD UI indexes and staged files; never modifies filesDir on failure. */
export async function prepareHdUi(ctx: common.UIAbilityContext, filesDir: string,
  stageDir: string, onProgress: (done: number, total: number) => void): Promise<HdUiPrepareResult> {
  const pin = parseHdUiPin(utf8Decode(ctx.resourceManager.getRawFileContentSync('steam/hd-ui.json')));
  const indexText = utf8Decode(ctx.resourceManager.getRawFileContentSync('steam/ui.tsv'));
  const indexHash = sha256Text(indexText);
  assert(indexHash === pin.indexSha256, '高清界面清单校验失败');
  const items = parseUiIndex(indexText);
  const uiRoot = filesDir + '/' + UI_PREFIX;
  if (await installedIsComplete(uiRoot, items)) {
    onProgress(1, 1);
    return { items: items, installed: true };
  }
  const archive = await fetchHdUiArchive(stageDir, pin, onProgress);
  const extractDir = stageDir + '/hd-ui-extract';
  const stagedUi = stageDir + '/' + UI_PREFIX;
  removeTree(extractDir);
  removeTree(stagedUi);
  ensureDir(extractDir);
  ensureDir(stagedUi);
  try {
    await zlib.decompressFile(archive, extractDir, {});
    for (let i = 0; i < items.length; i++) {
      const item = items[i];
      const source = extractDir + '/' + item.name;
      const bytes = readFileBytes(source);
      assert(bytes.length === item.size && hexOf(sha256Of(bytes)) === item.sha256 &&
        (crc32Of(bytes) >>> 0) === item.crc, '高清界面文件校验失败：' + item.name);
      const dest = stagedUi + item.name;
      ensureDir(parentOf(dest));
      writeFileBytes(dest, bytes);
      if (i % 16 === 0) await yieldToEventLoop();
    }
  } catch (e) {
    removeTree(extractDir);
    removeTree(stagedUi);
    throw new Error(String(e));
  }
  removeTree(extractDir);
  return { items: items, installed: false };
}
