// 游戏存档导入 / 导出面板（参考 sdl_ohos 的 SaveManagerView / DocManagerView）：
// 按「槽位」成套显示/勾选 .dat + .png；导出打包为单个 ZIP 一次选择；
// 导入支持 ZIP 或散装成套文件，并展示成套校验与重名处理结果。
// 独立全屏遮罩用 HitTestMode.Block 屏蔽底层游戏输入，面板本身保持默认命中方式。
import { common } from '@kit.AbilityKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import { ConflictPolicy, ImportReport, SaveSlot, SaveManagerService } from '../services/SaveManagerService';

const DOMAIN = 0x0000;
const TAG = 'PAL4/Saves';

@Component
export struct SaveManagerView {
  @Prop @Watch('onVisibleChange') visible: boolean = false;
  @State private slots: SaveSlot[] = [];
  @State private selected: string[] = [];
  @State private policy: ConflictPolicy = 'rename';
  @State private warnings: string[] = [];
  @State private status: string = '';
  @State private busy: boolean = false;
  private service: SaveManagerService | null = null;
  onClose: () => void = () => {};

  aboutToAppear(): void {
    const ctx = getContext(this) as common.UIAbilityContext;
    this.service = new SaveManagerService(ctx.filesDir);
    this.refresh();
  }

  private onVisibleChange(): void {
    if (this.visible) this.refresh();
  }

  private refresh(): void {
    if (!this.service) return;
    this.slots = this.service.listSlots();
    this.selected = [];
    if (this.status.length === 0) this.status = `存档目录：${this.service.getSaveDir()}`;
  }

  private policyLabel(): string {
    if (this.policy === 'rename') return '自动改名';
    if (this.policy === 'overwrite') return '覆盖';
    return '跳过';
  }

  private async doImport(): Promise<void> {
    if (!this.service || this.busy) return;
    const ctx = getContext(this) as common.UIAbilityContext;
    this.busy = true;
    this.status = '等待选择存档包或成套文件 ...';
    try {
      const report: ImportReport = await this.service.importSaves(ctx, this.policy,
        (msg: string) => { this.status = msg; });
      this.warnings = report.warnings.slice(0, 20);
      this.refresh();
    } catch (e) {
      this.status = '导入异常：' + `${e}`;
      hilog.error(DOMAIN, TAG, 'import exception: %{public}s', `${e}`);
    } finally {
      this.busy = false;
    }
  }

  private async doExport(): Promise<void> {
    if (!this.service || this.busy || this.selected.length === 0) return;
    const ctx = getContext(this) as common.UIAbilityContext;
    this.busy = true;
    try {
      await this.service.exportSaves(ctx, this.selected, (msg: string) => { this.status = msg; });
    } catch (e) {
      this.status = '导出异常：' + `${e}`;
      hilog.error(DOMAIN, TAG, 'export exception: %{public}s', `${e}`);
    } finally {
      this.busy = false;
    }
  }

