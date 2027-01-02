// 虚拟按键布局配置服务（参考 sdl_ohos 的 PadSettingsService）：
// 每次按键位置/大小变化都原地修改 @Observed 元素属性并持久化到 preferences，
// @Link + @ObjectLink 保证齿轮调节实时生效，不重建节点。
import { common } from '@kit.AbilityKit';
import { preferences } from '@kit.ArkData';
import { deviceInfo } from '@kit.BasicServicesKit';
import { readSavedFullscreen } from './FullscreenService';

const STORE_NAME: string = 'pal4_pad_settings';
const KEY_LAYOUT_VER: string = 'layout_version';
const LAYOUT_VERSION: number = 6;

export type PadKind = 'move' | 'camera' | 'action' | 'combatDir';
export type PadGroup = 'move' | 'look' | 'action' | 'combat';
export type DisplayOverride = 'none' | 'show' | 'hide';

@Observed
export class PadKeyConfig {
  id: string = '';
  label: string = '';
  kind: PadKind = 'action';
  group: PadGroup = 'action';
  keycode: number = 0;
  minIntervalMs: number = 0;
  x: number = 0;
  y: number = 0;
  w: number = 0;
  h: number = 0;
  radius: number = -1;
  constructor() {}
}

export class PadSettingsService {
  private static instance: PadSettingsService = new PadSettingsService();
  private store: preferences.Preferences | undefined = undefined;
  private screenW: number = 1180;
  private screenH: number = 790;
  private keys: PadKeyConfig[] = [];
  private userOverride: DisplayOverride = 'none';
  private fullscreen: boolean = true;

  static Instance(): PadSettingsService {
    return PadSettingsService.instance;
  }

  async init(context: common.UIAbilityContext, screenW: number, screenH: number): Promise<void> {
    this.screenW = screenW > 0 ? screenW : 1180;
    this.screenH = screenH > 0 ? screenH : 790;
    this.store = await preferences.getPreferences(context, STORE_NAME);
    const savedVer: number = this.store.getSync(KEY_LAYOUT_VER, 0) as number;
    const layoutKey: string = 'layout_' + deviceInfo.deviceType;
    if (savedVer !== LAYOUT_VERSION) {
      this.keys = defaultLayout(this.screenW, this.screenH);
      this.store.putSync(KEY_LAYOUT_VER, LAYOUT_VERSION);
      this.store.putSync(layoutKey, JSON.stringify(this.keys));
      this.store.flush();
    } else {
      const layoutJson: string = this.store.getSync(layoutKey, '') as string;
      if (layoutJson.length > 0) {
        try {
          const loaded = JSON.parse(layoutJson) as PadKeyConfig[];
          if (Array.isArray(loaded) && loaded.length > 0) this.keys = this.normalizeKeys(loaded);
        } catch (e) { /* 坏数据保留默认布局 */ }
      }
    }
    if (this.keys.length === 0) this.keys = defaultLayout(this.screenW, this.screenH);
    const override: string = this.store.getSync('user_override', 'none') as string;
    this.userOverride = override === 'show' || override === 'hide' ? override as DisplayOverride : 'none';
    this.fullscreen = await readSavedFullscreen(context);
    this.clampKeysToScreen();
  }

  private normalizeKeys(loaded: PadKeyConfig[]): PadKeyConfig[] {
    const defaults = defaultLayout(this.screenW, this.screenH);
    const result: PadKeyConfig[] = [];
    for (const raw of loaded) {
      const def = defaults.find((d: PadKeyConfig): boolean => d.id === raw.id);
      if (!def) continue;
      const key = new PadKeyConfig();
      key.id = def.id;
      key.label = def.label;
      key.kind = def.kind;
      key.group = def.group;
      key.keycode = def.keycode;
      key.minIntervalMs = def.minIntervalMs;
      key.radius = def.radius;
      key.x = raw.x;
      key.y = raw.y;
      key.w = raw.w > 0 ? raw.w : def.w;
      key.h = raw.h > 0 ? raw.h : def.h;
      result.push(key);
    }
    for (const def of defaults) {
      if (!result.some((k: PadKeyConfig): boolean => k.id === def.id)) result.push(def);
    }
    return result;
  }

