import { abilityAccessCtrl, AbilityConstant, UIAbility, Want } from '@kit.AbilityKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import { window } from '@kit.ArkUI';
import { i18n } from '@kit.LocalizationKit';
import { inputMethod } from '@kit.IMEKit';
import pointer from '@ohos.multimodalInput.pointer';
import sdl from 'libSDL3.so';
import pal4Input from 'libpal4input.so';
import { applyWindowFullscreen, readSavedFullscreen } from '../services/FullscreenService';
import { InputLogService } from '../services/InputLogService';

const DOMAIN = 0x0000;
const TAG = 'PAL4/STARTUP';

/**
 * HarmonyOS Stage 模型入口。
 * SDL3 的 OpenHarmony 后端需要 ArkTS 侧调用 provideArkTSObjects 把
 * Ability / 权限管理 / 输入法 / 指针对象交给 libSDL3.so；参数必须严格为 5 个。
 */
export default class EntryAbility extends UIAbility {
  onCreate(want: Want, launchParam: AbilityConstant.LaunchParam): void {
    try { InputLogService.init(this.context); } catch (e) { /* 日志初始化失败不影响游戏 */ }
    hilog.info(DOMAIN, TAG, '%{public}s', 'provideArkTSObjects -> libSDL3.so');
    try {
      sdl.provideArkTSObjects(
        this,
        abilityAccessCtrl.createAtManager(),
        i18n.System,
        pointer.setPointerVisibleSync,
        inputMethod.getController()
      );
    } catch (e) {
      hilog.error(DOMAIN, TAG, 'provideArkTSObjects failed: %{public}s', JSON.stringify(e));
    }
  }

  onWindowStageCreate(windowStage: window.WindowStage): void {
    hilog.info(DOMAIN, TAG, '%{public}s', 'onWindowStageCreate');
    // 全屏默认按设备形态（手机/平板全屏，2in1/PC 窗口），手动设定则沿用；
    // 应用窗口状态后再加载页面，避免页面按过渡尺寸布局。
    const loadPage = (): void => {
      windowStage.loadContent('pages/Index', (err) => {
        if (err.code) {
          hilog.error(DOMAIN, TAG, 'loadContent failed: %{public}s', JSON.stringify(err));
        }
        // Install the window-level ESC filter as early as possible: on 2in1/PC
        // physical ESC is a system back/minimise shortcut that ArkUI cannot stop.
        try {
          const win = windowStage.getMainWindowSync();
          const windowId: number = win.getWindowProperties().id;
          const ok: boolean = pal4Input.installEscapeFilter(windowId);
          hilog.info(DOMAIN, TAG, 'installEscapeFilter id=%{public}d ok=%{public}s', windowId, String(ok));
        } catch (e) {
          hilog.error(DOMAIN, TAG, 'installEscapeFilter failed: %{public}s', JSON.stringify(e));
        }
      });
    };
    try {
      const win = windowStage.getMainWindowSync();
      readSavedFullscreen(this.context).then((full: boolean) => {
        hilog.info(DOMAIN, TAG, 'startup fullscreen saved=%{public}d', full ? 1 : 0);
        applyWindowFullscreen(win, full).then(loadPage).catch(loadPage);
      }).catch(loadPage);
    } catch (e) {
      hilog.error(DOMAIN, TAG, 'getMainWindowSync failed: %{public}s', JSON.stringify(e));
      loadPage();
    }
  }
}
