// 虚拟按键覆盖层：WASD 移动圆盘 + 自由视角圆盘 + 确认/取消 + 战斗方向键。
// 位置与大小由 PadSettingsService 的 @Observed 配置驱动，齿轮面板可拖动/缩放/恢复默认。
// OpenPAL4 的场景移动读取 SDL_GetKeyboardState() 的 W/A/S/D 扫描码，
// 通过 NAPI 的 libpal4input.so 同步 SDL3 键盘状态并注入 SDL 键盘事件。
// 自由视角圆盘上报连续 [-1,1] 模拟量，由 libmain 转成 GameCamera::Orbit。
import pal4Input from 'libpal4input.so';
import { PadKeyConfig } from '../services/PadSettingsService';

const KNOB_RATIO: number = 44 / 132;
const DEADZONE_RATIO: number = 12 / 132;
const LIMIT_RATIO: number = 34 / 132;
const CAM_KNOB_RATIO: number = 40 / 116;
const CAM_DEADZONE_RATIO: number = 8 / 116;
const CAM_LIMIT_RATIO: number = 32 / 116;
const CAM_REPORT_INTERVAL_MS: number = 16;

const DIR_NONE: number = 0;
const DIR_UP: number = 1;
const DIR_DOWN: number = 2;
const DIR_LEFT: number = 3;
const DIR_RIGHT: number = 4;

// 编辑模式下全屏拖拽层：手指移出小按键边界后仍持续收到 Move 事件，
// 用全屏容器内的 vp 局部坐标计算增量，可将按键拖到屏幕任意边缘。
@Component
struct PadEditSurface {
  @Link keys: PadKeyConfig[];
  @Prop onlyCombat: boolean = false;
  onMoveKey: (id: string, x: number, y: number) => void = () => {};
  onMoveEnd: () => void = () => {};

  private dragId: string = '';
  private startX: number = 0;
  private startY: number = 0;
  private origX: number = 0;
  private origY: number = 0;

  private isVisibleInLayer(k: PadKeyConfig): boolean {
    if (this.onlyCombat) return k.group === 'combat';
    return k.kind === 'move' || k.kind === 'camera' ||
      (k.kind === 'action' && k.group === 'action');
  }

  private findKey(gx: number, gy: number): PadKeyConfig | undefined {
    for (let i = this.keys.length - 1; i >= 0; i--) {
      const k = this.keys[i];
      if (!this.isVisibleInLayer(k)) continue;
      if (gx >= k.x && gx <= k.x + k.w && gy >= k.y && gy <= k.y + k.h) return k;
    }
    return undefined;
  }

  build() {
    Column() {
    }
    .width('100%')
    .height('100%')
    .backgroundColor('#01000000')
    .onTouch((event: TouchEvent) => {
      // 抬手/取消时 touches 通常为空，必须先清空 dragId，否则下一次在空白处
      // 按下并移动会继续拖动上一枚按键，直到它被 clamp 到屏幕边缘而「拖不动」。
      if (event.type === TouchType.Up || event.type === TouchType.Cancel) {
        if (this.dragId.length > 0) this.onMoveEnd();
        this.dragId = '';
        return;
      }
      const touch = event.touches[0];
      if (!touch) return;
      if (event.type === TouchType.Down) {
        const hit = this.findKey(touch.x, touch.y);
        if (!hit) {
          this.dragId = '';
          return;
        }
        this.dragId = hit.id;
        this.startX = touch.x;
        this.startY = touch.y;
        this.origX = hit.x;
        this.origY = hit.y;
      } else if (event.type === TouchType.Move && this.dragId.length > 0) {
        this.onMoveKey(this.dragId,
          this.origX + (touch.x - this.startX),
          this.origY + (touch.y - this.startY));
      }
    })
  }
}

// 外层定位框架：@ObjectLink 感知 x/y/w/h 原地变化，实时刷新。
// 编辑模式下整棵子树不参与命中测试，由 PadEditSurface 统一接管拖动。
@Component
struct PadFrame {
  @ObjectLink cfg: PadKeyConfig;
  @Prop editing: boolean = false;

  build() {
    Stack() {
      if (this.cfg.kind === 'move') {
        MovePad({ padSize: Math.min(this.cfg.w, this.cfg.h), editing: this.editing })
      } else if (this.cfg.kind === 'camera') {
        CameraPad({ padSize: Math.min(this.cfg.w, this.cfg.h), editing: this.editing })
      } else {
        ActionKey({
          label: this.cfg.label,
          keycode: this.cfg.keycode,
          keyWidth: this.cfg.w,
          keyHeight: this.cfg.h,
          keyRadius: this.cfg.radius,
          minIntervalMs: this.cfg.minIntervalMs,
          editing: this.editing
        })
      }
    }
    .width(this.cfg.w)
    .height(this.cfg.h)
    .position({ x: this.cfg.x, y: this.cfg.y })
    .borderRadius(this.cfg.radius >= 0 ? this.cfg.radius : this.cfg.h / 2)
    .backgroundColor(this.editing ? '#88888888' : '#00000000')
    .border(this.editing ? { width: 2, color: '#FFEF6C00' } : { width: 0, color: '#00000000' })
    .hitTestBehavior(this.editing ? HitTestMode.None : HitTestMode.Default)
  }
}