  build() {
    if (this.visible) {
      Stack({ alignContent: Alignment.Center }) {
        // 单独的全屏遮罩拦截底层游戏输入；Block 若放在父 Stack 上会连面板按钮一起屏蔽。
        Column()
          .width('100%')
          .height('100%')
          .backgroundColor('#99000000')
          .hitTestBehavior(HitTestMode.Block)

        Column() {
          Row() {
            Text('游戏存档导入 / 导出').fontSize(16).fontColor('#FFFFFF').fontWeight(FontWeight.Bold)
            Blank()
            Button('关闭').fontSize(11).height(26).backgroundColor('#FF37474F').borderRadius(4)
              .onClick(() => this.onClose())
          }.width('100%').margin({ bottom: 8 })

          Row() {
            Text('重名处理：').fontSize(11).fontColor('#FFCCCCCC')
            Button('自动改名')
              .fontSize(10).height(24).layoutWeight(1)
              .backgroundColor(this.policy === 'rename' ? '#FF4CAF50' : '#FF37474F')
              .borderRadius(4)
              .onClick(() => { this.policy = 'rename'; })
            Button('覆盖')
              .fontSize(10).height(24).layoutWeight(1).margin({ left: 4 })
              .backgroundColor(this.policy === 'overwrite' ? '#FF4CAF50' : '#FF37474F')
              .borderRadius(4)
              .onClick(() => { this.policy = 'overwrite'; })
            Button('跳过')
              .fontSize(10).height(24).layoutWeight(1).margin({ left: 4 })
              .backgroundColor(this.policy === 'skip' ? '#FF4CAF50' : '#FF37474F')
              .borderRadius(4)
              .onClick(() => { this.policy = 'skip'; })
          }.width('100%')

          Row() {
            Button(this.busy ? '处理中...' : '导入存档')
              .fontSize(12).height(30).layoutWeight(1)
              .backgroundColor('#FF1E5A7A').borderRadius(4)
              .onClick(() => { void this.doImport(); })
            Button(`导出选中 (${this.selected.length})`)
              .fontSize(12).height(30).layoutWeight(1).margin({ left: 8 })
              .backgroundColor(this.selected.length > 0 ? '#FF4CAF50' : '#FF555555')
              .borderRadius(4)
              .onClick(() => { void this.doExport(); })
          }.width('100%').margin({ top: 8 })

          Row() {
            Button('全选').fontSize(10).height(22).backgroundColor('#FF455A64').borderRadius(4)
              .onClick(() => {
                const all: string[] = [];
                for (const s of this.slots) all.push(s.slot);
                this.selected = all;
              })
            Button('清空').fontSize(10).height(22).margin({ left: 6 })
              .backgroundColor('#FF455A64').borderRadius(4)
              .onClick(() => { this.selected = []; })
            Text(`成套导出为 ZIP · 当前：${this.policyLabel()}`)
              .fontSize(9).fontColor('#FFAAAAAA').layoutWeight(1).margin({ left: 8 })
          }.width('100%').margin({ top: 6 })

          Text(this.status).fontSize(10).fontColor('#FFCCCCCC').margin({ top: 6 })
            .textAlign(TextAlign.Start).width('100%')

          Scroll() {
            Column() {
              if (this.slots.length === 0) {
                Text('当前没有存档文件，可导入 ZIP 存档包或 PC 端成套的 0.dat / 0.png')
                  .fontSize(11).fontColor('#FFAAAAAA').margin({ top: 16 })
              } else {
                ForEach(this.slots, (item: SaveSlot) => {
                  Row() {
                    Checkbox()
                      .select(this.selected.indexOf(item.slot) >= 0)
                      .width(18).height(18)
                      .onChange((checked: boolean) => {
                        if (checked) {
                          if (this.selected.indexOf(item.slot) < 0) this.selected.push(item.slot);
                        } else {
                          const idx = this.selected.indexOf(item.slot);
                          if (idx >= 0) this.selected.splice(idx, 1);
                        }
                        this.selected = this.selected.slice();
                      })
                    Column() {
                      Text(`槽位 ${item.slot}`).fontSize(12).fontColor('#FFFFFF')
                      Row() {
                        Text(item.dat !== null
                          ? `${item.slot}.dat (${Math.round(item.dat.size / 1024)} KB)`
                          : `缺 ${item.slot}.dat`)
                          .fontSize(9).fontColor(item.dat !== null ? '#FFAAAAAA' : '#FFFF8A80')
                        Text('  ').fontSize(9)
                        Text(item.png !== null
                          ? `${item.slot}.png (${Math.round(item.png.size / 1024)} KB)`
                          : `缺 ${item.slot}.png`)
                          .fontSize(9).fontColor(item.png !== null ? '#FFAAAAAA' : '#FFFF8A80')
                      }
                    }.layoutWeight(1).alignItems(HorizontalAlign.Start)
                  }.width('100%').height(40).alignItems(VerticalAlign.Center)
                }, (item: SaveSlot): string => item.slot)
              }
            }
            .width('100%')
          }
          .width('100%')
          .height(240)
          .margin({ top: 8 })

          if (this.warnings.length > 0) {
            Scroll() {
              Column() {
                ForEach(this.warnings, (warn: string, idx: number) => {
                  Text(warn).fontSize(9).fontColor('#FFFFCC80').width('100%')
                    .margin({ bottom: 2 })
                }, (warn: string, idx: number): string => idx + '_' + warn)
              }.width('100%').alignItems(HorizontalAlign.Start)
            }
            .width('100%')
            .height(64)
            .margin({ top: 6 })
            .backgroundColor('#55202020')
            .borderRadius(4)
          }
        }
        .padding(14)
        .width(380)
        .constraintSize({ maxHeight: '88%' })
        .backgroundColor('#EE102030')
        .borderRadius(10)
      }
      .width('100%')
      .height('100%')
    }
  }
}
