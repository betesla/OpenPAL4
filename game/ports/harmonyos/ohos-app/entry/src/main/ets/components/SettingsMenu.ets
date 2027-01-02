// 齿轮设置面板（参考 sdl_ohos 的 SettingsMenu）：
// 虚拟按键显示开关、编辑位置、按组大小调节、恢复默认、存档导入/导出入口。
import { DisplayOverride, PadGroup } from '../services/PadSettingsService';

@Component
export struct SettingsMenu {
  @Prop menuOpen: boolean = false;
  @Prop editingKeys: boolean = false;
  @Prop effectiveVisible: boolean = true;
  @Prop hidden: boolean = false;
  @Prop isFullscreen: boolean = false;
  // [PAL4_OHOS 路线] 游戏加速档位：1（不加速）/2/4/8。
  @Prop gameSpeed: number = 1;
  @State private layoutExpanded: boolean = false;
  @State private groupSizes: number[] = [];
  @State private groupDefaults: number[] = [];

  onToggleMenu: () => void = () => {};
  onSetOverride: (value: DisplayOverride) => void = () => {};
  onToggleFullscreen: (value: boolean) => void = () => {};
  onToggleEdit: () => void = () => {};
  onGroupSize: (group: PadGroup, size: number) => void = () => {};
  onResetAll: () => void = () => {};
  onRequestGroupSize: (group: PadGroup) => number = () => 0;
  onRequestGroupDefaultSize: (group: PadGroup) => number = () => 0;
  onOpenSaveManager: () => void = () => {};
  onSetGameSpeed: (level: number) => void = () => {};

  private readonly GROUP_IDS: PadGroup[] = ['move', 'look', 'action', 'combat'];

  aboutToAppear(): void {
    this.syncGroupSizes();
  }

  private syncGroupSizes(): void {
    this.groupSizes = this.GROUP_IDS.map((id: PadGroup): number => this.onRequestGroupSize(id));
    this.groupDefaults = this.GROUP_IDS.map((id: PadGroup): number => this.onRequestGroupDefaultSize(id));
  }

  private groupLabel(id: PadGroup): string {
    if (id === 'move') return '移动圆盘';
    if (id === 'look') return '视角圆盘';
    if (id === 'action') return '确认取消';
    return '战斗按键';
  }