@Component
struct ActionKey {
  @Prop label: string = '';
  @Prop keycode: number = 0;
  @Prop keyWidth: number = 78;
  @Prop keyHeight: number = 46;
  @Prop keyRadius: number = -1;
  @Prop minIntervalMs: number = 0;
  @Prop editing: boolean = false;
  private pressed: boolean = false;
  private lastActionMs: number = 0;

  aboutToDisappear(): void {
    this.keyUp();
  }

  private keyDown(): void {
    if (this.editing) return;
    const now = Date.now();
    if (this.pressed || (this.minIntervalMs > 0 && now - this.lastActionMs < this.minIntervalMs)) return;
    this.pressed = true;
    this.lastActionMs = now;
    pal4Input.injectKey(this.keycode, true);
  }

  private keyUp(): void {
    if (!this.pressed) return;
    this.pressed = false;
    pal4Input.injectKey(this.keycode, false);
  }

  build() {
    Text(this.label)
      .fontSize(Math.max(10, Math.min(15, Math.round(this.keyHeight * 0.32))))
      .fontWeight(FontWeight.Bold)
      .fontColor('#E6FFFFFF')
      .textAlign(TextAlign.Center)
      .width(this.keyWidth)
      .height(this.keyHeight)
      .borderRadius(this.keyRadius >= 0 ? this.keyRadius : this.keyHeight / 2)
      .backgroundColor(this.editing ? '#66888888' : '#66345678')
      .border({ width: 1, color: '#AAFFFFFF' })
      .onTouch((event: TouchEvent) => {
        if (this.editing) return;
        if (event.type === TouchType.Down) this.keyDown();
        else if (event.type === TouchType.Up || event.type === TouchType.Cancel) this.keyUp();
      })
      // 部分设备会把触摸转成点击，350ms 内与 onTouch 去重
      .onClick(() => {
        if (this.editing || Date.now() - this.lastActionMs < 350) return;
        this.lastActionMs = Date.now();
        this.keyDown();
        this.keyUp();
      })
  }
}

// 自由视角圆盘：连续模拟量驱动相机 yaw/pitch，未按方向不产生任何输入。
@Component
struct CameraPad {
  @Prop padSize: number = 116;
  @Prop editing: boolean = false;
  @State private knobX: number = 0;
  @State private knobY: number = 0;
  private padActive: boolean = false;
  private lastReportMs: number = 0;
  private lastX: number = 0;
  private lastY: number = 0;

  aboutToDisappear(): void {
    this.report(0, 0, true);
  }

  private report(nx: number, ny: number, force: boolean): void {
    const now = Date.now();
    if (!force) {
      if (now - this.lastReportMs < CAM_REPORT_INTERVAL_MS) return;
      if (Math.abs(nx - this.lastX) < 0.02 && Math.abs(ny - this.lastY) < 0.02) return;
    }
    this.lastReportMs = now;
    this.lastX = nx;
    this.lastY = ny;
    pal4Input.injectCamera(nx, ny);
  }

  private handlePadTouch(event: TouchEvent): void {
    if (this.editing) return;
    const touch = event.touches[0];
    if (!touch) return;
    const size = this.padSize;
    const knob = Math.round(size * CAM_KNOB_RATIO);
    const deadzone = size * CAM_DEADZONE_RATIO;
    const limit = size * CAM_LIMIT_RATIO;
    if (event.type === TouchType.Down) {
      this.padActive = true;
    } else if (event.type === TouchType.Up || event.type === TouchType.Cancel) {
      this.padActive = false;
      this.knobX = 0;
      this.knobY = 0;
      this.report(0, 0, true);
      return;
    } else if (event.type !== TouchType.Move || !this.padActive) {
      return;
    }

    const dx = touch.x - size / 2;
    const dy = touch.y - size / 2;
    const dist = Math.sqrt(dx * dx + dy * dy);
    const scale = dist > limit ? limit / dist : 1;
    this.knobX = dx * scale;
    this.knobY = dy * scale;
    if (dist < deadzone) {
      this.report(0, 0, true);
      return;
    }
    const strength = Math.min(1, (dist - deadzone) / (limit - deadzone));
    this.report((dx / dist) * strength, (dy / dist) * strength, false);
  }

