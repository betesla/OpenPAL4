// 全屏 / 窗口模式切换（参考 sdl_ohos 的 FullscreenService）：
// 默认按设备形态决定：手机/平板默认全屏；PC(2in1) 与平板开启电脑模式/自由多窗默认窗口。
// 齿轮设置页手动切换后写入 fullscreen 键并持久化，下次启动沿用用户设定。
import { window, display } from '@kit.ArkUI';
import { hilog } from '@kit.PerformanceAnalysisKit';
import { preferences } from '@kit.ArkData';
import { common } from '@kit.AbilityKit';
import { deviceInfo, settings } from '@kit.BasicServicesKit';

const DOMAIN = 0x0000;
const TAG = 'PAL4/WINDOW';
// 与 PadSettingsService 共用同一个 preferences 文件名
const STORE_NAME: string = 'pal4_pad_settings';
export const KEY_FULLSCREEN: string = 'fullscreen';
const KEY_DEFAULT_VERSION: string = 'fullscreen_default_version';
const DEFAULT_VERSION: number = 1;
// 官方系统设置键：平板是否切换至自由多窗/电脑模式（PC 模式）
const KEY_PCMODE_SWITCH: string = 'window_pcmode_switch_status';

/** 判断当前是否处于 PC 形态：2in1/PC 设备，或平板开启电脑模式（自由多窗） */
export async function isPcMode(context: common.Context): Promise<boolean> {
  const devType: string = deviceInfo.deviceType;
  if (devType === '2in1' || devType === 'pc') {
    return true;
  }
  try {
    const val: string = await settings.getValue(context, KEY_PCMODE_SWITCH, settings.domainName.USER_PROPERTY);
    const pc: boolean = val === 'true' || val === '1';
    hilog.info(DOMAIN, TAG, 'deviceType=%{public}s pcModeSwitch=%{public}s -> pcMode=%{public}d',
      devType, val, pc ? 1 : 0);
    return pc;
  } catch (e) {
    hilog.warn(DOMAIN, TAG, 'read pcModeSwitch failed: %{public}s', JSON.stringify(e));
    return false;
  }
}

/** 按设备形态返回默认全屏：手机/平板 true，PC/2in1/平板 PC 模式 false */
export async function getDefaultFullscreen(context: common.Context): Promise<boolean> {
  return !(await isPcMode(context));
}

/** 读取已保存的全屏设置；无用户设定时按设备形态默认 */
export async function readSavedFullscreen(context: common.Context): Promise<boolean> {
  try {
    const store = await preferences.getPreferences(context, STORE_NAME);
    const ver: number = store.getSync(KEY_DEFAULT_VERSION, 0) as number;
    if (ver !== DEFAULT_VERSION) {
      store.deleteSync(KEY_FULLSCREEN);
      store.putSync(KEY_DEFAULT_VERSION, DEFAULT_VERSION);
      store.flush();
      hilog.info(DOMAIN, TAG, 'fullscreen defaults migrated to v%{public}d', DEFAULT_VERSION);
    }
    if (!store.hasSync(KEY_FULLSCREEN)) {
      const def: boolean = await getDefaultFullscreen(context);
      hilog.info(DOMAIN, TAG, 'fullscreen use device default=%{public}d', def ? 1 : 0);
      return def;
    }
    return store.getSync(KEY_FULLSCREEN, false) as boolean === true;
  } catch (e) {
    hilog.warn(DOMAIN, TAG, 'readSavedFullscreen failed: %{public}s', JSON.stringify(e));
    return await getDefaultFullscreen(context);
  }
}

/** 是否存在用户手动设定的全屏值（用于 PC 模式热切换时决定是否覆盖） */
export function hasManualFullscreen(context: common.Context): boolean {
  try {
    const store = preferences.getPreferencesSync(context, { name: STORE_NAME });
    return store.hasSync(KEY_FULLSCREEN);
  } catch (e) {
    return false;
  }
}