  private clampKeysToScreen(): void {
    for (const key of this.keys) {
      key.x = Math.max(0, Math.min(key.x, this.screenW - key.w));
      key.y = Math.max(0, Math.min(key.y, this.screenH - key.h));
    }
  }

  getKeys(): PadKeyConfig[] { return this.keys; }
  getUserOverride(): DisplayOverride { return this.userOverride; }
  setUserOverride(value: DisplayOverride): void {
    this.userOverride = value;
    if (this.store) {
      this.store.putSync('user_override', value);
      this.store.flush();
    }
  }
  isVisible(hasKeyboard: boolean): boolean {
    if (this.userOverride === 'show') return true;
    if (this.userOverride === 'hide') return false;
    return !hasKeyboard;
  }

  moveKey(id: string, x: number, y: number, persist: boolean = true): void {
    const key = this.keys.find((k: PadKeyConfig): boolean => k.id === id);
    if (!key) return;
    key.x = Math.round(Math.max(0, Math.min(x, this.screenW - key.w)));
    key.y = Math.round(Math.max(0, Math.min(y, this.screenH - key.h)));
    if (persist) this.persistLayout();
  }

  saveLayout(): void {
    this.persistLayout();
  }

  // [PAL4_OHOS 路线] 齿轮页游戏加速档位：1（不加速）/2/4/8，默认不加速。
  getGameSpeed(): number {
    if (!this.store) return 1;
    const saved: number = this.store.getSync('game_speed', 1) as number;
    return saved === 2 || saved === 4 || saved === 8 ? saved : 1;
  }
  setGameSpeed(value: number): void {
    const valid: number = value === 2 || value === 4 || value === 8 ? value : 1;
    if (this.store) {
      this.store.putSync('game_speed', valid);
      this.store.flush();
    }
  }

  getFullscreen(): boolean { return this.fullscreen; }
  setFullscreen(value: boolean): void {
    this.fullscreen = value;
    if (this.store) {
      this.store.putSync('fullscreen', value);
      this.store.flush();
    }
  }

  /** 全屏/窗口切换或拖动缩放后，按新旧窗口尺寸等比缩放虚拟按键布局并持久化 */
  scaleLayoutToScreen(oldW: number, oldH: number, newW: number, newH: number): void {
    if (oldW <= 0 || oldH <= 0 || newW <= 0 || newH <= 0) return;
    const rx: number = newW / oldW;
    const ry: number = newH / oldH;
    const rs: number = Math.min(rx, ry);
    for (const key of this.keys) {
      key.x = Math.round(key.x * rx);
      key.y = Math.round(key.y * ry);
      key.w = Math.round(key.w * rs);
      key.h = Math.round(key.h * rs);
      if (key.radius > 0) key.radius = Math.round(key.radius * rs);
    }
    this.screenW = newW;
    this.screenH = newH;
    this.clampKeysToScreen();
    this.persistLayout();
  }

  setGroupSize(group: PadGroup, size: number): void {
    const defaults = defaultLayout(this.screenW, this.screenH);
    for (const key of this.keys) {
      if (key.group !== group) continue;
      const def = defaults.find((d: PadKeyConfig): boolean => d.id === key.id);
      if (!def) continue;
      const ratio = size / def.w;
      key.w = Math.round(def.w * ratio);
      key.h = Math.round(def.h * ratio);
      if (key.radius > 0) key.radius = Math.round(key.radius * ratio);
    }
    this.clampKeysToScreen();
    this.persistLayout();
  }

  getGroupSize(group: PadGroup): number {
    const key = this.keys.find((k: PadKeyConfig): boolean => k.group === group);
    return key ? key.w : 40;
  }