  build() {
    Stack() {
      Column() {
        Text('仰').fontSize(10).fontColor('#B3FFFFFF')
      }
      .position({ x: this.padSize / 2 - 7, y: 3 })
      .hitTestBehavior(HitTestMode.Transparent)

      Column() {
        Text('左').fontSize(10).fontColor('#B3FFFFFF')
      }
      .position({ x: 5, y: this.padSize / 2 - 7 })
      .hitTestBehavior(HitTestMode.Transparent)

      Column() {
        Text('俯').fontSize(10).fontColor('#B3FFFFFF')
      }
      .position({ x: this.padSize / 2 - 7, y: this.padSize - 16 })
      .hitTestBehavior(HitTestMode.Transparent)

      Column() {
        Text('右').fontSize(10).fontColor('#B3FFFFFF')
      }
      .position({ x: this.padSize - 15, y: this.padSize / 2 - 7 })
      .hitTestBehavior(HitTestMode.Transparent)

      Column() {
        Text('视角').fontSize(11).fontColor('#99FFFFFF')
      }
      .width(Math.round(this.padSize * CAM_KNOB_RATIO))
      .height(Math.round(this.padSize * CAM_KNOB_RATIO))
      .justifyContent(FlexAlign.Center)
      .borderRadius(Math.round(this.padSize * CAM_KNOB_RATIO / 2))
      .backgroundColor('#CC56788A')
      .border({ width: 1, color: '#CCFFFFFF' })
      .position({
        x: this.padSize / 2 - Math.round(this.padSize * CAM_KNOB_RATIO) / 2 + this.knobX,
        y: this.padSize / 2 - Math.round(this.padSize * CAM_KNOB_RATIO) / 2 + this.knobY
      })
      .hitTestBehavior(HitTestMode.Transparent)
    }
    .width(this.padSize)
    .height(this.padSize)
    .borderRadius(this.padSize / 2)
    .backgroundColor('#4A456778')
    .border({ width: 1, color: '#AAFFFFFF' })
    .onTouch((event: TouchEvent) => { this.handlePadTouch(event); })
  }
}

// WASD 圆盘摇杆：按主轴判定四方向，持续 holdKey 保活键盘状态。
@Component
struct MovePad {
  @Prop padSize: number = 132;
  @Prop editing: boolean = false;
  @State private knobX: number = 0;
  @State private knobY: number = 0;
  private padActive: boolean = false;
  private activeDir: number = DIR_NONE;
  private holdTimer: number = -1;

  aboutToDisappear(): void {
    this.stopHoldTimer();
    this.releaseDir();
  }

  private stopHoldTimer(): void {
    if (this.holdTimer >= 0) {
      clearInterval(this.holdTimer);
      this.holdTimer = -1;
    }
  }

  private dirKey(dir: number): number {
    if (dir === DIR_UP) return 119;     // SDLK_W
    if (dir === DIR_DOWN) return 115;   // SDLK_S
    if (dir === DIR_LEFT) return 97;    // SDLK_A
    if (dir === DIR_RIGHT) return 100;  // SDLK_D
    return 0;
  }

  private releaseDir(): void {
    if (this.activeDir !== DIR_NONE) {
      pal4Input.injectKey(this.dirKey(this.activeDir), false);
      this.activeDir = DIR_NONE;
    }
    this.stopHoldTimer();
  }

  private setDir(dir: number): void {
    if (this.activeDir === dir) return;
    this.releaseDir();
    this.activeDir = dir;
    if (dir === DIR_NONE) return;
    pal4Input.injectKey(this.dirKey(dir), true);
    this.holdTimer = setInterval(() => {
      if (this.activeDir !== DIR_NONE) {
        pal4Input.holdKey(this.dirKey(this.activeDir), true);
      }
    }, 120);
  }

  private handlePadTouch(event: TouchEvent): void {
    if (this.editing) return;
    const touch = event.touches[0];
    if (!touch) return;
    const size = this.padSize;
    const knob = Math.round(size * KNOB_RATIO);
    const deadzone = size * DEADZONE_RATIO;
    const limit = size * LIMIT_RATIO;
    if (event.type === TouchType.Down) {
      this.padActive = true;
    } else if (event.type === TouchType.Up || event.type === TouchType.Cancel) {
      this.padActive = false;
      this.knobX = 0;
      this.knobY = 0;
      this.setDir(DIR_NONE);
      return;
    } else if (event.type !== TouchType.Move || !this.padActive) {
      return;
    }

    const dx = touch.x - size / 2;
    const dy = touch.y - size / 2;
    const dist = Math.sqrt(dx * dx + dy * dy);
    const scale = dist > limit ? limit / dist : 1;
    this.knobX = dx * scale;
    this.knobY = dy * scale;

    if (dist < deadzone) {
      this.setDir(DIR_NONE);
      return;
    }
    const dir = Math.abs(dx) > Math.abs(dy)
      ? (dx > 0 ? DIR_RIGHT : DIR_LEFT)
      : (dy > 0 ? DIR_DOWN : DIR_UP);
    this.setDir(dir);
  }

