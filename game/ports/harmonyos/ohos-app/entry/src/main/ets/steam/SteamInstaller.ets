// Verified installation of Steam depot files and HD UI into the HarmonyOS sandbox.
// Mirrors Android SteamPackage.kt: 85 CPK SHA-256 allowlist, pinned ui.tsv/hd-ui.json
// with independent HD UI download, staged publication and slot-wise cloud save import.
// All I/O is async chunked
// to avoid ArkUI main-thread XCollie timeouts on multi-gigabyte transfers.
import { common } from '@kit.AbilityKit';
import { fileIo as fs } from '@kit.CoreFileKit';
import { cryptoFramework } from '@kit.CryptoArchitectureKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import { hexOf, utf8Decode } from './SteamProto';
import { ensureDir, exists, fileSize, removePath, removeTree, yieldToEventLoop } from './SteamFiles';
import { SteamFileEntry } from './SteamDepot';
import { HdUiItem, parseUiIndex, prepareHdUi } from './HdUiResources';

const DOMAIN: number = 0x0000;
const TAG: string = 'PAL4/SteamInstall';
// [PAL4_OHOS 优化] 4MB 块减少 ArkTS 与 fileIo 之间的异步 IPC 次数；
// 安装阶段的校验仅保留必要的 SHA256（85 个 CPK 原版清单），
// 删除此前逐字节运行且结果从未使用的 JS CRC32 循环（3.1GB 约 32.5 亿次迭代，
// 把安装速度拖慢到 ~1.3MB/s）。UI 归档仍用原生 steamCodec.crc32 校验。
const BLOCK: number = 4 * 1024 * 1024;
const UI_PREFIX: string = 'mods/openpal4/gamedatas/ui/';
const SAVE_PREFIX: string = 'saves/save/';
const STAGE_NAME: string = '.steam-install-stage';
const READY_VERSION: string = 'pal4data-v1';

export type InstallProgress = (phase: string, done: number, total: number, detail: string) => void;

export interface SteamInstallOptions {
  ctx: common.UIAbilityContext;
  filesDir: string;
  stageRoot: string;
  sources: Map<string, SteamFileEntry>;
  onProgress: InstallProgress;
}

export interface SteamInstallResult {
  savedSlots: number;
  skippedSlots: number;
  installedFiles: number;
  reusedFiles: number;
}

interface SourceItem {
  path: string;         // gamedata/...
  from: string;         // absolute path of verified source
  size: number;
  installed: boolean;   // already in place, no copy required
}

function assert(ok: boolean, message: string): void {
  if (!ok) throw new Error(message);
}

function decodeUtf8(bytes: Uint8Array): string {
  return utf8Decode(bytes);
}

function readRawFile(ctx: common.UIAbilityContext, path: string): string {
  return decodeUtf8(ctx.resourceManager.getRawFileContentSync(path));
}

async function readFileChunk(path: string, offset: number, length: number): Promise<Uint8Array> {
  const fd = fs.openSync(path, fs.OpenMode.READ_ONLY);
  try {
    const buf = new ArrayBuffer(length);
    let done = 0;
    while (done < length) {
      const n = await fs.read(fd.fd, buf.slice(done), { offset: offset + done, length: length - done });
      if (n <= 0) break;
      done += n;
    }
    return new Uint8Array(buf, 0, done);
  } finally {
    fs.closeSync(fd.fd);
  }
}

async function writeNewFile(path: string, data: Uint8Array): Promise<void> {
  const fd = fs.openSync(path, fs.OpenMode.WRITE_ONLY | fs.OpenMode.CREATE | fs.OpenMode.TRUNC);
  try {
    let pos = 0;
    while (pos < data.length) {
      const n = await fs.write(fd.fd, data.slice(pos, Math.min(data.length, pos + BLOCK)).buffer);
      if (n <= 0) throw new Error('写入 Steam 安装文件失败：' + path);
      pos += n;
    }
  } finally {
    fs.closeSync(fd.fd);
  }
}

