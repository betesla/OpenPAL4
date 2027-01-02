// Steam direct-download importer UI (HarmonyOS counterpart of Android SteamImportActivity/View).
import { common } from '@kit.AbilityKit';
import { router } from '@kit.ArkUI';
import { hilog } from '@kit.PerformanceAnalysisKit';
import qrcode from '../steam/qrcode.mjs';
import { SteamLoginStore } from '../steam/SteamLoginStore';
import { SteamLoginOptions } from '../steam/SteamAuth';
import { PHASE_AUTH, PHASE_DOWNLOAD, PHASE_INSTALL, SteamStats, SteamTransfer, SteamTransferEvents, SteamTransferRequest } from '../steam/SteamTransfer';

const DOMAIN: number = 0x0000;
const TAG: string = 'PAL4/SteamUI';
const BG: string = '#12151C';
const PANEL: string = '#1C222D';
const BORDER: string = '#344052';
const TEXT: string = '#EAF0F7';
const MUTED: string = '#98A6B8';
const ACCENT: string = '#4FA3E3';
const WARNING: string = '#F0A868';

@Entry
@Component
struct SteamImportPage {
  @State games: boolean = true;
  @State saves: boolean = true;
  @State overwrite: boolean = false;
  @State remember: boolean = true;
  @State account: string = '';
  @State username: string = '';
  @State password: string = '';
  @State savedAccount: string | null = null;
  @State note: string = '';
  @State space: string = '可用空间检测中…';
  @State screen: string = 'login'; // login | qr | guard | progress | result
  @State phase: number = PHASE_AUTH;
  @State message: string = '';
  @State percent: number = -1;
  @State stats: SteamStats | null = null;
  @State summary: string = '';
  @State qrUrl: string = '';
  @State guardEmail: boolean = false;
  @State guardRetry: boolean = false;
  @State guardInput: string = '';
  @State busy: boolean = false;
  @State finished: boolean = false;
  // [PAL4_OHOS 路线] 游戏内进入时只开放 Steam 云存档，隐藏游戏数据下载选项防止误点。
  private ingameOnly: boolean = false;
  private transfer: SteamTransfer = new SteamTransfer();
  private store: SteamLoginStore | null = null;
  private guardResolve: ((code: string) => void) | null = null;
  private ctx: CanvasRenderingContext2D = new CanvasRenderingContext2D();
  private qrReady: boolean = false;

  async aboutToAppear(): Promise<void> {
    const params = router.getParams() as Record<string, Object> | undefined;
    this.ingameOnly = params !== undefined && params['steamEntry'] === 'ingame';
    if (this.ingameOnly) {
      this.games = false;
      this.saves = true;
    }
    if (this.store === null) {
      this.store = new SteamLoginStore(getContext(this) as common.UIAbilityContext);
    }
    try {
      await this.store.load().then((cred) => {
        this.savedAccount = cred ? cred.account : null;
      });
    } catch (e) {
      this.savedAccount = null;
    }
    this.space = '应用沙箱';
  }

  aboutToDisappear(): void {
    this.transfer.cancel();
    if (this.guardResolve) {
      this.guardResolve('');
      this.guardResolve = null;
    }
  }

  onBackPress(): boolean {
    this.leave();
    return true;
  }

  private get help(): string {
    if (this.games) {
      return '首次下载约 3 GB，建议预留 7 GB。已安装的数据校验通过后跳过下载。' +
        (this.saves ? '\n跳过本机已有存档；仅选云存档时可覆盖。' : '');
    }
    if (this.saves && this.overwrite) {
      return '将覆盖本机同编号存档，先备份原档和预览图。不会修改云端存档。';
    }
    if (this.saves) return '只读取云端存档，默认跳过本机已有的同编号存档。';
    return '请至少选择一项。';
  }