  build() {
    Stack() {
      Column() {
        Text('W').fontSize(11).fontColor('#B3FFFFFF')
      }
      .position({ x: this.padSize / 2 - 8, y: 4 })
      .hitTestBehavior(HitTestMode.Transparent)

      Column() {
        Text('A').fontSize(11).fontColor('#B3FFFFFF')
      }
      .position({ x: 6, y: this.padSize / 2 - 8 })
      .hitTestBehavior(HitTestMode.Transparent)

      Column() {
        Text('S').fontSize(11).fontColor('#B3FFFFFF')
      }
      .position({ x: this.padSize / 2 - 8, y: this.padSize - 18 })
      .hitTestBehavior(HitTestMode.Transparent)

      Column() {
        Text('D').fontSize(11).fontColor('#B3FFFFFF')
      }
      .position({ x: this.padSize - 16, y: this.padSize / 2 - 8 })
      .hitTestBehavior(HitTestMode.Transparent)

      Column() {
        Text('移动').fontSize(11).fontColor('#99FFFFFF')
      }
      .width(Math.round(this.padSize * KNOB_RATIO))
      .height(Math.round(this.padSize * KNOB_RATIO))
      .justifyContent(FlexAlign.Center)
      .borderRadius(Math.round(this.padSize * KNOB_RATIO / 2))
      .backgroundColor('#CC456788')
      .border({ width: 1, color: '#CCFFFFFF' })
      .position({
        x: this.padSize / 2 - Math.round(this.padSize * KNOB_RATIO) / 2 + this.knobX,
        y: this.padSize / 2 - Math.round(this.padSize * KNOB_RATIO) / 2 + this.knobY
      })
      .hitTestBehavior(HitTestMode.Transparent)
    }
    .width(this.padSize)
    .height(this.padSize)
    .borderRadius(this.padSize / 2)
    .backgroundColor('#4A345678')
    .border({ width: 1, color: '#AAFFFFFF' })
    .onTouch((event: TouchEvent) => { this.handlePadTouch(event); })
  }
}

@Component
export struct VirtualPad {
  @Link keys: PadKeyConfig[];
  @Prop editing: boolean = false;
  onMoveKey: (id: string, x: number, y: number) => void = () => {};
  onMoveEnd: () => void = () => {};

  build() {
    Stack() {
      ForEach(this.keys, (cfg: PadKeyConfig) => {
        if (cfg.kind === 'move' || cfg.kind === 'camera' ||
            (cfg.kind === 'action' && cfg.group === 'action')) {
          PadFrame({ cfg: cfg, editing: this.editing })
        }
      }, (cfg: PadKeyConfig): string => cfg.id)
      if (this.editing) {
        PadEditSurface({
          keys: $keys,
          onlyCombat: false,
          onMoveKey: this.onMoveKey,
          onMoveEnd: this.onMoveEnd
        })
      }
    }
    .width('100%')
    .height('100%')
    .hitTestBehavior(HitTestMode.Transparent)
  }
}

// 战斗专用虚拟按键：左下四方向十字键 + 右手边确认 / 取消键。
// 战斗输入由 OriginalUiKey(SDL_keycode) 直连 ui.DispatchCombatKey：
//   UP/DOWN/LEFT/RIGHT -> 200/208/203/205，SPACE -> 28（确认），ESCAPE -> 1（取消）。
@Component
export struct CombatPad {
  @Link keys: PadKeyConfig[];
  @Prop editing: boolean = false;
  onMoveKey: (id: string, x: number, y: number) => void = () => {};
  onMoveEnd: () => void = () => {};

  build() {
    Stack() {
      ForEach(this.keys, (cfg: PadKeyConfig) => {
        if (cfg.group === 'combat') {
          PadFrame({ cfg: cfg, editing: this.editing })
        }
      }, (cfg: PadKeyConfig): string => cfg.id)
      if (this.editing) {
        PadEditSurface({
          keys: $keys,
          onlyCombat: true,
          onMoveKey: this.onMoveKey,
          onMoveEnd: this.onMoveEnd
        })
      }
    }
    .width('100%')
    .height('100%')
    .hitTestBehavior(HitTestMode.Transparent)
  }
}
