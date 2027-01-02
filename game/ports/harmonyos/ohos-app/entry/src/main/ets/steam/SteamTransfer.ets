// End-to-end Steam direct download orchestration: CM connect, authentication,
// depot/cloud transfer, verified installation and resumable scratch cleanup.
import { common } from '@kit.AbilityKit';
import { fileIo as fs } from '@kit.CoreFileKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import { DEFAULT_CM_HOST, SteamCmClient } from './SteamCm';
import { SteamAuth, SteamAuthPrompts, SteamLoginOptions } from './SteamAuth';
import { SteamDownloadProgress, SteamDepotPlan, downloadDepotFiles, fetchDepotPlan } from './SteamDepot';
import { downloadCloudSaves } from './SteamCloud';
import { ensureDir, exists, removePath } from './SteamFiles';
import { SteamBackground } from './SteamBackground';
import { utf8Decode } from './SteamProto';
import { installCloudSaves, installSteamGames, InstallProgress } from './SteamInstaller';

const DOMAIN: number = 0x0000;
const TAG: string = 'PAL4/SteamTransfer';
const STAGE: string = '.openpal4-steam-681820';
const CM_HOSTS: string[] = [
  DEFAULT_CM_HOST,
  'cmp1-hkg1.steamserver.net:27024',
  'cm0-sea1.steamserver.net:443',
  'cmp2-fra1.steamserver.net:443',
  'cm0-usa1.steamserver.net:443'
];

export interface SteamTransferRequest {
  games: boolean;
  saves: boolean;
  overwriteSaves: boolean;
}

export interface SteamStats {
  done: number;
  total: number;
  bytesPerSecond: number;
  secondsLeft: number;
}

export interface SteamTransferEvents {
  status(message: string): void;
  qr(url: string): void;
  guardCode(email: boolean, retry: boolean): Promise<string>;
  rememberFailed(): void;
  progress(phase: number, message: string, percent: number, stats?: SteamStats): void;
}

export const PHASE_AUTH: number = 0;
export const PHASE_DOWNLOAD: number = 1;
export const PHASE_INSTALL: number = 2;

function cleanDir(path: string): boolean {
  if (!exists(path)) return true;
  let items: string[];
  try {
    items = fs.listFileSync(path);
  } catch (_) {
    return false;
  }
  for (const name of items) {
    const child = path + '/' + name;
    try {
      if (fs.statSync(child).isDirectory()) {
        if (!cleanDir(child)) return false;
      } else {
        removePath(child);
      }
    } catch (_) {
      return false;
    }
  }
  try {
    fs.rmdirSync(path);
  } catch (_) {
    return false;
  }
  return true;
}

class TransferPrompts implements SteamAuthPrompts {
  private events: SteamTransferEvents;
  private transfer: SteamTransfer;
  constructor(events: SteamTransferEvents, transfer: SteamTransfer) {
    this.events = events;
    this.transfer = transfer;
  }
  qr(url: string): void {
    this.events.qr(url);
  }
  status(message: string): void {
    this.events.status(message);
  }
  rememberFailed(): void {
    this.events.rememberFailed();
  }
  guardCode(type: number, retry: boolean): Promise<string> {
    return new Promise<string>((resolve, reject) => {
      if (this.transfer.isCancelled()) {
        reject(new Error('已取消'));
        return;
      }
      this.transfer.setCancelGuard(reject);
      this.events.guardCode(type === 2, retry).then((code: string) => {
        this.transfer.setCancelGuard(null);
        if (!this.transfer.isCancelled()) resolve(code);
        else reject(new Error('已取消'));
      }, (error: Object) => {
        this.transfer.setCancelGuard(null);
        reject(error instanceof Error ? error : new Error(String(error)));
      });
    });
  }
}

