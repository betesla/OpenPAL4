import { hilog } from '@kit.PerformanceAnalysisKit';
import { common } from '@kit.AbilityKit';
import { fileIo as fs } from '@kit.CoreFileKit';
import { router, window, display } from '@kit.ArkUI';
import { KeyCode, inputDevice } from '@kit.InputKit';
import { AssetImporter, PAL4_DATA_CONFIG } from '../AssetImporter';
import { VirtualPad, CombatPad } from '../components/VirtualPad';
import { SettingsMenu } from '../components/SettingsMenu';
import { SaveManagerView } from '../components/SaveManagerView';
import { PadGroup, PadKeyConfig, PadSettingsService, DisplayOverride } from '../services/PadSettingsService';
import {
  applyWindowFullscreen, waitWindowSizeStable, readSavedFullscreen,
  hasManualFullscreen, watchPcMode, unwatchPcMode
} from '../services/FullscreenService';
import { registerFeedbackBridge } from '../components/FeedbackBridge';
import { InputLogService } from '../services/InputLogService';
import pal4Input from 'libpal4input.so';

const DOMAIN = 0x0000;
const TAG = 'PAL4/UI';
const SDLK_ESCAPE = 27;
const SDLK_RETURN = 13;
const SDLK_SPACE = 32;
const SDLK_W = 119;
const SDLK_A = 97;
const SDLK_S = 115;
const SDLK_D = 100;
const SDLK_RIGHT: number = 0x4000004f;
const SDLK_LEFT: number = 0x40000050;
const SDLK_DOWN: number = 0x40000051;
const SDLK_UP: number = 0x40000052;
const SDLK_F11: number = 0x40000044;

// 鸿蒙端无物理键盘：先在「问题反馈」面板点选昵称或评论输入框，
// 再用此对话框输入文字并注入 SDL_TEXTINPUT。
@CustomDialog
struct FeedbackTextDialog {
  controller: CustomDialogController;
  @State text: string = '';
  onConfirm: (value: string) => void = () => {};

  build() {
    Column() {
      Text('填写反馈说明')
        .fontSize(18)
        .fontWeight(FontWeight.Bold)
        .fontColor('#1A1A1A')
        .margin({ bottom: 6 })
      Text('请先点选反馈面板中的昵称或评论框，再写入文字')
        .fontSize(12)
        .fontColor('#666666')
        .margin({ bottom: 12 })
      TextArea({ placeholder: '请输入评论或昵称', text: this.text })
        .width('100%')
        .height(140)
        .fontSize(15)
        .onChange((value: string) => { this.text = value; })
      Row() {
        Button('取消')
          .onClick(() => { this.controller.close(); })
        Button('写入')
          .onClick(() => {
            if (this.text.length > 0) this.onConfirm(this.text);
            this.controller.close();
          })
      }
      .width('100%')
      .justifyContent(FlexAlign.SpaceEvenly)
      .margin({ top: 16 })
    }
    .padding(20)
    .width('100%')
  }
}

interface ShaderWarmupStatus {
  done?: boolean;
  step?: number;
  total?: number;
  phase?: string;
}

/**
 * 首次启动引导导入 PAL4.pal4data；导入完成后挂载 XComponent，
 * 由 SDL3 OHOS 后端 dlopen("libmain.so") 并调用 SDL_main()。
 */
@Entry
@Component
struct Index {
  @State imported: boolean = false;
  @State status: string = '正在检查游戏资源...';
  @State errorText: string = '';
  @State busy: boolean = false;
  @State progress: number = 0;
  @State phaseText: string = '';
  @State feedbackOpen: boolean = false;
  @State menuOpen: boolean = false;
  @State movieOpen: boolean = false;
  // [PAL4_OHOS 路线] Steam 直下安装完成后需重启应用才能重新探测资源。
  @State steamRestart: boolean = false;
  @State combatOpen: boolean = false;
  @State dialogOpen: boolean = false;
  // [PAL4_OHOS 路线] fastForwardOpen 表示「对话加速」；游戏加速档位独立放在齿轮页。
  @State fastForwardOpen: boolean = false;
  @State gameSpeed: number = 1;
  @State autoAdvanceOpen: boolean = false;
  @State keyboardAttached: boolean = false;
  @State padKeys: PadKeyConfig[] = [];
  @State padVisible: boolean = true;
  @State settingsOpen: boolean = false;
  @State editingKeys: boolean = false;
  @State saveManagerOpen: boolean = false;
  @State isFullscreen: boolean = true;
  // 着色器/管线预热进度：-1 表示不显示；0..100 显示启动提示条。
  @State warmupPercent: number = -1;
  // 首次导入资源后的全量预编译进度：-1 表示不显示；0..100 显示全屏遮罩。
  @State fullWarmupPercent: number = -1;
  // [PAL4_OHOS 诊断] 临时沙盒清理面板：用于复测首次安装的播片跳过与全量预编译。
  @State diagOpen: boolean = false;
  @State diagMode: number = 0; // 0=选择；1=确认清空预热缓存；2=确认清空全部沙盒
  @State diagLogStatus: string = '';
  private padSettings: PadSettingsService = PadSettingsService.Instance();
  private appWindow: window.Window | null = null;
  private fullscreenReady: boolean = false;
  private screenW: number = 0;
  private screenH: number = 0;
  private padResizeTimer: number = -1;
  private layoutSyncing: boolean = false;
  private pcWatchContext: common.UIAbilityContext | null = null;
  private windowSizeCallback: () => void = (): void => { this.schedulePadResizeSync(); };
  private importer: AssetImporter | null = null;
  // [PAL4_OHOS 路线] 记录本进程是否已挂载过 SDL3 渲染表面（XComponent 不可重复挂载）。
  private gameStarted: boolean = false;
  private lastStoryToggleMs = 0;
  private lastStoryVisibleMs = 0;
  private uiStateTimer: number = -1;
  private warmupTimer: number = -1;
  private barHideTimer: number = -1;
  private lastEscMs = 0;
  private escPollTimer: number = -1;
  private feedbackTextDialog: CustomDialogController = new CustomDialogController({
    builder: FeedbackTextDialog({
      onConfirm: (value: string) => { pal4Input.injectText(value); }
    }),
    autoCancel: true,
    alignment: DialogAlignment.Center
  });