  private start(useQr: boolean, saved: boolean): void {
    // [PAL4_OHOS 修复] 直接在方法内读取 @State，避免组件 getter 在回调上下文中丢失绑定
    // 导致 canStart 恒为 false、点击「登录并下载 / 扫码」无反应。
    const canStart: boolean = this.games || this.saves;
    hilog.info(DOMAIN, TAG, 'start called qr=%{public}d busy=%{public}d canStart=%{public}d user=%{public}d pass=%{public}d',
      useQr ? 1 : 0, this.busy ? 1 : 0, canStart ? 1 : 0, this.username.length, this.password.length);
    if (this.busy || !canStart) return;
    if (!useQr && !saved && (this.username.trim().length === 0 || this.password.length === 0)) {
      this.note = '请输入 Steam 登录名和密码。';
      return;
    }
    const options: SteamLoginOptions = {
      remember: this.remember || saved,
      username: useQr ? '' : this.username.trim(),
      password: useQr ? '' : this.password,
      useQr
    };
    this.password = '';
    this.note = '';
    this.busy = true;
    this.finished = false;
    this.screen = 'progress';
    this.phase = PHASE_AUTH;
    this.percent = -1;
    this.stats = null;
    this.message = '正在连接 Steam…';
    const ctx = getContext(this) as common.UIAbilityContext;
    const request: SteamTransferRequest = {
      games: this.games,
      saves: this.saves,
      overwriteSaves: !this.games && this.saves && this.overwrite
    };
    const events: SteamTransferEvents = new PageTransferEvents(
      (text: string) => {
        this.phase = PHASE_AUTH;
        this.message = text;
        this.percent = -1;
      },
      (url: string) => {
        const refreshed: boolean = this.qrUrl.length > 0 && this.qrUrl !== url;
        this.qrUrl = url;
        this.screen = 'qr';
        this.message = refreshed
          ? '二维码已刷新，请重新扫码并在 Steam 手机上确认登录。'
          : '请用 Steam 手机令牌扫码，核对设备 OpenPAL4 HarmonyOS 后确认。';
        // [PAL4_OHOS 修复] Canvas.onReady 只触发一次；Steam 下发 new_challenge_url 时
        // 必须立即重绘，否则用户仍在扫已失效的旧码，最终轮询 EResult=27 过期。
        if (refreshed && this.qrReady) this.drawQr();
      },
      (email: boolean, retry: boolean): Promise<string> => {
        this.guardEmail = email;
        this.guardRetry = retry;
        this.guardInput = '';
        this.screen = 'guard';
        return new Promise<string>((resolve) => { this.guardResolve = resolve; });
      },
      () => {
        this.note = ' 未能安全保存登录信息，下次请重新登录。';
      },
      (phase: number, text: string, percent: number, stats?: SteamStats) => {
        this.phase = phase;
        this.message = text;
        this.percent = percent;
        this.stats = stats ?? null;
        if (phase === PHASE_INSTALL) this.screen = 'progress';
      }
    );
    this.transfer.run(ctx, ctx.filesDir, request, options, events).then((result: string) => {
      this.summary = result + this.note;
      this.screen = 'result';
      this.finished = true;
      this.busy = false;
      if (this.games) AppStorage.setOrCreate('pal4.steam.restart', true);
    }).catch((e: Object) => {
      const reason = e instanceof Error ? e.message : String(e);
      // [PAL4_OHOS 诊断] 明文记录最终失败原因（界面文本会被系统脱敏，日志不会）。
      hilog.error(DOMAIN, TAG, 'transfer failed: %{public}s', reason.slice(0, 400));
      const failure = reason.includes('已取消')
        ? '已取消。'
        : (reason.includes('://') || !reason.length)
          ? 'Steam 操作未完成，请检查网络和账号后重试。'
          : reason.length > 210 ? reason.slice(0, 210) : reason;
      this.busy = false;
      this.note = failure;
      this.screen = 'login';
      if (this.store !== null) {
        this.store.load().then((cred) => { this.savedAccount = cred ? cred.account : null; });
      }
    });
  }

  private async forget(): Promise<void> {
    if (this.busy) return;
    this.busy = true;
    this.message = '正在清除本机登录信息…';
    this.screen = 'progress';
    try {
      if (this.store !== null) await this.store.remove();
      this.savedAccount = null;
      this.note = '';
      this.screen = 'login';
    } catch (_) {
      this.note = '无法清除本机登录信息，请重试。';
      this.screen = 'login';
    } finally {
      this.busy = false;
    }
  }

  private submitGuard(): void {
    const code = this.guardInput.trim().toUpperCase();
    if (code.length === 0 || !this.guardResolve) return;
    const resolve = this.guardResolve;
    this.guardResolve = null;
    this.guardInput = '';
    this.screen = 'progress';
    this.phase = PHASE_AUTH;
    this.message = '正在验证登录…';
    this.percent = -1;
    resolve(code);
  }

  // [PAL4_OHOS 路线] 游戏数据导入完成后返回启动器，由 Index.onPageShow 直接挂载渲染表面进游戏；
  // 仅同步云存档时不触发进入游戏流程，直接回到当前游戏。
  private enterGame(): void {
    if (this.games) AppStorage.setOrCreate('pal4.steam.restart', true);
    router.back();
  }