  build() {
    Stack({ alignContent: Alignment.Center }) {
      // 播片期间隐藏齿轮，避免左上角残留图标干扰跳过按钮与沉浸画面。
      if (!this.hidden) {
        Button() {
          Text('⚙').fontSize(22).fontColor('#FFFFFF')
        }
        .width(44).height(44)
        .backgroundColor('#00000000')
        .borderRadius(8)
        .position({ left: 12, top: 6 })
        .zIndex(10)
        .onClick(() => {
          this.syncGroupSizes();
          this.onToggleMenu();
        })
      }

      if (this.menuOpen) {
        // 配置面板居中显示，不遮挡四周的虚拟按键；打开配置页时虚拟按键保持可见，
        // 便于一边调位置/大小一边实时预览效果。
        Scroll() {
          Column() {
            if (this.editingKeys) {
              Text('拖动虚拟按键调整位置')
                .fontSize(11).fontColor('#FFCCCCCC')
                .margin({ bottom: 8 })
              Button('完成编辑')
                .fontSize(12).height(30).width('100%')
                .backgroundColor('#FF4CAF50').borderRadius(6)
                .onClick(() => this.onToggleEdit())
            } else {
              Row() {
                Button(this.effectiveVisible ? '虚拟按键:开' : '虚拟按键:关')
                  .fontSize(11).height(24).width(112)
                  .backgroundColor(this.effectiveVisible ? '#FF4CAF50' : '#FF37474F')
                  .borderRadius(4)
                  .onClick(() => {
                    this.onSetOverride(this.effectiveVisible ? 'hide' : 'show');
                  })
                Button('恢复默认').fontSize(11).height(24).layoutWeight(1)
                  .margin({ left: 8 }).backgroundColor('#FFEF6C00').borderRadius(4)
                  .onClick(() => {
                    this.onResetAll();
                    this.syncGroupSizes();
                  })
              }.width('100%')

              // 全屏切换：沉浸全屏 / 窗口模式，默认按设备形态，手动切换后持久化
              Row() {
                Text('全屏').fontSize(13).fontColor('#FFFFFF').fontWeight(FontWeight.Bold)
                Toggle({ type: ToggleType.Switch, isOn: this.isFullscreen })
                  .width(36).height(20).margin({ left: 8 })
                  .onChange((isOn: boolean) => {
                    if (isOn !== this.isFullscreen) this.onToggleFullscreen(isOn);
                  })
                Blank()
                Text(this.isFullscreen ? '沉浸全屏' : '窗口模式')
                  .fontSize(10).fontColor('#FFAAAAAA')
              }.width('100%').margin({ top: 8 })

              // [PAL4_OHOS 路线] 游戏加速：不加速 / 2× / 4× / 8×，仅影响正常游戏与播片速度，
              // 与顶部「对话加速」独立；档位写入 preferences 并同步给原生帧步进。
              Row() {
                Text('游戏加速').fontSize(13).fontColor('#FFFFFF').fontWeight(FontWeight.Bold).width(64)
                ForEach([1, 2, 4, 8], (level: number) => {
                  Button(level === 1 ? '不加速' : `${level}×`)
                    .fontSize(10).height(24).layoutWeight(1)
                    .padding({ left: 2, right: 2 })
                    .margin({ left: 4 })
                    .backgroundColor(this.gameSpeed === level ? '#FF4CAF50' : '#FF37474F')
                    .borderRadius(4)
                    .onClick(() => this.onSetGameSpeed(level))
                }, (level: number): string => `${level}`)
              }.width('100%').margin({ top: 8 })

              Button('编辑位置')
                .fontSize(11).height(26).width('100%').margin({ top: 8 })
                .backgroundColor('#FF37474F').borderRadius(4)
                .onClick(() => this.onToggleEdit())

              Button(this.layoutExpanded ? '收起大小调节' : '大小调节')
                .fontSize(11).height(26).width('100%').margin({ top: 6 })
                .backgroundColor('#FF37474F').borderRadius(4)
                .onClick(() => {
                  this.layoutExpanded = !this.layoutExpanded;
                  this.syncGroupSizes();
                })

              if (this.layoutExpanded) {
                Column() {
                  ForEach(this.GROUP_IDS, (id: PadGroup, index: number) => {
                    Row() {
                      Text(this.groupLabel(id)).fontSize(11).fontColor('#FFCCCCCC').width(64)
                      Slider({
                        value: this.groupSizes[index] ?? 40,
                        min: 20,
                        max: Math.max(240, this.groupDefaults[index] ?? 40),
                        step: 2
                      })
                        .layoutWeight(1).height(22)
                        .onChange((value: number, mode: SliderChangeMode) => {
                          if (mode === SliderChangeMode.End || mode === SliderChangeMode.Moving) {
                            this.groupSizes[index] = value;
                            this.onGroupSize(id, value);
                          }
                        })
                      Text(`${Math.round(this.groupSizes[index] ?? 40)}`)
                        .fontSize(10).fontColor('#FFAAAAAA').width(28)
                    }.width('100%').height(28)
                  }, (id: PadGroup): string => id)
                }.width('100%')
              }

              Button('游戏存档导入 / 导出 ›')
                .fontSize(11).height(26).width('100%').margin({ top: 8 })
                .backgroundColor('#FF1E5A7A').borderRadius(4)
                .onClick(() => {
                  this.onToggleMenu();
                  this.onOpenSaveManager();
                })
            }
          }
          .padding(12)
          .width(300)
          .backgroundColor('#EE102030')
          .borderRadius(8)
        }
        .width(300)
        .constraintSize({ maxHeight: '86%' })
        .zIndex(9)
      }
    }
    .width('100%')
    .height('100%')
    .hitTestBehavior(HitTestMode.Transparent)
  }
}