/** 监听平板电脑模式/自由多窗切换，返回是否注册成功 */
export function watchPcMode(context: common.Context, onChange: (pcMode: boolean) => void): boolean {
  try {
    return settings.registerKeyObserver(context, KEY_PCMODE_SWITCH, settings.domainName.USER_PROPERTY, () => {
      isPcMode(context).then(onChange).catch(() => {});
    });
  } catch (e) {
    hilog.warn(DOMAIN, TAG, 'watchPcMode failed: %{public}s', JSON.stringify(e));
    return false;
  }
}

/** 取消监听电脑模式切换 */
export function unwatchPcMode(context: common.Context): void {
  try {
    settings.unregisterKeyObserver(context, KEY_PCMODE_SWITCH, settings.domainName.USER_PROPERTY);
  } catch (e) { /* 忽略 */ }
}

/** 隐藏/恢复窗口标题栏（含最小化/最大化/关闭三键区域；需页面加载后调用） */
function setDecorVisible(win: window.Window, visible: boolean): void {
  try {
    win.setWindowDecorVisible(visible);
    hilog.info(DOMAIN, TAG, 'window decor visible=%{public}d', visible ? 1 : 0);
  } catch (e) {
    hilog.warn(DOMAIN, TAG, 'setWindowDecorVisible failed: %{public}s', JSON.stringify(e));
  }
}

// 窗口状态切换串行队列：所有窗口 API 必须按顺序逐个 await，
// 避免系统栏/装饰/布局全屏/maximize/recover 并发执行导致窗口尺寸与页面内容不同步。
let applyChain: Promise<void> = Promise.resolve();