  async aboutToAppear(): Promise<void> {
    try { InputLogService.init(getContext(this) as common.UIAbilityContext); } catch (e) { /* 日志初始化失败不影响游戏 */ }
    registerFeedbackBridge((open: boolean) => { this.feedbackOpen = open; });
    pal4Input.setUiStateListener((mask: number) => { this.applyUiState(mask); });
    this.steamRestart = AppStorage.get<boolean>('pal4.steam.restart') === true;
    this.installKeyboardMonitor();
    this.installEscFilter();
    const ctx = getContext(this) as common.UIAbilityContext;
    const disp = display.getDefaultDisplaySync();
    this.pcWatchContext = ctx;
    // 平板热切换电脑模式/自由多窗时，若用户未手动设定过全屏，则按新形态自动切换默认
    watchPcMode(ctx, (pcMode: boolean): void => {
      if (hasManualFullscreen(ctx)) return;
      const next: boolean = !pcMode;
      if (this.isFullscreen === next) return;
      this.isFullscreen = next;
      if (this.appWindow) {
        applyWindowFullscreen(this.appWindow, next).catch(() => {});
      }
      this.schedulePadResizeSync();
      hilog.info(DOMAIN, TAG, 'pc mode changed -> fullscreen=%{public}d', next ? 1 : 0);
    });
    // 按保存值/设备形态默认应用窗口状态，等待尺寸稳定后再按真实窗口尺寸初始化虚拟按键
    this.isFullscreen = await readSavedFullscreen(ctx);
    try {
      this.appWindow = await window.getLastWindow(ctx);
      await applyWindowFullscreen(this.appWindow, this.isFullscreen);
      const stable = await waitWindowSizeStable(this.appWindow);
      this.screenW = px2vp(stable.w);
      this.screenH = px2vp(stable.h);
      if (this.screenW <= 0 || this.screenH <= 0) {
        this.screenW = px2vp(disp.width);
        this.screenH = px2vp(disp.height);
      }
      this.appWindow.on('windowSizeChange', this.windowSizeCallback);
      this.fullscreenReady = true;
      // 页面首次渲染完成后补一次窗口状态：部分平板在 EntryAbility 阶段
      // setWindowSystemBarEnable 不生效，导致启动后左上角状态栏通知图标残留。
      setTimeout(() => {
        if (this.appWindow) {
          void applyWindowFullscreen(this.appWindow, this.isFullscreen).catch(() => {});
          this.hideSystemBarsOnce();
        }
      }, 350);
      // 状态栏被系统手势/通知短暂拉出后不会自动恢复沉浸，定时轻量补隐藏，
      // 不触碰窗口尺寸，避免播片期间左上角再次露出图标。
      this.barHideTimer = setInterval(() => { this.hideSystemBarsOnce(); }, 3000);
      hilog.info(DOMAIN, TAG, 'pad vp(window)=%{public}dx%{public}d display px=%{public}dx%{public}d',
        Math.round(this.screenW), Math.round(this.screenH), disp.width, disp.height);
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'fullscreen setup failed: %{public}s', JSON.stringify(e));
      this.screenW = px2vp(disp.width);
      this.screenH = px2vp(disp.height);
    }
    await this.padSettings.init(ctx, this.screenW, this.screenH);
    // [PAL4_OHOS 路线] 恢复齿轮页游戏加速档位并同步给原生帧步进。
    this.gameSpeed = this.padSettings.getGameSpeed();
    pal4Input.setGameSpeed(this.gameSpeed);
    this.padKeys = this.padSettings.getKeys();
    this.padVisible = this.padSettings.isVisible(this.keyboardAttached);
    this.importer = new AssetImporter(ctx.filesDir, PAL4_DATA_CONFIG);
    this.imported = this.importer.isImported();
    this.gameStarted = this.imported;
    this.status = this.imported
      ? '游戏资源已就绪，正在启动渲染表面...'
      : '请从「下载」目录选择 PAL4.pal4data（约 3.2 GiB）导入原版游戏资源';
    hilog.info(DOMAIN, TAG, 'filesDir=%{public}s imported=%{public}s', ctx.filesDir, this.imported ? 'true' : 'false');
    this.reportLastFatal(ctx.filesDir);
    this.installShaderWarmupMonitor(ctx.filesDir);
  }

  /**
   * 读取 native 写入的 shader_warmup.json：
   * - phase=full：首次导入资源后全量预编译主/离屏/阴影全部管线，显示全屏进度遮罩，
   *   期间不进入游戏，完成后由 native 写 full_warmup.done 并落盘持久化管线缓存；
   * - 其余：标题界面与实景分帧预热的提示条。
   */
  private installShaderWarmupMonitor(filesDir: string): void {
    const path = filesDir + '/logs/shader_warmup.json';
    const donePath = filesDir + '/logs/full_warmup.done';
    let doneAt = 0;
    this.warmupTimer = setInterval(() => {
      try {
        const fullDone = fs.accessSync(donePath) &&
          fs.readTextSync(donePath).trim() === 'pal4-full-warmup-v2';
        if (!fs.accessSync(path)) {
          if (fullDone) this.fullWarmupPercent = -1;
          return;
        }
        const obj = JSON.parse(fs.readTextSync(path)) as ShaderWarmupStatus;
        const total = obj.total && obj.total > 0 ? obj.total : 9;
        const step = obj.step && obj.step >= 0 ? obj.step : 0;
        const pct = obj.done ? 100 : Math.min(99, Math.round(step * 100 / total));
        if (obj.phase === 'full' && !fullDone) {
          this.fullWarmupPercent = pct;
          this.warmupPercent = -1;
          return;
        }
        this.fullWarmupPercent = -1;
        this.warmupPercent = pct;
        if (obj.done) {
          if (!doneAt) doneAt = Date.now();
          if (Date.now() - doneAt > 1200) {
            this.warmupPercent = -1;
            if (this.warmupTimer >= 0) {
              clearInterval(this.warmupTimer);
              this.warmupTimer = -1;
            }
          }
        }
      } catch (e) { /* 预热文件尚未生成或格式不完整时忽略 */ }
    }, 350);
  }

  /** [PAL4_OHOS 诊断] 递归删除沙盒内单个文件或目录，忽略已消失项。 */
  private diagRemove(path: string): void {
    try {
      if (!fs.accessSync(path)) return;
      const st = fs.statSync(path);
      if (st.isDirectory()) {
        const names: string[] = fs.listFileSync(path);
        for (const name of names) {
          this.diagRemove(path + '/' + name);
        }
        fs.rmdirSync(path);
      } else {
        fs.unlinkSync(path);
      }
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'diag remove failed path=%{public}s', path);
    }
  }

  /** [PAL4_OHOS 诊断] 仅清预热缓存与标记，保留已导入资源；重启后复测全量预编译与播片。 */
  private diagClearWarmup(): void {
    const ctx = getContext(this) as common.UIAbilityContext;
    const logs = ctx.filesDir + '/logs';
    const names: string[] = [
      'pipeline_cache.bin', 'shader_warmup.json', 'full_warmup.done',
      'full_warmup.request', 'profile.enable'
    ];
    for (const name of names) {
      this.diagRemove(logs + '/' + name);
    }
    hilog.info(DOMAIN, TAG, 'diag clear warmup cache done');
    void ctx.terminateSelf();
  }

  /** [PAL4_OHOS 诊断] 清空整个沙盒并重启，回到首次安装的资源导入界面。 */
  private diagClearSandbox(): void {
    const ctx = getContext(this) as common.UIAbilityContext;
    const names: string[] = fs.listFileSync(ctx.filesDir);
    for (const name of names) {
      this.diagRemove(ctx.filesDir + '/' + name);
    }
    hilog.info(DOMAIN, TAG, 'diag clear whole sandbox done');
    void ctx.terminateSelf();
  }

  private reportLastFatal(filesDir: string): void {
    try {
      const path = filesDir + '/logs/runtime.log';
      if (!fs.accessSync(path)) return;
      const text = fs.readTextSync(path);
      const lines = text.split('\n').filter((line: string) => line.length > 0);
      const failures = lines.filter((line: string) =>
        line.indexOf('first_runtime_failure') >= 0 || line.indexOf('fatal=') >= 0);
      if (failures.length > 0) {
        hilog.error(DOMAIN, TAG, 'last failure: %{public}s', failures[failures.length - 1].slice(0, 800));
      } else if (lines.length > 0) {
        hilog.error(DOMAIN, TAG, 'last runtime tail: %{public}s', lines.slice(-10).join(' | ').slice(0, 800));
      }
    } catch (e) { /* ignore */ }
  }

  /** 全屏态下轻量补隐藏系统栏，不触碰窗口尺寸，避免左上角图标残留 */
  private hideSystemBarsOnce(): void {
    if (!this.isFullscreen || !this.appWindow) return;
    const win = this.appWindow;
    void win.setWindowSystemBarEnable([]).catch(() => {});
    void win.setSpecificSystemBarEnabled('status', false).catch(() => {});
    void win.setSpecificSystemBarEnabled('navigationIndicator', false).catch(() => {});
    void win.setTitleAndDockHoverShown(false, false).catch(() => {});
  }

  /** 全屏开关：串行应用窗口状态并持久化（默认按设备形态，手动设定下次启动沿用） */
  private async setFullscreen(next: boolean): Promise<void> {
    if (this.isFullscreen === next) return;
    this.isFullscreen = next;
    this.padSettings.setFullscreen(next);
    if (this.appWindow) {
      await applyWindowFullscreen(this.appWindow, next).catch(() => {});
    }
    this.schedulePadResizeSync();
    hilog.info(DOMAIN, TAG, 'fullscreen=%{public}d', next ? 1 : 0);
  }

  /** 窗口尺寸变化防抖入口：全屏/窗口切换、PC 模式热切换、拖动缩放都走这里 */
  private schedulePadResizeSync(): void {
    if (this.padResizeTimer >= 0) clearTimeout(this.padResizeTimer);
    this.padResizeTimer = setTimeout(() => {
      this.padResizeTimer = -1;
      void this.syncWindowLayout();
    }, 120);
  }

  /** 等待窗口尺寸稳定后按真实尺寸同步虚拟按键布局，避免按过渡尺寸渲染导致未铺满 */
  private async syncWindowLayout(): Promise<void> {
    if (!this.appWindow || !this.fullscreenReady || this.layoutSyncing) return;
    this.layoutSyncing = true;
    try {
      const stable = await waitWindowSizeStable(this.appWindow, 1000);
      const w = px2vp(stable.w);
      const h = px2vp(stable.h);
      if (w <= 0 || h <= 0) return;
      if (Math.abs(w - this.screenW) < 2 && Math.abs(h - this.screenH) < 2) return;
      this.padSettings.scaleLayoutToScreen(this.screenW, this.screenH, w, h);
      this.screenW = w;
      this.screenH = h;
      hilog.info(DOMAIN, TAG, 'window layout synced to %{public}dx%{public}d vp', w, h);
    } finally {
      this.layoutSyncing = false;
    }
  }

  private async doImport(): Promise<void> {
    if (!this.importer || this.busy) return;
    this.busy = true;
    this.errorText = '';
    this.progress = 0;
    this.phaseText = '正在等待选择文件...';
    this.status = '正在导入 PAL4.pal4data（约 3.2 GiB）';
    try {
      await this.importer.importFromPicker((phase: string, percent: number) => {
        this.progress = percent;
        this.phaseText = phase === 'copy'
          ? '正在复制数据包到应用沙箱'
          : '正在解压游戏资源（约 8597 个文件），请耐心等待';
      });
      this.imported = this.importer.isImported();
      this.gameStarted = this.imported;
      // 首次导入完成后请求 native 做全量着色器/管线预编译（主/离屏/阴影全部通道）。
      // 编译并落盘持久化 VkPipelineCache 后再进入标题与播片，消除首次进场景卡顿。
      if (this.imported) {
        try {
          const ctx = getContext(this) as common.UIAbilityContext;
          const logsDir = ctx.filesDir + '/logs';
          if (!fs.accessSync(logsDir)) fs.mkdirSync(logsDir, true);
          // 重新导入资源时清除完成标记，确保全屏预编译进度条能正常显示。
          if (fs.accessSync(logsDir + '/full_warmup.done')) {
            fs.unlinkSync(logsDir + '/full_warmup.done');
          }
          const req = fs.openSync(logsDir + '/full_warmup.request',
            fs.OpenMode.CREATE | fs.OpenMode.WRITE_ONLY | fs.OpenMode.TRUNC);
          fs.writeSync(req.fd, '1');
          fs.closeSync(req.fd);
        } catch (e) {
          hilog.warn(DOMAIN, TAG, 'full warmup request write failed: %{public}s', JSON.stringify(e));
        }
      }
      this.status = this.imported ? '游戏资源已就绪，正在启动...' : '导入未完成';
    } catch (e) {
      this.errorText = '导入失败：' + JSON.stringify(e);
      this.status = '请重新选择 PAL4.pal4data';
      hilog.error(DOMAIN, TAG, 'import failed: %{public}s', JSON.stringify(e));
    } finally {
      this.busy = false;
    }
  }

  // 物理鼠标右键拖动视角：OpenPAL4 只在 SDL_BUTTON_RIGHT 按住且
  // SDL_MOUSEMOTION.state 含 SDL_BUTTON_RMASK 时旋转镜头；左键保持交互/点击。
  private rightMouseHeld: boolean = false;
  private lastMouseVpX: number = -1;
  private lastMouseVpY: number = -1;

  private handleMouse(event: MouseEvent): boolean {
    if (!this.imported || this.movieOpen || this.feedbackOpen || this.settingsOpen || this.saveManagerOpen) return false;
    if (event.action === MouseAction.Press && event.button === MouseButton.Right) {
      this.rightMouseHeld = true;
      this.lastMouseVpX = event.x;
      this.lastMouseVpY = event.y;
      pal4Input.injectMouseButton(3, true);
      return true;
    }
    if (event.action === MouseAction.Release && event.button === MouseButton.Right) {
      this.rightMouseHeld = false;
      pal4Input.injectMouseButton(3, false);
      return true;
    }
    if (event.action === MouseAction.Move) {
      const pressed = event.pressedButtons ?? [];
      const right = this.rightMouseHeld || pressed.indexOf(MouseButton.Right) >= 0;
      if (right) {
        const dx: number = this.lastMouseVpX >= 0 ? Math.round(vp2px(event.x - this.lastMouseVpX)) : 0;
        const dy: number = this.lastMouseVpY >= 0 ? Math.round(vp2px(event.y - this.lastMouseVpY)) : 0;
        this.lastMouseVpX = event.x;
        this.lastMouseVpY = event.y;
        if (dx !== 0 || dy !== 0) {
          pal4Input.injectMouseMove(Math.round(vp2px(event.x)), Math.round(vp2px(event.y)), 2, dx, dy);
        }
        return true;
      }
      this.lastMouseVpX = event.x;
      this.lastMouseVpY = event.y;
    }
    return false;
  }

  // XComponent 的触摸不会自动变成 SDL 鼠标事件；经 NAPI 注入 SDL_PushEvent。
  private handleTouch(event: TouchEvent): void {
    const touch = event.touches[0];
    if (!touch) return;
    // [PAL4_OHOS 加固] 播片期间不向游戏注入鼠标；顶部跳过按钮边缘的触摸
    // 直接置原生原子跳过标志，弥补状态栏/窗口变化导致的 ArkUI 命中偏差。
    if (this.movieOpen) {
      if (event.type === TouchType.Down && touch.y <= 70) {
        pal4Input.requestMovieSkip();
      }
      return;
    }
    const px = Math.round(vp2px(touch.x));
    const py = Math.round(vp2px(touch.y));
    if (event.type === TouchType.Down) {
      pal4Input.injectMouse(px, py, 1, 1);
    } else if (event.type === TouchType.Move) {
      pal4Input.injectMouse(px, py, 1, -1);
    } else if (event.type === TouchType.Up || event.type === TouchType.Cancel) {
      pal4Input.injectMouse(px, py, 1, 0);
    }
  }

  // 监控物理键盘接入/拔出（参考 sdl_ohos 的 detectInputDevices）：
  // 只认 getKeyboardType === ALPHABETIC_KEYBOARD 的全键盘；系统内建设备（语音唤醒、
  // 指纹、触控等）虽上报 keyboard 源但类型为 UNKNOWN，必须排除。
  // 接入后隐藏移动/视角/确认取消/战斗方向键/播片跳过等虚拟按键，
  // 仅保留「自动对话」「快进×10」「问题反馈」；拔出后自动恢复。
  private kbScanTimer: number = -1;

  private async refreshKeyboard(): Promise<void> {
    try {
      const ids: number[] = await inputDevice.getDeviceList();
      let attached = false;
      let keyboardId = -1;
      for (const id of ids) {
        try {
          if (inputDevice.getKeyboardTypeSync(id) === inputDevice.KeyboardType.ALPHABETIC_KEYBOARD) {
            attached = true;
            keyboardId = id;
            break;
          }
        } catch (e) { /* 单个设备查询失败时忽略 */ }
      }
      if (attached !== this.keyboardAttached) {
        this.keyboardAttached = attached;
        this.padVisible = this.padSettings.isVisible(attached);
        hilog.info(DOMAIN, TAG, 'physical keyboard attached=%{public}s id=%{public}d',
          attached ? 'true' : 'false', keyboardId);
      }
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'keyboard detect failed: %{public}s', JSON.stringify(e));
    }
  }

  private keyboardChangeListener = (info: inputDevice.DeviceListener): void => {
    // 300ms 防抖合并连续 remove/add 抖动，避免虚拟按键反复显隐
    if (this.kbScanTimer >= 0) clearTimeout(this.kbScanTimer);
    this.kbScanTimer = setTimeout(() => {
      this.kbScanTimer = -1;
      void this.refreshKeyboard();
    }, 300);
  };

  private installKeyboardMonitor(): void {
    try {
      // 启动前已连接的键盘不会触发 change，必须先初始扫描一次
      void this.refreshKeyboard();
      inputDevice.on('change', this.keyboardChangeListener);
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'install keyboard monitor failed: %{public}s', JSON.stringify(e));
    }
  }

  // 原生单次原子通知：1=菜单/弹窗 2=播片 4=战斗 8=剧情对话 16=对话加速 32=游戏加速激活。
  // 原生以「剧情会话」判断一段剧情的开始与结束（脚本交还操作权才结束），
  // 页间与播片间隙不会再下发 mask=0；这里再用 400ms 稳定窗口兜底跨帧抖动，
  // 确保整段剧情结束后才一次性恢复虚拟控件，绝不出现交替闪烁。
  private applyUiState(mask: number): void {
    const menu = (mask & 1) !== 0;
    const movie = (mask & 2) !== 0;
    const combat = (mask & 4) !== 0;
    const dialog = (mask & 8) !== 0;
    const fastForward = (mask & 16) !== 0;
    if (fastForward && this.autoAdvanceOpen) {
      this.autoAdvanceOpen = false;
      pal4Input.setStoryAutoAdvance(false);
    }
    // 对话加速与游戏加速互斥：原生回报对话加速时同步把齿轮档位归回不加速。
    if (fastForward && this.gameSpeed > 1) {
      this.gameSpeed = 1;
      pal4Input.setGameSpeed(1);
      this.padSettings.setGameSpeed(1);
    }
    this.fastForwardOpen = fastForward;
    const now = Date.now();
    if (movie || dialog) this.lastStoryVisibleMs = now;

    if (this.uiStateTimer >= 0) {
      clearTimeout(this.uiStateTimer);
      this.uiStateTimer = -1;
    }
    if (menu || movie || combat || dialog) {
      // 隐藏立即生效，多个状态位一次性原子更新。
      this.movieOpen = movie;
      this.combatOpen = combat;
      this.dialogOpen = dialog;
      this.menuOpen = true;
      return;
    }
    const remain = 400 - (now - this.lastStoryVisibleMs);
    if (remain > 0) {
      // 对话/播片页间空白：保持当前隐藏态不变，不切换任何控件。
      this.menuOpen = true;
      this.uiStateTimer = setTimeout(() => {
        this.uiStateTimer = -1;
        this.movieOpen = false;
        this.combatOpen = false;
        this.dialogOpen = false;
        this.menuOpen = false;
      }, remain);
    } else {
      // 非剧情场景关闭菜单/战斗：立即恢复实景控件。
      this.movieOpen = false;
      this.combatOpen = false;
      this.dialogOpen = false;
      this.menuOpen = false;
    }
  }

  // 齿轮设置面板：虚拟按键显示覆盖、拖动位置、按组大小、恢复默认。
  private setPadOverride(value: DisplayOverride): void {
    this.padSettings.setUserOverride(value);
    this.padVisible = this.padSettings.isVisible(this.keyboardAttached);
    hilog.info(DOMAIN, TAG, 'setPadOverride value=%{public}s padVisible=%{public}s',
      value, this.padVisible ? 'true' : 'false');
  }

  private onPadMoveKey(id: string, x: number, y: number): void {
    // 拖动过程只更新内存与 UI，避免每次 Move 同步 flush preferences 造成掉帧/事件丢失。
    this.padSettings.moveKey(id, x, y, false);
  }

  private onPadMoveEnd(): void {
    this.padSettings.saveLayout();
  }

  private onPadGroupSize(group: PadGroup, size: number): void {
    this.padSettings.setGroupSize(group, size);
  }

  private onPadResetAll(): void {
    this.padSettings.resetLayout();
  }

  // 自动对话：等语音播完按页自动确认，不改变游戏速度；与「对话加速」互斥。
  private toggleAutoAdvance(): void {
    const now = Date.now();
    if (now - this.lastStoryToggleMs < 200) return;
    this.lastStoryToggleMs = now;
    const enabled = !this.autoAdvanceOpen;
    this.autoAdvanceOpen = enabled;
    pal4Input.setStoryAutoAdvance(enabled);
    if (enabled && this.fastForwardOpen) {
      this.fastForwardOpen = false;
      pal4Input.setStoryFastForward(false);
    }
  }

  // [PAL4_OHOS 路线] 对话加速：只加速线性剧情对话（10× 自动翻页），
  // 与齿轮页游戏加速严格互斥（不叠加倍率）；物理 F10 与顶部方块按钮共用此开关。
  private toggleStoryFastForward(): void {
    const now = Date.now();
    if (now - this.lastStoryToggleMs < 200) return;
    this.lastStoryToggleMs = now;
    const enabled = !this.fastForwardOpen;
    this.fastForwardOpen = enabled;
    pal4Input.setStoryFastForward(enabled);
    if (enabled && this.autoAdvanceOpen) {
      this.autoAdvanceOpen = false;
      pal4Input.setStoryAutoAdvance(false);
    }
    if (enabled && this.gameSpeed > 1) {
      this.gameSpeed = 1;
      pal4Input.setGameSpeed(1);
      this.padSettings.setGameSpeed(1);
    }
  }

  // [PAL4_OHOS 路线] 齿轮页游戏加速档位：1（不加速）/2/4/8，持久化并同步原生。
  // 选择任意加速档时自动关闭「对话加速」，两者不会同时生效。
  private setGameSpeed(level: number): void {
    const valid: number = level === 2 || level === 4 || level === 8 ? level : 1;
    this.gameSpeed = valid;
    pal4Input.setGameSpeed(valid);
    this.padSettings.setGameSpeed(valid);
    if (valid > 1 && this.fastForwardOpen) {
      this.fastForwardOpen = false;
      pal4Input.setStoryFastForward(false);
    }
  }

  // 2in1/PC 上 SDL3 鸿蒙后端的原生键盘回调不稳定（物理 WASD 收不到），
  // 与 sdl_ohos 参考项目一致，改由 ArkTS onKeyEvent -> NAPI injectKey 注入，
  // 由 injectKey 同步 SDL_GetKeyboardState，确保移动/菜单/快进均响应物理键盘。
  private ohKeyToSdlKey(code: number): number {
    if (code >= 2000 && code <= 2009) return 48 + (code - 2000);       // 0..9
    if (code >= 2017 && code <= 2042) return 97 + (code - 2017);       // a..z
    if (code >= 2090 && code <= 2101) return 0x40000039 + (code - 2089); // F1..F12
    switch (code) {
      case KeyCode.KEYCODE_DPAD_UP: return SDLK_UP;
      case KeyCode.KEYCODE_DPAD_DOWN: return SDLK_DOWN;
      case KeyCode.KEYCODE_DPAD_LEFT: return SDLK_LEFT;
      case KeyCode.KEYCODE_DPAD_RIGHT: return SDLK_RIGHT;
      case KeyCode.KEYCODE_SPACE: return SDLK_SPACE;
      case KeyCode.KEYCODE_ENTER: return SDLK_RETURN;
      case KeyCode.KEYCODE_TAB: return 9;
      case KeyCode.KEYCODE_MINUS: return 45;
      case KeyCode.KEYCODE_EQUALS: return 61;
      case KeyCode.KEYCODE_LEFT_BRACKET: return 91;
      case KeyCode.KEYCODE_RIGHT_BRACKET: return 93;
      case KeyCode.KEYCODE_BACKSLASH: return 92;
      case KeyCode.KEYCODE_SEMICOLON: return 59;
      case KeyCode.KEYCODE_APOSTROPHE: return 39;
      case KeyCode.KEYCODE_COMMA: return 44;
      case KeyCode.KEYCODE_PERIOD: return 46;
      case KeyCode.KEYCODE_SLASH: return 47;
      case KeyCode.KEYCODE_SHIFT_LEFT:
      case KeyCode.KEYCODE_SHIFT_RIGHT: return 0x400000e1;
      case KeyCode.KEYCODE_CTRL_LEFT:
      case KeyCode.KEYCODE_CTRL_RIGHT: return 0x400000e0;
      case KeyCode.KEYCODE_ALT_LEFT:
      case KeyCode.KEYCODE_ALT_RIGHT: return 0x400000e2;
      default: return 0;
    }
  }

  private physicalKeys: Set<number> = new Set<number>();
  private altDown: boolean = false;

  // 窗口模式（2in1/PC）下物理 ESC 是系统返回/最小化快捷键，ArkUI onKeyEvent
  // 无法阻止。libpal4input.so 注册窗口级原生过滤器吞掉 ESC 并按边沿入队，
  // 这里轮询取回并转发给 SDL，既不最小化窗口，也不会因长按重复触发。
  private installEscFilter(): void {
    try {
      const ctx = getContext(this) as common.UIAbilityContext;
      const win: window.Window = ctx.windowStage.getMainWindowSync();
      const windowId: number = win.getWindowProperties().id;
      const ok: boolean = pal4Input.installEscapeFilter(windowId);
      InputLogService.append(`ARKTS installEscapeFilter id=${windowId} ok=${ok ? 1 : 0}`);
      hilog.info(DOMAIN, TAG, 'installEscapeFilter id=%{public}d ok=%{public}s', windowId, String(ok));
      if (ok && this.escPollTimer < 0) {
        this.escPollTimer = setInterval(() => {
          const events: number[] = pal4Input.consumeEscapeKeys();
          for (const edge of events) {
            pal4Input.injectKey(SDLK_ESCAPE, edge === 1);
          }
        }, 16);
      }
    } catch (e) {
      hilog.error(DOMAIN, TAG, 'installEscapeFilter failed: %{public}s', JSON.stringify(e));
    }
  }

  // [PAL4_OHOS 路线] 从 Steam 下载页返回时同步进入游戏提示状态；
  // 若 Steam 安装已完成，则直接把 imported 置 true 挂载 SDL3 渲染表面进入游戏，
  // 不再 terminateSelf() 结束进程（系统不会自动拉起，需用户手动重开）。
  onPageShow(): void {
    this.steamRestart = AppStorage.get<boolean>('pal4.steam.restart') === true;
    if (!this.steamRestart) return;
    if (this.imported) {
      AppStorage.setOrCreate('pal4.steam.restart', false);
      this.steamRestart = false;
      return;
    }
    const ctx = getContext(this) as common.UIAbilityContext;
    this.importer = new AssetImporter(ctx.filesDir, PAL4_DATA_CONFIG);
    if (this.importer.isImported()) {
      hilog.info(DOMAIN, TAG, 'steam install ready, enter game directly');
      this.enterGameAfterSteam();
    }
  }

  // [PAL4_OHOS 路线] 打开 Steam 页：游戏内入口仅同步云存档，避免误触重新下载覆盖游戏数据。
  private openSteamImport(ingame: boolean = false): void {
    router.pushUrl({
      url: 'pages/SteamImportPage',
      params: { steamEntry: ingame ? 'ingame' : 'setup' }
    }).catch((e: Object) => {
      hilog.error(DOMAIN, TAG, 'open steam import failed: %{public}s', JSON.stringify(e));
    });
  }

  // [PAL4_OHOS 路线] Steam 安装完成后直接进入游戏：本进程此前只显示导入引导页，
  // 尚未挂载过 XComponent，首次置 imported=true 即可正常启动 SDL3 渲染表面。
  private enterGameAfterSteam(): void {
    AppStorage.setOrCreate('pal4.steam.restart', false);
    this.steamRestart = false;
    if (this.gameStarted) {
      // 兜底：若本进程已挂载过渲染表面，只能重启进程重新初始化 native。
      this.restartForSteam();
      return;
    }
    this.status = '游戏资源已就绪，正在启动渲染表面...';
    this.imported = true;
    this.gameStarted = true;
  }

  // [PAL4_OHOS 路线] 已挂载渲染表面时的兜底重启（系统不会自动拉起，仅特殊情况使用）。
  private restartForSteam(): void {
    AppStorage.setOrCreate('pal4.steam.restart', false);
    const ctx = getContext(this) as common.UIAbilityContext;
    ctx.terminateSelf();
  }

  aboutToDisappear(): void {
    try {
      inputDevice.off('change', this.keyboardChangeListener);
    } catch (e) { /* ignore */ }
    if (this.appWindow) {
      this.appWindow.off('windowSizeChange', this.windowSizeCallback);
    }
    if (this.pcWatchContext) {
      unwatchPcMode(this.pcWatchContext);
      this.pcWatchContext = null;
    }
    if (this.padResizeTimer >= 0) {
      clearTimeout(this.padResizeTimer);
      this.padResizeTimer = -1;
    }
    if (this.kbScanTimer >= 0) {
      clearTimeout(this.kbScanTimer);
      this.kbScanTimer = -1;
    }
    if (this.uiStateTimer >= 0) {
      clearTimeout(this.uiStateTimer);
      this.uiStateTimer = -1;
    }
    if (this.warmupTimer >= 0) {
      clearInterval(this.warmupTimer);
      this.warmupTimer = -1;
    }
    if (this.barHideTimer >= 0) {
      clearInterval(this.barHideTimer);
      this.barHideTimer = -1;
    }
    if (this.escPollTimer >= 0) {
      clearInterval(this.escPollTimer);
      this.escPollTimer = -1;
    }
    for (const code of this.physicalKeys) {
      const sdlKey = this.ohKeyToSdlKey(code);
      if (sdlKey !== 0) pal4Input.injectKey(sdlKey, false);
    }
    this.physicalKeys.clear();
  }

  // 2in1 设备默认消费 ESC/BACK 会最小化应用，需在 ArkTS 侧吞掉并转交 SDL；
  // 其余物理按键经 NAPI 注入 SDL，绕过 2in1 上不稳定的 SDL3 原生键盘回调。
  private handleKeyEvent(event: KeyEvent): boolean {
    if (this.settingsOpen || this.saveManagerOpen || this.diagOpen) return true;
    const code = event.keyCode;
    // 参考 sdl_ohos：F11 / Alt+Enter 切换全屏与窗口模式
    if (code === KeyCode.KEYCODE_ALT_LEFT || code === KeyCode.KEYCODE_ALT_RIGHT) {
      this.altDown = event.type === KeyType.Down;
      return false;
    }
    if (this.altDown && code === KeyCode.KEYCODE_ENTER) {
      if (event.type === KeyType.Down) void this.setFullscreen(!this.isFullscreen);
      return true;
    }
    if (code === KeyCode.KEYCODE_F11) {
      if (event.type === KeyType.Down) void this.setFullscreen(!this.isFullscreen);
      return true;
    }
    // [PAL4_OHOS 路线] 物理 F10 独立切换「对话加速」，不再触发全局 10 倍速。
    if (code === KeyCode.KEYCODE_F10) {
      // 200ms 防抖由 toggleStoryFastForward 负责，长按不会连续翻转。
      if (event.type === KeyType.Down) this.toggleStoryFastForward();
      return true;
    }
    if (code === KeyCode.KEYCODE_ESCAPE || code === KeyCode.KEYCODE_BACK) {
      const down = event.type === KeyType.Down;
      const up = event.type === KeyType.Up;
      InputLogService.append(`ARKTS key ESC/BACK code=${code} down=${down ? 1 : 0} imported=${this.imported ? 1 : 0}`);
      if (down || up) pal4Input.injectKey(SDLK_ESCAPE, down);
      return true;
    }
    if (!this.imported) return false;
    const down = event.type === KeyType.Down;
    const up = event.type === KeyType.Up;
    if (!down && !up) return false;
    const sdlKey = this.ohKeyToSdlKey(code);
    if (sdlKey === 0) return false;
    // 过滤长按自动重复；SDL_GetKeyboardState 在 injectKey(down=true) 后持续保持按下
    if (down) {
      if (this.physicalKeys.has(code)) {
        InputLogService.append(`ARKTS key REPEAT code=${code} sdl=${sdlKey}`);
        return true;
      }
      this.physicalKeys.add(code);
    } else {
      this.physicalKeys.delete(code);
    }
    InputLogService.append(`ARKTS key code=${code} sdl=${sdlKey} down=${down ? 1 : 0} combat=${this.combatOpen ? 1 : 0}`);
    pal4Input.injectKey(sdlKey, down);
    return true;
  }

  onBackPress(): boolean {
    const now = Date.now();
    if (now - this.lastEscMs >= 250) {
      this.lastEscMs = now;
      InputLogService.append('ARKTS onBackPress ESC injected');
      pal4Input.injectKey(SDLK_ESCAPE, true);
      pal4Input.injectKey(SDLK_ESCAPE, false);
    } else {
      InputLogService.append('ARKTS onBackPress ignored (250ms)');
    }
    return true;
  }

  build() {
    Stack() {
      if (this.imported) {
        XComponent({
          id: 'PAL4_XComponent',
          type: XComponentType.SURFACE,
          libraryname: 'SDL3'
        })
          .id('PAL4_XComponent')
          .width('100%')
          .height('100%')
          .focusable(true)
          .defaultFocus(true)
        // 透明触摸层：SURFACE 类型 XComponent 的触摸由 native 回调消费，
        // ArkUI .onTouch 不会触发，需由覆盖层接收并注入 SDL 鼠标事件。
        // 播片期间不注入鼠标，仅对顶部跳过区域做原生跳过兜底。
        if (!this.settingsOpen && !this.saveManagerOpen) {
          Column()
            .width('100%')
            .height('100%')
            .onTouch((event: TouchEvent) => { this.handleTouch(event); })
            .onMouse((event: MouseEvent) => { this.handleMouse(event); })
        }
        // 虚拟控件在反馈面板或游戏菜单/弹窗打开时隐藏：
        // 菜单内所有按钮均支持直接触屏，无需移动/视角圆盘与确认/取消辅助。
        // 播片期间整层虚拟控件隐藏，仅保留「跳过（取消）」；点击注入 ESC 走 SkipMovie("escape")，
        // 由播片输入分支消费，不会继续打开系统菜单。
        // 播片跳过按钮不依赖虚拟按键可见性：2in1/物理键盘接入时虚拟键会隐藏，
        // 但播片仍必须提供可点击的跳过入口。
        if (this.movieOpen && !this.feedbackOpen) {
          Column() {
            Column() {
              Text('跳过（取消）')
                .fontSize(14)
                .fontWeight(FontWeight.Bold)
                .fontColor('#E6FFFFFF')
            }
            .width(150)
            .height(44)
            .justifyContent(FlexAlign.Center)
            .borderRadius(10)
            .backgroundColor('#88345678')
            .border({ width: 1, color: '#CCFFFFFF' })
            .margin({ top: 8 })
            .hitTestBehavior(HitTestMode.Block)
            .onClick(() => {
              // 直接置原生原子跳过标志，避免首启冷编译/事件队列拥塞时点击无响应；
              // 旧版 SO 缺少该入口时退回注入 ESC。
              if (typeof pal4Input.requestMovieSkip === 'function') {
                pal4Input.requestMovieSkip();
              } else {
                pal4Input.injectKey(SDLK_ESCAPE, true);
                pal4Input.injectKey(SDLK_ESCAPE, false);
              }
            })
          }
          .width('100%')
          .height('100%')
          .alignItems(HorizontalAlign.Center)
          .hitTestBehavior(HitTestMode.Transparent)
        }
        // 右上角：自动对话与 10 倍速快进开关。实景与对话期间可见，
        // 菜单 / 战斗 / 播片 / 反馈面板下隐藏，避免遮挡游戏内按钮。
        // 改为角色头像左侧顶部一排并排的两个方块按键，避开右上角头像与等级图标。
        if (!this.feedbackOpen && !this.movieOpen && !this.combatOpen &&
            !this.settingsOpen && !this.saveManagerOpen &&
            (!this.menuOpen || this.dialogOpen)) {
          Row() {
            Column() {
              Text('自动')
                .fontSize(11)
                .fontWeight(FontWeight.Bold)
                .fontColor('#E6FFFFFF')
              Text(this.autoAdvanceOpen ? '中' : '对话')
                .fontSize(11)
                .fontWeight(FontWeight.Bold)
                .fontColor('#E6FFFFFF')
            }
            .width(48)
            .height(48)
            .justifyContent(FlexAlign.Center)
            .borderRadius(10)
            .backgroundColor(this.autoAdvanceOpen ? '#CC3E8F5A' : '#66345678')
            .border({ width: 1, color: '#AAFFFFFF' })
            .hitTestBehavior(HitTestMode.Block)
            .onClick(() => { this.toggleAutoAdvance(); })

            Column() {
              Text('对话')
                .fontSize(11)
                .fontWeight(FontWeight.Bold)
                .fontColor('#E6FFFFFF')
              Text(this.fastForwardOpen ? '加速中' : '加速')
                .fontSize(10)
                .fontWeight(FontWeight.Bold)
                .fontColor('#E6FFFFFF')
            }
            .width(48)
            .height(48)
            .justifyContent(FlexAlign.Center)
            .borderRadius(10)
            .margin({ left: 6 })
            .backgroundColor(this.fastForwardOpen ? '#CC3E8F5A' : '#66345678')
            .border({ width: 1, color: '#AAFFFFFF' })
            .hitTestBehavior(HitTestMode.Block)
            .onClick(() => { this.toggleStoryFastForward(); })
          }
          .width('100%')
          .height('100%')
          .justifyContent(FlexAlign.End)
          .alignItems(VerticalAlign.Top)
          .padding({ top: 6, right: 82 })
          .hitTestBehavior(HitTestMode.Transparent)
        }
        // 战斗场景：显示四方向键 + 确认 / 取消，替代实景移动与视角圆盘。
        // 战斗时 menuOpen 为 true（用于隐藏菜单按钮），故不将其作为战斗按键的隐藏条件。
        if (this.combatOpen && !this.feedbackOpen && !this.movieOpen &&
            (this.padVisible || this.editingKeys)) {
          CombatPad({
            keys: $padKeys,
            editing: this.editingKeys,
            onMoveKey: (id: string, x: number, y: number): void => { this.onPadMoveKey(id, x, y); },
            onMoveEnd: (): void => { this.onPadMoveEnd(); }
          })
        }
        if (!this.feedbackOpen && !this.movieOpen && !this.combatOpen &&
            !this.dialogOpen && !this.settingsOpen && !this.saveManagerOpen && !this.editingKeys) {
        // 中间顶部：[PAL4_OHOS 路线] Steam 直下入口与唯一的问题反馈入口并排显示，
        // 标题主菜单与游戏实景均可见（主菜单 menuOpen=true 时不再隐藏）；
        // 战斗、播片、对话、反馈面板、设置与存档页下隐藏，避免遮挡游戏内按钮。
        // 物理键盘接入时仍保留此入口。
        Column() {
          Row() {
            Column() {
              Text(this.steamRestart ? '进入游戏' : 'Steam')
                .fontSize(12)
                .fontWeight(FontWeight.Bold)
                .fontColor('#E6FFFFFF')
            }
            .width(this.steamRestart ? 76 : 64)
            .height(24)
            .justifyContent(FlexAlign.Center)
            .borderRadius(8)
            .backgroundColor('#66345678')
            .border({ width: 1, color: '#AAFFFFFF' })
            .margin({ right: 8 })
            .onClick(() => {
              if (this.steamRestart) this.enterGameAfterSteam();
              else this.openSteamImport(true);
            })

            Column() {
              Text('问题反馈')
                .fontSize(12)
                .fontWeight(FontWeight.Bold)
                .fontColor('#E6FFFFFF')
            }
            .width(84)
            .height(24)
            .justifyContent(FlexAlign.Center)
            .borderRadius(8)
            .backgroundColor('#66345678')
            .border({ width: 1, color: '#AAFFFFFF' })
            .onClick(() => {
              pal4Input.injectKey(SDLK_F11, true);
              pal4Input.injectKey(SDLK_F11, false);
            })
          }
          .width('100%')
          .justifyContent(FlexAlign.Center)
          .padding({ top: 6 })
          .hitTestBehavior(HitTestMode.Transparent)
        }
        .width('100%')
        .height('100%')
        .hitTestBehavior(HitTestMode.Transparent)
        }
        // [PAL4_OHOS] 临时诊断入口与沙盒日志面板已隐藏（排查完成，保留代码便于恢复）。
        /*
        if (!this.diagOpen && this.fullWarmupPercent < 0) {
          Column() {
            Text('诊断')
              .fontSize(12)
              .fontWeight(FontWeight.Bold)
              .fontColor('#E6FFFFFF')
          }
          .width(56)
          .height(24)
          .justifyContent(FlexAlign.Center)
          .borderRadius(8)
          .backgroundColor('#66884567')
          .border({ width: 1, color: '#AAFFFFFF' })
          .position({ x: '18%', y: 8 })
          .onClick(() => {
            this.diagOpen = true;
            this.diagMode = 0;
            this.diagLogStatus = InputLogService.sizeText();
          })
        }
        */
        // WASD 移动圆盘 + 自由视角圆盘 + 右侧确认 / 取消虚拟键；
        // 监控到物理键盘接入时隐藏，仅保留自动对话、快进与问题反馈。
        // 齿轮配置页居中且背景透明穿透，打开配置页时仍显示虚拟按键，方便实时调节位置与大小。
        if (!this.feedbackOpen && !this.menuOpen && !this.movieOpen && !this.combatOpen &&
            !this.dialogOpen && !this.saveManagerOpen &&
            (this.editingKeys || this.padVisible)) {
          VirtualPad({
            keys: $padKeys,
            editing: this.editingKeys,
            onMoveKey: (id: string, x: number, y: number): void => { this.onPadMoveKey(id, x, y); },
            onMoveEnd: (): void => { this.onPadMoveEnd(); }
          })
        }
        // 反馈面板打开时，左下角保留唯一的文字输入入口（位于面板外侧）。
        if (this.feedbackOpen) {
          Column() {
            Text('输入说明')
              .fontSize(13)
              .fontWeight(FontWeight.Bold)
              .fontColor('#E6FFFFFF')
              .textAlign(TextAlign.Center)
              .width(88)
              .height(40)
              .borderRadius(20)
              .backgroundColor('#CC345678')
              .border({ width: 1, color: '#AAFFFFFF' })
              .onClick(() => { this.feedbackTextDialog.open(); })
          }
          .width('100%')
          .height('100%')
          .justifyContent(FlexAlign.End)
          .alignItems(HorizontalAlign.Start)
          .padding({ left: 18, bottom: 18 })
          .hitTestBehavior(HitTestMode.Transparent)
        }
        // 左上角齿轮：全屏/窗口切换、虚拟按键位置/大小调节 + 存档导入导出入口
        SettingsMenu({
          hidden: this.movieOpen,
          menuOpen: this.settingsOpen,
          editingKeys: this.editingKeys,
          effectiveVisible: this.padVisible,
          isFullscreen: this.isFullscreen,
          gameSpeed: this.gameSpeed,
          onSetGameSpeed: (level: number): void => { this.setGameSpeed(level); },
          onToggleFullscreen: (value: boolean): void => { void this.setFullscreen(value); },
          onToggleMenu: () => {
            this.settingsOpen = !this.settingsOpen;
            if (!this.settingsOpen) this.editingKeys = false;
          },
          onSetOverride: (value: DisplayOverride): void => { this.setPadOverride(value); },
          onToggleEdit: () => { this.editingKeys = !this.editingKeys; },
          onGroupSize: (group: PadGroup, size: number): void => { this.onPadGroupSize(group, size); },
          onResetAll: () => { this.onPadResetAll(); },
          onRequestGroupSize: (group: PadGroup): number => this.padSettings.getGroupSize(group),
          onRequestGroupDefaultSize: (group: PadGroup): number => this.padSettings.getGroupDefaultSize(group),
          onOpenSaveManager: () => { this.saveManagerOpen = true; }
        })
        SaveManagerView({
          visible: this.saveManagerOpen,
          onClose: () => { this.saveManagerOpen = false; }
        })
        // 着色器/管线预热提示条：标题界面下方显示，不拦截触摸与按钮
        if (this.warmupPercent >= 0) {
          Column() {
            Text(`正在预编译着色器 ${this.warmupPercent}%`)
              .fontSize(13)
              .fontColor('#E6FFFFFF')
              .margin({ bottom: 6 })
            Row() {
              Row()
                .width(`${this.warmupPercent}%`)
                .height(5)
                .borderRadius(3)
                .backgroundColor('#FFD27D')
            }
            .width(180)
            .height(5)
            .borderRadius(3)
            .backgroundColor('#66444444')
          }
          .justifyContent(FlexAlign.Center)
          .alignItems(HorizontalAlign.Center)
          .padding({ top: 8, bottom: 8, left: 16, right: 16 })
          .borderRadius(10)
          .backgroundColor('#99000000')
          .position({ x: '50%', y: '84%' })
          .translate({ x: '-50%', y: '-50%' })
          .hitTestBehavior(HitTestMode.Transparent)
        }
        // 首次导入资源后的全量着色器预编译遮罩：覆盖整个界面并拦截触摸，
        // 待 native 编译完所有主/离屏/阴影管线并落盘缓存后自动消失。
        if (this.fullWarmupPercent >= 0) {
          Column() {
            Text('正在预编译着色器')
              .fontSize(20)
              .fontWeight(FontWeight.Bold)
              .fontColor('#FFFFFF')
              .margin({ bottom: 18 })
            Text('首次载入游戏资源，正在缓存全部渲染管线，请稍候')
              .fontSize(13)
              .fontColor('#BBBBBB')
              .margin({ bottom: 24 })
            Progress({ value: this.fullWarmupPercent, total: 100, type: ProgressType.Linear })
              .width('60%')
              .margin({ bottom: 10 })
            Text(`${this.fullWarmupPercent}%`)
              .fontSize(14)
              .fontColor('#FFD27D')
          }
          .width('100%')
          .height('100%')
          .justifyContent(FlexAlign.Center)
          .backgroundColor('#E6101018')
        }
        /*
        // [PAL4_OHOS 诊断] 临时沙盒清理面板，二次确认后执行并重启应用。
        if (this.diagOpen) {
          Column() {
            Text('沙盒诊断（临时）')
              .fontSize(18)
              .fontWeight(FontWeight.Bold)
              .fontColor('#FFFFFF')
              .margin({ bottom: 14 })
            if (this.diagMode === 0) {
              Text('选择清理范围，用于复测首次安装的播片跳过与着色器预编译')
                .fontSize(13)
                .fontColor('#CCCCCC')
                .textAlign(TextAlign.Center)
                .margin({ bottom: 12 })
              Text(this.diagLogStatus.length > 0 ? this.diagLogStatus : InputLogService.sizeText())
                .fontSize(12)
                .fontColor('#FFD27D')
                .textAlign(TextAlign.Center)
                .margin({ bottom: 10 })
              Button('导出输入日志（键鼠/ESC 排查）')
                .fontSize(14)
                .margin({ bottom: 10 })
                .onClick(() => {
                  void InputLogService.exportLog(getContext(this) as common.UIAbilityContext,
                    (msg: string) => { this.diagLogStatus = msg; });
                })
              Button('清空输入日志')
                .fontSize(13)
                .margin({ bottom: 10 })
                .onClick(() => {
                  const ok: boolean = InputLogService.clear();
                  this.diagLogStatus = ok ? '输入日志已清空' : '清空失败';
                })
              Button('仅清空预热缓存并重启（保留游戏资源）')
                .fontSize(14)
                .margin({ bottom: 10 })
                .onClick(() => { this.diagMode = 1; })
              Button('清空全部沙盒并重启（需重新导入资源）')
                .fontSize(14)
                .margin({ bottom: 10 })
                .onClick(() => { this.diagMode = 2; })
              Button('关闭')
                .fontSize(14)
                .onClick(() => { this.diagOpen = false; this.diagMode = 0; })
            } else {
              Text(this.diagMode === 1
                ? '将删除 pipeline_cache.bin 与全部预热标记，重启后重跑全量预编译与播片。'
                : '将删除全部游戏资源、存档与缓存，重启后回到首次导入界面。')
                .fontSize(13)
                .fontColor('#FFD27D')
                .textAlign(TextAlign.Center)
                .margin({ bottom: 18 })
              Row() {
                Button('确认执行')
                  .fontSize(14)
                  .backgroundColor('#CC884422')
                  .onClick(() => {
                    this.diagOpen = false;
                    if (this.diagMode === 1) this.diagClearWarmup();
                    else this.diagClearSandbox();
                  })
                Button('返回')
                  .fontSize(14)
                  .margin({ left: 12 })
                  .onClick(() => { this.diagMode = 0; })
              }
            }
          }
          .width('82%')
          .padding(22)
          .borderRadius(12)
          .backgroundColor('#F0202028')
          .justifyContent(FlexAlign.Center)
          .position({ x: '50%', y: '50%' })
          .translate({ x: '-50%', y: '-50%' })
        }
        */
      } else {
        Column() {
          Text('仙剑奇侠传四 · OpenPAL4')
            .fontSize(26)
            .fontWeight(FontWeight.Bold)
            .fontColor('#FFFFFF')
            .margin({ bottom: 24 })
          Text(this.status)
            .fontSize(16)
            .fontColor('#CCCCCC')
            .textAlign(TextAlign.Center)
            .padding({ left: 32, right: 32 })
            .margin({ bottom: 24 })
          if (this.busy) {
            Progress({ value: this.progress, total: 100, type: ProgressType.Linear })
              .width('80%')
              .margin({ bottom: 10 })
            Text(this.phaseText + ' ' + this.progress + '%')
              .fontSize(13)
              .fontColor('#AAAAAA')
              .textAlign(TextAlign.Center)
              .padding({ left: 32, right: 32 })
              .margin({ bottom: 20 })
          }
          if (this.errorText.length > 0) {
            Text(this.errorText)
              .fontSize(13)
              .fontColor('#FF8080')
              .textAlign(TextAlign.Center)
              .padding({ left: 32, right: 32 })
              .margin({ bottom: 16 })
          }
          Button(this.busy ? '导入中...' : '导入 PAL4.pal4data')
            .enabled(!this.busy)
            .fontSize(18)
            .padding({ left: 28, right: 28, top: 12, bottom: 12 })
            .onClick(() => { this.doImport(); })
          // [PAL4_OHOS 路线] 直接从 Steam 下载并校验安装原版资源。
          Button('从 Steam 下载资源')
            .enabled(!this.busy)
            .fontSize(16)
            .backgroundColor('#345678')
            .padding({ left: 24, right: 24, top: 10, bottom: 10 })
            .margin({ top: 16 })
            .onClick(() => { this.openSteamImport(); })
        }
        .width('100%')
        .height('100%')
        .justifyContent(FlexAlign.Center)
      }
    }
    .width('100%')
    .height('100%')
    .backgroundColor('#101018')
    // 覆盖状态栏与底部导航指示条区域，消除底部白条
    .expandSafeArea([SafeAreaType.SYSTEM], [SafeAreaEdge.TOP, SafeAreaEdge.BOTTOM])
    .onKeyEvent((event: KeyEvent) => { return this.handleKeyEvent(event); })
  }
}