class TransferDownloadProgress implements SteamDownloadProgress {
  private events: SteamTransferEvents;
  private bg: SteamBackground;
  private lastDone: number = 0;
  private lastMs: number = Date.now();
  private smoothBps: number = 0;
  constructor(events: SteamTransferEvents, bg: SteamBackground) {
    this.events = events;
    this.bg = bg;
  }
  status(text: string): void {
    this.events.status(text);
    this.bg.update(text, 0);
  }
  downloaded(done: number, total: number, _network: number): void {
    const now = Date.now();
    const dt = (now - this.lastMs) / 1000;
    if (dt >= 0.25) {
      const instant = Math.max(0, (done - this.lastDone) / dt);
      this.smoothBps = this.smoothBps === 0 ? instant : this.smoothBps * 0.6 + instant * 0.4;
      this.lastDone = done;
      this.lastMs = now;
    }
    const percent = total > 0 ? Math.min(99, Math.floor(done * 100 / total)) : 0;
    const stats: SteamStats = {
      done,
      total,
      bytesPerSecond: Math.round(this.smoothBps),
      secondsLeft: this.smoothBps > 0 && total > done ? (total - done) / this.smoothBps : 0
    };
    this.events.progress(PHASE_DOWNLOAD, '正在下载 Steam 资源…', percent, stats);
    this.bg.update('已下载 ' + formatSize(done) + ' / ' + formatSize(total) + ' · ' + percent + '%', percent);
  }
}

function formatSize(bytes: number): string {
  if (bytes < 1024) return bytes + ' B';
  if (bytes < 1024 * 1024) return (bytes / 1024).toFixed(1) + ' KB';
  if (bytes < 1024 * 1024 * 1024) return (bytes / (1024 * 1024)).toFixed(1) + ' MB';
  return (bytes / (1024 * 1024 * 1024)).toFixed(2) + ' GB';
}

export class SteamTransfer {
  private cm: SteamCmClient | null = null;
  private cancelGuard: ((error: Error) => void) | null = null;
  private cancelled: boolean = false;

  cancel(): void {
    this.cancelled = true;
    if (this.cancelGuard) this.cancelGuard(new Error('已取消'));
    if (this.cm) this.cm.close();
  }

  isCancelled(): boolean {
    return this.cancelled;
  }

  setCancelGuard(guard: ((error: Error) => void) | null): void {
    this.cancelGuard = guard;
  }