// [PAL4_OHOS 优化] 只读校验下载缓存中的源文件，不复制、不写盘。
// 校验全部通过后再由 renameSync 直接把源文件就位到 filesDir（同文件系统元数据操作，
// 零数据拷贝），避免多写一遍 3.1GB 造成 UFS 碎片与场景加载变慢。
async function verifySourceFile(from: string, size: number,
  expectedSha256?: string, onChunk?: (done: number) => void): Promise<void> {
  const fd = fs.openSync(from, fs.OpenMode.READ_ONLY);
  const md = expectedSha256 ? cryptoFramework.createMd('SHA256') : null;
  try {
    const buf = new ArrayBuffer(BLOCK);
    let done = 0;
    while (done < size) {
      const want = Math.min(BLOCK, size - done);
      const n = await fs.read(fd.fd, buf, { offset: done, length: want });
      if (n <= 0) throw new Error('读取 Steam 下载文件失败：' + from);
      if (md !== null) md.updateSync({ data: new Uint8Array(buf, 0, n) });
      done += n;
      if (onChunk) onChunk(done);
    }
    if (fs.statSync(from).size !== size) throw new Error('Steam 文件在校验时发生变化：' + from);
    if (md !== null) {
      const digest = hexOf(new Uint8Array(md.digestSync().data));
      if (digest !== expectedSha256) throw new Error('原版 CPK SHA-256 校验失败：' + from);
    }
  } finally {
    fs.closeSync(fd.fd);
  }
}

async function copyVerifiedFile(from: string, to: string, size: number,
  expectedSha256?: string, onChunk?: (done: number) => void): Promise<void> {
  const fd = fs.openSync(from, fs.OpenMode.READ_ONLY);
  const md = expectedSha256 ? cryptoFramework.createMd('SHA256') : null;
  const temp = to + '.part';
  ensureDir(parentOf(to));
  const out = fs.openSync(temp, fs.OpenMode.WRITE_ONLY | fs.OpenMode.CREATE | fs.OpenMode.TRUNC);
  try {
    const buf = new ArrayBuffer(BLOCK);
    let done = 0;
    while (done < size) {
      const want = Math.min(BLOCK, size - done);
      const n = await fs.read(fd.fd, buf, { offset: done, length: want });
      if (n <= 0) throw new Error('读取 Steam 下载文件失败：' + from);
      const chunk = new Uint8Array(buf, 0, n);
      if (md !== null) md.updateSync({ data: chunk });
      // [PAL4_OHOS 修复] chunk.buffer 是复用的 BLOCK 缓冲区，必须切片到实际读取长度 n；
      // 不传 offset，从当前文件指针顺序写（与 AssetImporter 已验证写法一致），
      // 避免 offset:0 被解释为绝对位置导致每块覆盖文件开头、最终只留下最后一块。
      const written = await fs.write(out.fd, chunk.buffer.slice(0, n));
      if (written !== n) throw new Error('写入暂存文件失败：' + temp +
        ' written=' + written + ' want=' + n);
      done += n;
      if (onChunk) onChunk(done);
    }
    if (fs.statSync(from).size !== size) throw new Error('Steam 文件在校验时发生变化：' + from);
    if (fs.statSync(temp).size !== size) throw new Error('Steam 暂存文件大小不符：' + temp +
      ' size=' + fs.statSync(temp).size + ' want=' + size);
    if (md !== null) {
      const digest = hexOf(new Uint8Array(md.digestSync().data));
      if (digest !== expectedSha256) throw new Error('原版 CPK SHA-256 校验失败：' + from);
    }
  } finally {
    fs.closeSync(fd.fd);
    fs.closeSync(out.fd);
  }
  fs.renameSync(temp, to);
}

function parentOf(path: string): string {
  const idx = path.lastIndexOf('/');
  return idx > 0 ? path.substring(0, idx) : path;
}

function parseCpks(text: string): Map<string, string> {
  const result = new Map<string, string>();
  for (const line of text.split('\n')) {
    if (line.length === 0) continue;
    const m = /^([0-9a-f]{64})  (gamedata\/[^\r\n]+\.cpk)$/.exec(line);
    assert(m !== null, 'Steam CPK 校验清单无效');
    const key = m![2].slice('gamedata/'.length).toLowerCase();
    assert(!result.has(key), 'Steam CPK 清单重复：' + key);
    result.set(key, m![1]);
  }
  assert(result.size === 85, 'Steam CPK 清单不完整');
  return result;
}

async function verifyInstalledSource(path: string, size: number, expectedSha1?: string,
  expectedSha256?: string): Promise<boolean> {
  if (!exists(path) || fileSize(path) !== size) return false;
  const md = cryptoFramework.createMd(expectedSha256 ? 'SHA256' : 'SHA1');
  const fd = fs.openSync(path, fs.OpenMode.READ_ONLY);
  try {
    const buf = new ArrayBuffer(BLOCK);
    let done = 0;
    while (done < size) {
      const n = await fs.read(fd.fd, buf, { offset: done, length: Math.min(BLOCK, size - done) });
      if (n <= 0) return false;
      md.updateSync({ data: new Uint8Array(buf, 0, n) });
      done += n;
    }
    const digest = hexOf(new Uint8Array(md.digestSync().data));
    return expectedSha256 ? digest === expectedSha256 : digest === expectedSha1;
  } finally {
    fs.closeSync(fd.fd);
  }
}