  private leave(): void {
    if (this.busy && this.phase === PHASE_INSTALL) return;
    if (this.busy) {
      this.transfer.cancel();
      if (this.guardResolve) {
        this.guardResolve('');
        this.guardResolve = null;
      }
      return;
    }
    router.back();
  }

  private drawQr(): void {
    if (!this.ctx || this.qrUrl.length === 0) return;
    try {
      const qr = qrcode(0, 'M');
      qr.addData(this.qrUrl);
      qr.make();
      const count = qr.getModuleCount();
      const margin = 8;
      const cell = (208 - margin * 2) / (count + 8);
      this.ctx.fillStyle = '#FFFFFF';
      this.ctx.fillRect(0, 0, 208, 208);
      this.ctx.fillStyle = '#000000';
      for (let r = 0; r < count; r++) {
        for (let c = 0; c < count; c++) {
          if (qr.isDark(r, c)) {
            this.ctx.fillRect(margin + 4 * cell + c * cell, margin + 4 * cell + r * cell,
              cell + 0.4, cell + 0.4);
          }
        }
      }
    } catch (e) {
      hilog.error(DOMAIN, TAG, 'qr render failed: %{public}s', String(e));
    }
  }

  @Builder
  private checkBox(label: string, checked: boolean, enabled: boolean, onChange: (v: boolean) => void) {
    Row() {
      Checkbox({ name: label })
        .select(checked)
        .enabled(enabled)
        .width(20)
        .height(20)
        .onChange((v: boolean) => onChange(v))
      Text(label)
        .fontSize(15)
        .fontColor(enabled ? TEXT : MUTED)
        .margin({ left: 8 })
    }
    .width('100%')
    .alignItems(VerticalAlign.Center)
    .padding({ top: 6, bottom: 6 })
  }

  @Builder
  private actionButton(label: string, primary: boolean, enabled: boolean, onClick: () => void) {
    Button(label)
      .fontSize(15)
      .fontColor(primary ? '#FFFFFF' : TEXT)
      .backgroundColor(primary ? ACCENT : PANEL)
      .border({ width: 1, color: primary ? ACCENT : BORDER })
      .borderRadius(10)
      .enabled(enabled)
      .opacity(enabled ? 1 : 0.45)
      .width('100%')
      .height(44)
      .margin({ top: 8 })
      .onClick(() => {
        hilog.info(DOMAIN, TAG, 'actionButton clicked: %{public}s', label);
        onClick();
      })
  }

  @Builder
  private progressBar() {
    Column() {
      Row() {
        ForEach(['登录验证', '校验与下载', '导入'], (step: string, idx: number) => {
          Text(step)
            .fontSize(13)
            .fontWeight(this.phase === idx ? FontWeight.Bold : FontWeight.Normal)
            .fontColor(this.phase === idx ? ACCENT : MUTED)
            .textAlign(TextAlign.Center)
            .layoutWeight(1)
            .padding({ top: 7, bottom: 7 })
            .borderRadius(6)
            .backgroundColor(this.phase === idx ? PANEL : Color.Transparent)
            .border({ width: this.phase === idx ? 1 : 0, color: ACCENT })
        })
      }
      .width('100%')
      .margin({ bottom: 16 })

      if (this.percent >= 0) {
        Text(this.percent + '%')
          .fontSize(34)
          .fontWeight(FontWeight.Bold)
          .fontColor(ACCENT)
          .margin({ bottom: 8 })
      }
      Text(this.message)
        .fontSize(15)
        .fontColor(TEXT)
        .textAlign(TextAlign.Center)
        .margin({ bottom: 12 })
      Progress({ value: this.percent < 0 ? 0 : this.percent, total: 100, type: ProgressType.Linear })
        .width('100%')
        .color(ACCENT)
        .margin({ bottom: 12 })
      if (this.stats !== null) {
        Row() {
          Column() {
            Text('已下载 / 总大小').fontSize(12).fontColor(MUTED)
            Text(formatSize(this.stats!.done) + ' / ' + formatSize(this.stats!.total))
              .fontSize(14).fontColor(TEXT).margin({ top: 2 })
          }
          .layoutWeight(1)
          Column() {
            Text('实时速度 / 剩余').fontSize(12).fontColor(MUTED).textAlign(TextAlign.End)
            Text(formatSize(this.stats!.bytesPerSecond) + '/s · ' + formatEta(this.stats!.secondsLeft))
              .fontSize(14).fontColor(TEXT).margin({ top: 2 })
          }
          .layoutWeight(1)
        }
        .width('100%')
        .margin({ bottom: 12 })
      }
      if (this.phase !== PHASE_INSTALL) {
        this.actionButton('取消操作', false, true, () => this.leave())
      } else {
        Text('校验与写入耗时较长，如后台保活未生效请保持应用在前台、屏幕常亮。')
          .fontSize(13).fontColor('#E8A33D').textAlign(TextAlign.Center)
      }
    }
    .width('100%')
  }