  async run(ctx: common.UIAbilityContext, filesDir: string, request: SteamTransferRequest,
    options: SteamLoginOptions, events: SteamTransferEvents): Promise<string> {
    // [PAL4_OHOS 修复] 取消后同一页面会复用本实例再次发起登录（如改用扫码），
    // 必须在每次 run 开始时复位一次性取消标志，否则 connect() 会跳过全部 CM 节点，
    // 直接抛出默认错误「无法连接 Steam CM」，且连 connecting 日志都不会出现。
    this.cancelled = false;
    this.cancelGuard = null;
    if (!request.games && !request.saves) throw new Error('请至少选择一项下载内容');
    const base = filesDir + '/' + STAGE;
    const stageRoot = base + '/gamedata';
    const cloudRoot = base + '/cloud';
    const summary: string[] = [];
    let cloudError: string | null = null;
    let gamesInstalled = false;
    const bg: SteamBackground = new SteamBackground(ctx);

    events.progress(PHASE_AUTH, '正在连接 Steam…', -1);
    // 登录验证阶段无大流量传输，用短时任务保活并显示阶段通知。
    await bg.beginPhase('仙剑四 Steam 资源导入', '正在连接 Steam 资源服务…', 0);
    let cm: SteamCmClient;
    try {
      cm = await this.connect();
    } catch (e) {
      await bg.endPhase();
      throw e instanceof Error ? e : new Error(String(e));
    }
    this.cm = cm;
    const prompts: SteamAuthPrompts = new TransferPrompts(events, this);
    const auth = new SteamAuth(cm, ctx);
    const progress: SteamDownloadProgress = new TransferDownloadProgress(events, bg);

    try {
      await auth.login(options, prompts);
      if (this.cancelled) throw new Error('已取消');
      // 登录阶段结束（释放短时任务与登录通知），再启动覆盖下载阶段的 DATA_TRANSFER 长时保活与实况窗进度通知。
      await bg.endPhase();
      await bg.start();

      let plan: SteamDepotPlan | null = null;
      if (request.games) {
        const cpks = readCpkAllowlist(ctx);
        const installedRoot = filesDir + '/gamedata';
        plan = await fetchDepotPlan(cm, cpks, progress);
        events.progress(PHASE_DOWNLOAD, '正在校验已安装资源…', 0);
        ensureDir(stageRoot);
        hilog.info(DOMAIN, TAG, 'stageRoot ready=%{public}d path=%{public}s',
          exists(stageRoot) ? 1 : 0, stageRoot);
        await downloadDepotFiles(plan, stageRoot, progress, {
          installedRoot, expectedCpk: cpks
        });
        summary.push('游戏资源已下载并校验。');
      }
      if (request.saves) {
        cleanDir(cloudRoot);
        ensureDir(cloudRoot);
        try {
          const count = await downloadCloudSaves(cm, cloudRoot, progress);
          summary.push('已获取 ' + count + ' 个云存档文件。');
        } catch (e) {
          if (!request.games) throw new Error(String(e));
          cloudError = '云存档下载未完成，请单独重试。';
          hilog.warn(DOMAIN, TAG, 'cloud download skipped: %{public}s', String(e));
        }
      }
      if (this.cancelled) throw new Error('已取消');
      // 切换到安装阶段：释放下载用的 DATA_TRANSFER 长时任务，本地解压/校验改用短时任务 +「请保持前台」提示。
      cm.close();
      this.cm = null;
      await bg.beginInstallPhase('仙剑四 Steam 资源安装', '正在安装 Steam 资源…', 0);

      const installProgress: InstallProgress = (phase: string, done: number,
        total: number, detail: string) => {
        const percent = total > 0 ? Math.min(99, Math.floor(done * 100 / total)) : -1;
        const lost: boolean = bg.isSuspendLost();
        const text: string = lost ? '后台保活已失效，请保持应用前台：' + detail : detail;
        events.progress(PHASE_INSTALL, text, percent);
        bg.updatePhase(text, percent < 0 ? 0 : percent, percent < 0 || lost);
      };
      if (request.games && plan) {
        const result = await installSteamGames({
          ctx, filesDir, stageRoot, sources: plan.files, onProgress: installProgress
        });
        gamesInstalled = true;
        summary.push('游戏资源已安装（新增 ' + result.installedFiles +
          '，复用 ' + result.reusedFiles + '）。');
      }
      if (request.saves && cloudError === null) {
        try {
          const result = await installCloudSaves(filesDir, cloudRoot,
            request.overwriteSaves, installProgress);
          summary.push('已导入 ' + result.savedSlots + ' 个存档，跳过 ' + result.skippedSlots + ' 个槽位。');
        } catch (e) {
          if (!request.games) throw new Error(String(e));
          cloudError = '云存档导入未完成，请单独重试。';
        }
      }
      if (cloudError !== null) summary.push(cloudError);
      events.progress(PHASE_INSTALL, '已完成', 100);
      await bg.endPhase();
      return summary.join(' ');
    } finally {
      await bg.stop();
      this.cm = null;
      this.cancelGuard = null;
      if (cm.isConnected()) cm.close();
      cleanDir(cloudRoot);
      // [PAL4_OHOS 修复] 安装完成后保留 stageRoot 下载缓存（约 1.3GB），
      // 避免校验或安装阶段异常时被迫重新从 Steam CDN 下载全部 7361 个文件。
      try { if (exists(base) && fs.listFileSync(base).length === 0) removePath(base); } catch (_) {}
    }
  }

  private async connect(): Promise<SteamCmClient> {
    let lastError: Error = new Error('无法连接 Steam CM');
    const seen = new Set<string>();
    const failures: string[] = [];
    for (const host of CM_HOSTS) {
      if (seen.has(host)) continue;
      if (this.cancelled) throw new Error('已取消');
      seen.add(host);
      const cm = new SteamCmClient();
      try {
        await cm.connect(host);
        return cm;
      } catch (e) {
        lastError = e instanceof Error ? e : new Error(String(e));
        failures.push(host + ':' + lastError.message);
        hilog.warn(DOMAIN, TAG, 'CM connect failed host=%{public}s err=%{public}s',
          host, lastError.message);
        cm.close();
      }
    }
    hilog.error(DOMAIN, TAG, 'all CM hosts failed: %{public}s', failures.join(' | '));
    throw lastError;
  }
}

function readCpkAllowlist(ctx: common.UIAbilityContext): Map<string, string> {
  const text = utf8Decode(ctx.resourceManager.getRawFileContentSync('steam/cpks.txt'));
  const result = new Map<string, string>();
  for (const line of text.split('\n')) {
    if (line.length === 0) continue;
    const m = /^([0-9a-f]{64})  (gamedata\/[^\r\n]+\.cpk)$/.exec(line);
    if (!m) throw new Error('Steam CPK 校验清单无效');
    const sha: string = m[1];
    const path: string = m[2];
    result.set(path.slice('gamedata/'.length).toLowerCase(), sha);
  }
  if (result.size !== 85) throw new Error('Steam CPK 清单不完整');
  return result;
}