/** Installs verified Steam depot files and independent HD UI release into filesDir. */
export async function installSteamGames(options: SteamInstallOptions): Promise<SteamInstallResult> {
  const ctx: common.UIAbilityContext = options.ctx;
  const filesDir: string = options.filesDir;
  const stageRoot: string = options.stageRoot;
  const sources: Map<string, SteamFileEntry> = options.sources;
  const onProgress: InstallProgress = options.onProgress;
  const cpks = parseCpks(readRawFile(ctx, 'steam/cpks.txt'));
  const uiIndex: HdUiItem[] = parseUiIndex(readRawFile(ctx, 'steam/ui.tsv'));
  assert(sources.size > 0, 'Steam 资源清单为空');

  const stageDir = filesDir + '/' + STAGE_NAME;
  removeTree(stageDir);
  ensureDir(stageDir);
  let installedFiles = 0;
  let reusedFiles = 0;
  try {
    const selected: SourceItem[] = [];
    const seenCpks = new Set<string>();
    const uiSize = uiIndex.reduce((s: number, x: HdUiItem) => s + x.size, 0);
    let gameBytes = 0;
    for (const entry of sources.values()) {
      assert(entry.path.startsWith('gamedata/'), 'Steam 资源路径无效：' + entry.path);
      const staged = stageRoot + '/' + entry.path;
      const target = filesDir + '/' + entry.path;
      const isCpk = entry.path.toLowerCase().endsWith('.cpk');
      const cpkName = isCpk ? entry.path.slice('gamedata/'.length).toLowerCase() : '';
      const expectedSha256 = isCpk ? cpks.get(cpkName) : undefined;
      assert(!isCpk || expectedSha256 !== undefined, 'Steam CPK 不在原版清单中：' + entry.path);
      if (isCpk) {
        assert(!seenCpks.has(cpkName), 'Steam CPK 重复：' + entry.path);
        seenCpks.add(cpkName);
      }
      if (await verifyInstalledSource(target, entry.size, entry.sha1, expectedSha256)) {
        reusedFiles++;
        selected.push({ path: entry.path, from: target, size: entry.size, installed: true });
      } else {
        assert(exists(staged) && fileSize(staged) === entry.size,
          'Steam 下载文件缺失或大小不符：' + entry.path);
        selected.push({ path: entry.path, from: staged, size: entry.size, installed: false });
      }
      gameBytes += entry.size;
    }
    assert(seenCpks.size === cpks.size, 'Steam 下载缺少原版 CPK：' + (cpks.size - seenCpks.size) + ' 个');

    const totalWork = gameBytes + uiSize;
    let done = 0;
    let index = 0;
    // 阶段一：只读校验全部游戏资源（CPK 校验原版 SHA-256），零写入、零碎片。
    // 全部校验通过后才进入就位阶段，中途任何失败都不会移动下载缓存中的源文件。
    for (const item of selected) {
      if (!item.installed) {
        const expectedSha256 = cpks.get(item.path.slice('gamedata/'.length).toLowerCase());
        await verifySourceFile(item.from, item.size, expectedSha256, (chunkDone) => {
          if (chunkDone % (4 * BLOCK) === 0) {
            onProgress('install-game', done + chunkDone, totalWork,
              '正在校验游戏资源 ' + (index + 1) + ' / ' + selected.length);
          }
        });
        installedFiles++;
      }
      done += item.size;
      index++;
      if (index % 4 === 0 || index === selected.length) {
        onProgress('install-game', done, totalWork,
          '已校验游戏资源 ' + index + ' / ' + selected.length + '（复用 ' + reusedFiles + '）');
      }
    }
    // 高清 UI 不打包进 HAP：复用已校验资源，否则从 Gitee/GitHub 独立发布源下载并逐项校验
    const uiResult = await prepareHdUi(ctx, filesDir, stageDir, (uiDone: number, uiTotal: number) => {
      onProgress('install-ui', uiDone, uiTotal, '正在准备高清界面…');
    });

    // 阶段二：全部校验通过后一次性就位（同文件系统 renameSync，零数据拷贝）。
    // 不再复制 3.1GB 到 .steam-install-stage，避免多写一遍造成闪存碎片与场景加载卡顿。
    onProgress('publish', totalWork, totalWork, '正在就位游戏资源与高清界面…');
    let published = 0;
    for (const item of selected) {
      if (item.installed) continue;
      const target = filesDir + '/' + item.path;
      ensureDir(parentOf(target));
      if (exists(target)) removePath(target);
      fs.renameSync(item.from, target);
      published++;
      if (published % 64 === 0) await yieldToEventLoop();
    }
    if (!uiResult.installed) {
      const uiStage = stageDir + '/' + UI_PREFIX;
      for (const item of uiResult.items) {
        const target = filesDir + '/' + UI_PREFIX + item.name;
        ensureDir(parentOf(target));
        if (exists(target)) removePath(target);
        fs.renameSync(uiStage + item.name, target);
        published++;
        if (published % 128 === 0) await yieldToEventLoop();
      }
    }
    hilog.info(DOMAIN, TAG, 'publish complete files=%{public}d', published);
    // [PAL4_OHOS 防护] 落盘后轻量抽查所有 CPK 的 RST 魔数（0x1a545352 = "RST\x1a"），
    // 避免写入偏移/截断类问题把损坏资源标记为就绪，用户进游戏才闪退。
    for (const item of selected) {
      if (!item.path.toLowerCase().endsWith('.cpk')) continue;
      const probe = filesDir + '/' + item.path;
      const fd = fs.openSync(probe, fs.OpenMode.READ_ONLY);
      try {
        const head = new ArrayBuffer(4);
        if (fs.readSync(fd.fd, head) < 4 || new DataView(head).getUint32(0, true) !== 0x1a545352) {
          throw new Error('Steam CPK 魔数校验失败：' + probe);
        }
      } finally {
        fs.closeSync(fd.fd);
      }
    }
    writeReadyMarker(filesDir);
    onProgress('publish', selected.length + uiResult.items.length,
      selected.length + uiResult.items.length, '游戏资源已就位');
    hilog.info(DOMAIN, TAG, 'installed=%{public}d reused=%{public}d ui=%{public}d',
      installedFiles, reusedFiles, uiResult.items.length);
    return { savedSlots: 0, skippedSlots: 0, installedFiles, reusedFiles };
  } finally {
    removeTree(stageDir);
  }
}