  build() {
    Row() {
      // Left pane: download request
      Column() {
        Text(this.ingameOnly ? 'Steam 云存档' : '从 Steam 下载')
          .fontSize(20)
          .fontWeight(FontWeight.Bold)
          .fontColor(TEXT)
          .margin({ bottom: 8 })
        if (!this.ingameOnly) {
          Text('下载到：应用沙箱  ·  ' + this.space)
            .fontSize(13)
            .fontColor(ACCENT)
            .margin({ bottom: 14 })
          this.checkBox('游戏数据', this.games, !this.busy && !this.finished, (v: boolean) => {
            this.games = v;
            if (!v && !this.saves) this.saves = true;
          })
          this.checkBox('Steam 云存档', this.saves, !this.busy && !this.finished, (v: boolean) => {
            this.saves = v;
            if (!v && !this.games) this.games = true;
          })
        } else {
          this.checkBox('Steam 云存档', this.saves, false, () => {})
        }
        if (!this.games && this.saves) {
          this.checkBox('覆盖本机同编号存档（先备份）', this.overwrite,
            !this.busy && !this.finished, (v: boolean) => { this.overwrite = v; })
        }
        Text(this.help)
          .fontSize(13)
          .fontColor(MUTED)
          .lineHeight(20)
          .margin({ top: 12, bottom: 16 })
        this.actionButton('返回启动器', false, !this.busy, () => this.leave())
      }
      .width('44%')
      .height('100%')
      .padding(16)
      .justifyContent(FlexAlign.Start)

      // Right pane: phase-dependent content
      Column() {
        if (this.screen === 'login') {
          this.loginPane()
        } else if (this.screen === 'qr') {
          Text('扫码登录').fontSize(20).fontWeight(FontWeight.Bold).fontColor(TEXT).margin({ bottom: 10 })
          Canvas(this.ctx)
            .width(208)
            .height(208)
            .backgroundColor('#FFFFFF')
            .borderRadius(8)
            .onReady(() => {
              this.qrReady = true;
              this.drawQr();
            })
          Text(this.message)
            .fontSize(13)
            .fontColor(MUTED)
            .textAlign(TextAlign.Center)
            .margin({ top: 10 })
          this.actionButton('取消操作', false, true, () => this.leave())
        } else if (this.screen === 'guard') {
          Text(this.guardEmail ? 'Steam 邮箱验证码' : 'Steam 手机令牌')
            .fontSize(20).fontWeight(FontWeight.Bold).fontColor(TEXT).margin({ bottom: 10 })
          Text(this.guardRetry ? '验证码不正确，请重新输入。'
            : (this.guardEmail ? '请输入 Steam 发到邮箱的验证码。' : '请输入 Steam 手机应用中的验证码。'))
            .fontSize(14).fontColor(this.guardRetry ? WARNING : MUTED).margin({ bottom: 14 })
          TextInput({ placeholder: '验证码', text: this.guardInput })
            .type(InputType.Password)
            .fontSize(15)
            .fontColor(TEXT)
            .backgroundColor(BG)
            .border({ width: 1, color: BORDER })
            .borderRadius(8)
            .height(44)
            .onChange((v: string) => { this.guardInput = v; })
            .onSubmit(() => this.submitGuard())
          this.actionButton('确认登录', true, true, () => this.submitGuard())
          this.actionButton('取消操作', false, true, () => this.leave())
        } else if (this.screen === 'progress') {
          this.progressBar()
        } else {
          Text('已完成  ·  100%')
            .fontSize(21).fontWeight(FontWeight.Bold).fontColor(ACCENT).margin({ bottom: 14 })
          Text(this.summary)
            .fontSize(15).fontColor(TEXT).lineHeight(22).margin({ bottom: 22 })
          // [PAL4_OHOS 路线] 安装完成后一键直接进入游戏，无需手动关闭并重开应用。
          this.actionButton('进入游戏', true, true, () => this.enterGame())
        }
      }
      .layoutWeight(1)
      .height('100%')
      .padding(16)
      .backgroundColor(PANEL)
      .border({ width: 1, color: BORDER })
      .borderRadius(14)
      .justifyContent(FlexAlign.Center)
    }
    .width('100%')
    .height('100%')
    .padding({ left: 12, right: 12, top: 10, bottom: 10 })
    .backgroundColor(BG)
    .expandSafeArea([SafeAreaType.SYSTEM], [SafeAreaEdge.TOP, SafeAreaEdge.BOTTOM])
  }