  getGroupDefaultSize(group: PadGroup): number {
    const key = defaultLayout(this.screenW, this.screenH)
      .find((d: PadKeyConfig): boolean => d.group === group);
    return key ? key.w : 40;
  }

  resetLayout(): void {
    // 原地更新 @Observed 元素属性，保持数组与元素引用不变，@Link 立即刷新。
    const defaults = defaultLayout(this.screenW, this.screenH);
    for (const def of defaults) {
      const cur = this.keys.find((k: PadKeyConfig): boolean => k.id === def.id);
      if (!cur) {
        this.keys.push(def);
        continue;
      }
      cur.x = def.x;
      cur.y = def.y;
      cur.w = def.w;
      cur.h = def.h;
      cur.radius = def.radius;
    }
    this.clampKeysToScreen();
    this.persistLayout();
  }

  private persistLayout(): void {
    if (this.store) {
      const layoutKey: string = 'layout_' + deviceInfo.deviceType;
      this.store.putSync(layoutKey, JSON.stringify(this.keys));
      this.store.flush();
    }
  }
}

const SDLK_SPACE: number = 32;
const SDLK_ESCAPE: number = 27;
const SDLK_RIGHT: number = 0x4000004f;
const SDLK_LEFT: number = 0x40000050;
const SDLK_DOWN: number = 0x40000051;
const SDLK_UP: number = 0x40000052;

export function defaultLayout(screenW: number, screenH: number): PadKeyConfig[] {
  const w = screenW > 0 ? screenW : 1180;
  const h = screenH > 0 ? screenH : 790;
  const mk = (id: string, label: string, kind: PadKind, group: PadGroup,
              keycode: number, x: number, y: number, wSize: number, hSize: number,
              radius: number = -1, minIntervalMs: number = 0): PadKeyConfig => {
    const k = new PadKeyConfig();
    k.id = id;
    k.label = label;
    k.kind = kind;
    k.group = group;
    k.keycode = keycode;
    k.x = Math.round(x);
    k.y = Math.round(y);
    k.w = Math.round(wSize);
    k.h = Math.round(hSize);
    k.radius = radius;
    k.minIntervalMs = minIntervalMs;
    return k;
  };

  const moveSize = 132;
  const camSize = 116;
  const actW = 78;
  const actH = 46;
  const combatSize = 50;
  const midY = Math.round((h - camSize) / 2);
  const actY = Math.round((h - actH * 2 - 10) / 2);
  const combatX = 18;
  const combatY = Math.round(h - 18 - 160);

  return [
    // 左上角 12,6 处为齿轮设置按钮，移动圆盘下移避让。
    mk('move', '移动', 'move', 'move', 0, 18, 62, moveSize, moveSize),
    mk('camera', '视角', 'camera', 'look', 0, w - 18 - actW - 12 - camSize, midY, camSize, camSize),
    mk('confirm', '确认', 'action', 'action', SDLK_SPACE, w - 18 - actW, actY, actW, actH),
    mk('cancel', '取消', 'action', 'action', SDLK_ESCAPE, w - 18 - actW, actY + actH + 10, actW, actH, -1, 250),

    mk('combatUp', '↑', 'combatDir', 'combat', SDLK_UP, combatX + 55, combatY, combatSize, combatSize, 12),
    mk('combatLeft', '←', 'combatDir', 'combat', SDLK_LEFT, combatX, combatY + 55, combatSize, combatSize, 12),
    mk('combatRight', '→', 'combatDir', 'combat', SDLK_RIGHT, combatX + 110, combatY + 55, combatSize, combatSize, 12),
    mk('combatDown', '↓', 'combatDir', 'combat', SDLK_DOWN, combatX + 55, combatY + 110, combatSize, combatSize, 12),
    mk('combatConfirm', '确认', 'action', 'combat', SDLK_SPACE, w - 18 - actW, h - 18 - actH * 2 - 10, actW, actH),
    mk('combatCancel', '取消', 'action', 'combat', SDLK_ESCAPE, w - 18 - actW, h - 18 - actH, actW, actH, -1, 250)
  ];
}