/** 按开关值应用窗口全屏状态（幂等；内部串行并等待每一步完成） */
async function doApplyWindowFullscreen(win: window.Window, full: boolean): Promise<void> {
  if (full) {
    try {
      await win.setWindowLayoutFullScreen(true);
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'setWindowLayoutFullScreen(true) failed: %{public}s', JSON.stringify(e));
    }
    setDecorVisible(win, false);
    // 全屏：关闭全部系统栏；鼠标移到屏幕边缘/热区时也不再弹出标题栏与任务栏（dock）
    await win.setWindowSystemBarEnable([]).catch(() => {});
    await win.setSpecificSystemBarEnabled('status', false).catch(() => {});
    await win.setSpecificSystemBarEnabled('navigation', false).catch(() => {});
    await win.setSpecificSystemBarEnabled('navigationIndicator', false).catch(() => {});
    await win.setWindowSystemBarProperties({
      statusBarColor: '#00000000',
      statusBarContentColor: '#00000000'
    }).catch(() => {});
    await win.setTitleAndDockHoverShown(false, false).catch(() => {});
    try {
      await win.maximize(window.MaximizePresentation.ENTER_IMMERSIVE_DISABLE_TITLE_AND_DOCK_HOVER);
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'maximize immersive failed: %{public}s', JSON.stringify(e));
      await win.maximize().catch(() => {});
    }
    // 2in1 上 maximize 可能仍保留 2/3 窗口（如 2090x1394），导致 ArkUI 覆盖层
    // 只覆盖屏幕一部分、虚拟按键到不了物理右缘；显式放大到 display 全尺寸。
    try {
      const disp = display.getDefaultDisplaySync();
      const cur = win.getWindowProperties().windowRect;
      if (cur.width !== disp.width || cur.height !== disp.height) {
        await win.resize(disp.width, disp.height);
        try { await win.moveWindowTo(0, 0); } catch (e2) { /* ignore */ }
      }
    } catch (e) { /* 系统拒绝 resize 时保留 maximize 结果 */ }
    // 启动时窗口本身已处于最大化/全屏态，maximize 可能被系统视为重复操作而
    // 恢复状态栏（左上角时间/通知图标残留）；在 maximize/resize 之后再补一次隐藏，
    // 使首次启动与手动切换一次全屏后的沉浸效果一致。
    setDecorVisible(win, false);
    await win.setWindowSystemBarEnable([]).catch((e: Error) => {
      hilog.warn(DOMAIN, TAG, 'setWindowSystemBarEnable([]) after maximize failed: %{public}s', JSON.stringify(e));
    });
    await win.setSpecificSystemBarEnabled('status', false).catch(() => {});
    await win.setSpecificSystemBarEnabled('navigationIndicator', false).catch(() => {});
    await win.setTitleAndDockHoverShown(false, false).catch(() => {});
  } else {
    // 退出全屏：必须先把窗口从全屏/沉浸模式恢复为浮窗（recover），
    // 再恢复布局全屏、标题栏、系统栏与悬停弹出；否则页面仍按全屏尺寸布局。
    let needFloatingFallback: boolean = false;
    try {
      await win.recover();
      hilog.info(DOMAIN, TAG, 'recover floating ok');
    } catch (e) {
      const msg: string = JSON.stringify(e);
      if (msg.indexOf('1300001') >= 0) {
        // 1300001 Repeated operation：窗口本就是浮窗（如默认窗口模式启动）
        hilog.info(DOMAIN, TAG, 'recover skipped: already floating');
      } else {
        // 801 CapabilityNotSupported：平板非 PC/自由多窗模式下系统不支持 recover
        hilog.warn(DOMAIN, TAG, 'recover floating failed: %{public}s', msg);
        needFloatingFallback = true;
      }
    }
    try {
      await win.setWindowLayoutFullScreen(false);
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'setWindowLayoutFullScreen(false) failed: %{public}s', JSON.stringify(e));
    }
    setDecorVisible(win, true);
    await win.setWindowSystemBarEnable(['status', 'navigation']).catch(() => {});
    await win.setSpecificSystemBarEnabled('status', true).catch(() => {});
    await win.setSpecificSystemBarEnabled('navigation', true).catch(() => {});
    await win.setSpecificSystemBarEnabled('navigationIndicator', true).catch(() => {});
    await win.setWindowSystemBarProperties({
      statusBarColor: '#FFFFFFFF',
      statusBarContentColor: '#FF000000'
    }).catch(() => {});
    await win.setTitleAndDockHoverShown(true, true).catch(() => {});
    if (needFloatingFallback) {
      // 平板非 PC 模式下 recover 不被支持时，显式缩放到居中浮窗尺寸，
      // 使「窗口模式」在全屏切换后真正可见。
      try {
        const disp = display.getDefaultDisplaySync();
        const w: number = Math.round(disp.width * 0.75);
        const h: number = Math.round(disp.height * 0.75);
        await win.resize(w, h);
        await win.moveWindowTo(Math.round((disp.width - w) / 2), Math.round((disp.height - h) / 2));
        hilog.info(DOMAIN, TAG, 'window resized to floating %{public}dx%{public}d', w, h);
      } catch (e) {
        hilog.warn(DOMAIN, TAG, 'resize floating failed: %{public}s', JSON.stringify(e));
      }
    }
  }
  const rect = win.getWindowProperties().windowRect;
  hilog.info(DOMAIN, TAG, 'window fullscreen=%{public}d rect=%{public}s',
    full ? 1 : 0, JSON.stringify(rect));
}

/** 串行应用窗口全屏状态（幂等，可在启动与切换时重复调用） */
export function applyWindowFullscreen(win: window.Window, full: boolean): Promise<void> {
  const task: Promise<void> = applyChain.catch(() => {}).then(() => doApplyWindowFullscreen(win, full));
  applyChain = task.catch(() => {});
  return task;
}

export interface WindowSize {
  w: number;
  h: number;
}

/** 等待窗口尺寸稳定（连续两次相同）后返回物理像素宽高，避免按过渡尺寸布局 */
export async function waitWindowSizeStable(win: window.Window, timeoutMs: number = 1200): Promise<WindowSize> {
  const start: number = Date.now();
  let lastW: number = -1;
  let lastH: number = -1;
  while (Date.now() - start < timeoutMs) {
    const rect = win.getWindowProperties().windowRect;
    const w: number = Number(rect.width);
    const h: number = Number(rect.height);
    if (w > 0 && h > 0 && w === lastW && h === lastH) {
      return { w, h };
    }
    lastW = w;
    lastH = h;
    await new Promise<void>((resolve): void => { setTimeout(resolve, 80); });
  }
  const rect = win.getWindowProperties().windowRect;
  return { w: Number(rect.width), h: Number(rect.height) };
}