  @Builder
  private loginPane() {
    Column() {
      if (this.savedAccount !== null) {
        Text('使用已记住的账号')
          .fontSize(20).fontWeight(FontWeight.Bold).fontColor(TEXT).margin({ bottom: 10 })
        if (this.note.length > 0) {
          Text(this.note).fontSize(13).fontColor(WARNING).margin({ bottom: 8 })
        }
        Text(this.savedAccount!.slice(0, 2) + '••••')
          .fontSize(20).fontWeight(FontWeight.Bold).fontColor(ACCENT).margin({ top: 10 })
        Text('只在本机使用已保存的登录凭据。若 Steam 要求验证，请重新登录。')
          .fontSize(14).fontColor(MUTED).margin({ top: 8, bottom: 14 })
        this.actionButton('继续下载', true, true, () => this.start(false, true))
        this.actionButton('忘记账号', false, true, () => this.forget())
      } else {
      Text('登录自己的 Steam 账号')
        .fontSize(20).fontWeight(FontWeight.Bold).fontColor(TEXT).margin({ bottom: 8 })
      if (this.note.length > 0) {
        Text(this.note).fontSize(13).fontColor(WARNING).margin({ bottom: 8 })
      }
      TextInput({ placeholder: 'Steam 登录名（非昵称）', text: this.username })
        .fontSize(15).fontColor(TEXT).backgroundColor(BG)
        .border({ width: 1, color: BORDER }).borderRadius(8).height(44)
        .onChange((v: string) => { this.username = v; })
      TextInput({ placeholder: '密码', text: this.password })
        .type(InputType.Password)
        .fontSize(15).fontColor(TEXT).backgroundColor(BG)
        .border({ width: 1, color: BORDER }).borderRadius(8).height(44)
        .margin({ top: 8 })
        .onChange((v: string) => { this.password = v; })
        .onSubmit(() => this.start(false, false))
      this.checkBox('记住登录（免输密码）', this.remember, true, (v: boolean) => { this.remember = v; })
      this.actionButton('登录并下载', true, true, () => this.start(false, false))
      this.actionButton('Steam 手机扫码登录（推荐，无需等邮件）', false, true, () => this.start(true, false))
      Text('非官方客户端。记住登录仅在应用沙盒保存刷新令牌，不存密码；若邮箱验证码限流，请改用扫码登录。')
        .fontSize(12).fontColor(MUTED).margin({ top: 10 })
      }
    }
    .width('100%')
  }
}


class PageTransferEvents implements SteamTransferEvents {
  private onStatus: (text: string) => void;
  private onQr: (url: string) => void;
  private onGuard: (email: boolean, retry: boolean) => Promise<string>;
  private onRememberFailed: () => void;
  private onProgress: (phase: number, text: string, percent: number, stats?: SteamStats) => void;

  constructor(
    onStatus: (text: string) => void,
    onQr: (url: string) => void,
    onGuard: (email: boolean, retry: boolean) => Promise<string>,
    onRememberFailed: () => void,
    onProgress: (phase: number, text: string, percent: number, stats?: SteamStats) => void
  ) {
    this.onStatus = onStatus;
    this.onQr = onQr;
    this.onGuard = onGuard;
    this.onRememberFailed = onRememberFailed;
    this.onProgress = onProgress;
  }

  status(message: string): void { this.onStatus(message); }
  qr(url: string): void { this.onQr(url); }
  guardCode(email: boolean, retry: boolean): Promise<string> { return this.onGuard(email, retry); }
  rememberFailed(): void { this.onRememberFailed(); }
  progress(phase: number, text: string, percent: number, stats?: SteamStats): void {
    this.onProgress(phase, text, percent, stats);
  }
}

function formatSize(bytes: number): string {
  if (bytes < 1024) return bytes + ' B';
  if (bytes < 1024 * 1024) return (bytes / 1024).toFixed(1) + ' KB';
  if (bytes < 1024 * 1024 * 1024) return (bytes / (1024 * 1024)).toFixed(1) + ' MB';
  return (bytes / (1024 * 1024 * 1024)).toFixed(2) + ' GB';
}

function formatEta(seconds: number): string {
  if (seconds <= 0 || !Number.isFinite(seconds)) return '计算中…';
  const m = Math.floor(seconds / 60);
  const s = Math.floor(seconds % 60);
  return m > 0 ? (m + '分' + s + '秒') : (s + '秒');
}
