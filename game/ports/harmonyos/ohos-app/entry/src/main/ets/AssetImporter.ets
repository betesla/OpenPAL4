import { fileIo as fs, picker } from '@kit.CoreFileKit';
import { zlib } from '@kit.BasicServicesKit';
import { hilog } from '@kit.PerformanceAnalysisKit';

const DOMAIN = 0x0000;
const TAG = 'PAL4/Assets';

export interface AssetImportConfig {
  version: string;
  marker: string;
  probe: string;
  uiProbe: string;
  tempZip: string;
}

export type ImportProgress = (phase: string, percent: number) => void;

export const PAL4_DATA_CONFIG: AssetImportConfig = {
  version: 'pal4data-v1',
  marker: '.pal4_data_ready',
  // 包内条目全为小写；鸿蒙沙箱文件系统区分大小写，必须精确匹配
  probe: 'gamedata/palactor.cpk',
  uiProbe: 'mods/openpal4/gamedatas/ui/sprites.txt',
  tempZip: '.pal4_import.zip'
};

/**
 * 导入项目标准 PAL4.pal4data（本质是 ZIP64/STORED + manifest.tsv）。
 * 大体积游戏资源不进 HAP，首次启动由用户选择包并解压到应用沙箱 filesDir；
 * .so 库必须随 HAP 的 libs/arm64-v8a 加载，严禁放进资源包。
 */
export class AssetImporter {
  private config: AssetImportConfig;
  private filesDir: string;

  constructor(filesDir: string, config: AssetImportConfig = PAL4_DATA_CONFIG) {
    this.filesDir = filesDir;
    this.config = config;
  }

  isImported(): boolean {
    const markerPath = this.filesDir + '/' + this.config.marker;
    const probePath = this.filesDir + '/' + this.config.probe;
    const uiProbePath = this.filesDir + '/' + this.config.uiProbe;
    if (!fs.accessSync(probePath) || !fs.accessSync(uiProbePath) || !fs.accessSync(markerPath)) return false;
    try {
      const fd = fs.openSync(markerPath, fs.OpenMode.READ_ONLY);
      const buf = new ArrayBuffer(128);
      const len = fs.readSync(fd.fd, buf);
      fs.closeSync(fd.fd);
      const bytes = new Uint8Array(buf, 0, len);
      let text = '';
      for (let i = 0; i < bytes.length; i++) text += String.fromCharCode(bytes[i]);
      return text.trim() === this.config.version;
    } catch (e) {
      return false;
    }
  }

  async importFromPicker(onProgress?: ImportProgress): Promise<void> {
    const docPicker = new picker.DocumentViewPicker();
    // 不设置 fileSuffixFilters：默认显示全部文档，避免 .pal4data 大小写差异、
    // 传输时被追加 .1/.download 或去掉后缀导致文件在选择器中不可见。
    // 合法性由 importFromUri 中的 ZIP 魔数校验保证。
    const result = await docPicker.select({});
    if (!result || result.length === 0) {
      hilog.info(DOMAIN, TAG, '%{public}s', 'asset import cancelled');
      return;
    }
    await this.importFromUri(result[0], onProgress);
  }

  async importFromUri(srcUri: string, onProgress?: ImportProgress): Promise<void> {
    // 校验 ZIP 魔数 PK\x03\x04，不依赖文件后缀；同时取文件总大小用于进度计算
    let fileSize = 0;
    const headFd = fs.openSync(srcUri, fs.OpenMode.READ_ONLY);
    const head = new ArrayBuffer(4);
    let headLen = 0;
    try {
      headLen = fs.readSync(headFd.fd, head);
      fileSize = fs.statSync(srcUri).size;
    } finally {
      fs.closeSync(headFd.fd);
    }
    const magic = new Uint8Array(head);
    if (headLen < 4 || magic[0] !== 0x50 || magic[1] !== 0x4b ||
        magic[2] !== 0x03 || magic[3] !== 0x04) {
      throw new Error('Not a ZIP/PAL4 data pack (missing PK header)');
    }

    if (onProgress) onProgress('copy', 0);
    const zipPath = this.filesDir + '/' + this.config.tempZip;
    if (fs.accessSync(zipPath)) {
      try { fs.unlinkSync(zipPath); } catch (e) { /* ignore */ }
    }

    const srcFd = fs.openSync(srcUri, fs.OpenMode.READ_ONLY);
    const dstFd = fs.openSync(zipPath, fs.OpenMode.CREATE | fs.OpenMode.WRITE_ONLY | fs.OpenMode.TRUNC);
    try {
      // 必须用异步 fs.read/fs.write：同步循环会阻塞 UI 主线程超过 6 秒，
      // 触发 XCollie / THREAD_BLOCK_6S 导致进程被系统杀掉。
      const CHUNK = 1024 * 1024;
      const buf = new ArrayBuffer(CHUNK);
      let total = 0;
      let lastReport = 0;
      while (true) {
        const n = await fs.read(srcFd.fd, buf);
        if (n <= 0) break;
        await fs.write(dstFd.fd, buf.slice(0, n));
        total += n;
        if (onProgress && (total - lastReport >= 16 * 1024 * 1024 || total >= fileSize)) {
          lastReport = total;
          const percent = fileSize > 0 ? Math.min(99, Math.floor(total * 100 / fileSize)) : 0;
          onProgress('copy', percent);
        }
      }
      hilog.info(DOMAIN, TAG, 'copied %{public}d bytes to sandbox', total);
    } finally {
      fs.closeSync(srcFd.fd);
      fs.closeSync(dstFd.fd);
    }

    hilog.info(DOMAIN, TAG, 'decompressing to %{public}s', this.filesDir);
    if (onProgress) onProgress('decompress', 99);
    await zlib.decompressFile(zipPath, this.filesDir);
    try { fs.unlinkSync(zipPath); } catch (e) { /* ignore */ }

    const probePath = this.filesDir + '/' + this.config.probe;
    const uiProbePath = this.filesDir + '/' + this.config.uiProbe;
    if (!fs.accessSync(probePath)) {
      throw new Error('Invalid PAL4 data pack: missing ' + this.config.probe);
    }
    if (!fs.accessSync(uiProbePath)) {
      throw new Error('Missing HD UI. Please select PAL4.pal4data (not gamedata.zip)');
    }
    const fd = fs.openSync(markerPath(this.filesDir, this.config.marker),
      fs.OpenMode.CREATE | fs.OpenMode.WRITE_ONLY | fs.OpenMode.TRUNC);
    fs.writeSync(fd.fd, this.config.version);
    fs.closeSync(fd.fd);
    hilog.info(DOMAIN, TAG, '%{public}s', 'PAL4 data pack imported and verified');
  }
}

function markerPath(filesDir: string, marker: string): string {
  return filesDir + '/' + marker;
}