export function writeReadyMarker(filesDir: string): void {
  ensureDir(filesDir);
  const fd = fs.openSync(filesDir + '/.pal4_data_ready',
    fs.OpenMode.WRITE_ONLY | fs.OpenMode.CREATE | fs.OpenMode.TRUNC);
  try {
    fs.writeSync(fd.fd, READY_VERSION);
  } finally {
    fs.closeSync(fd.fd);
  }
}

const SAVE_NAME: RegExp = /^([0-9]{1,4})\.(dat|png|bmp|jpg|jpeg)$/i;

/** Slot-wise read-only Steam Cloud save installation with optional overwrite. */
export async function installCloudSaves(filesDir: string, cloudRoot: string,
  overwrite: boolean, onProgress: InstallProgress): Promise<SteamInstallResult> {
  const cloudSaveDir = cloudRoot + '/save';
  assert(exists(cloudSaveDir), 'Steam 云存档目录不存在');
  const names = fs.listFileSync(cloudSaveDir).filter((n) => SAVE_NAME.test(n));
  const slots = new Set(names.filter((n) => n.toLowerCase().endsWith('.dat'))
    .map((n) => n.substring(0, n.lastIndexOf('.'))));
  assert(slots.size > 0, 'Steam 云存档中没有编号存档');
  const selected = names.filter((n) => slots.has(n.substring(0, n.lastIndexOf('.'))));
  const saveDir = filesDir + '/' + SAVE_PREFIX;
  ensureDir(saveDir);
  let savedSlots = 0;
  let skippedSlots = 0;
  for (let i = 0; i < selected.length; i++) {
    const name = selected[i];
    const from = cloudSaveDir + '/' + name;
    const target = saveDir + name;
    const size = fileSize(from);
    assert(size > 0 && size <= 64 * 1024 * 1024, 'Steam 云存档文件无效：' + name);
    if (!overwrite && exists(target)) {
      skippedSlots++;
      continue;
    }
    if (exists(target)) {
      const backup = saveDir + '.steam-backup-' + name;
      if (!exists(backup)) fs.copyFileSync(target, backup);
    }
    await copyVerifiedFile(from, target, size);
    savedSlots++;
    onProgress('install-saves', i + 1, selected.length, '已导入存档 ' + (i + 1) + ' / ' + selected.length);
  }
  return { savedSlots, skippedSlots, installedFiles: savedSlots, reusedFiles: skippedSlots };
}
