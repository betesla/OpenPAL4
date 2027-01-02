// [PAL4_OHOS 诊断] 沙盒输入日志与导出服务。
// C++ 层 pal4_input.cpp 记录原生 ESC 过滤器、injectKey、鼠标边沿与 UI 状态，
// ArkTS 层记录 onKeyEvent / onBackPress，两者共用同一毫秒时间戳时间线。
import { common } from '@kit.AbilityKit';
import { fileIo as fs, picker } from '@kit.CoreFileKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import pal4Input from 'libpal4input.so';

const DOMAIN: number = 0x0000;
const TAG: string = 'PAL4/InputLog';
const CHUNK: number = 64 * 1024;

export class InputLogService {
  private static path: string = '';
  private static initialized: boolean = false;

  static init(ctx: common.UIAbilityContext): void {
    if (InputLogService.initialized) return;
    InputLogService.initialized = true;
    const dir: string = ctx.filesDir + '/logs';
    try {
      if (!fs.accessSync(dir)) fs.mkdirSync(dir, true);
    } catch (e) {
      hilog.error(DOMAIN, TAG, 'mkdir failed: %{public}s', `${e}`);
    }
    InputLogService.path = dir + '/input.log';
    try {
      pal4Input.setLogFile(InputLogService.path);
    } catch (e) {
      hilog.error(DOMAIN, TAG, 'setLogFile failed: %{public}s', `${e}`);
    }
    InputLogService.append('ARKTS session start');
  }

  static append(line: string): void {
    if (InputLogService.path.length === 0) return;
    try {
      pal4Input.appendLog(line);
    } catch (e) {
      hilog.error(DOMAIN, TAG, 'appendLog failed: %{public}s', `${e}`);
    }
  }

  static clear(): boolean {
    try {
      const ok: boolean = pal4Input.clearLog();
      InputLogService.append('ARKTS log cleared');
      return ok;
    } catch (e) {
      hilog.error(DOMAIN, TAG, 'clearLog failed: %{public}s', `${e}`);
      return false;
    }
  }

  static sizeText(): string {
    if (InputLogService.path.length === 0 || !fs.accessSync(InputLogService.path)) return '暂无日志';
    try {
      const size: number = fs.statSync(InputLogService.path).size;
      return size >= 1024 ? `日志 ${(size / 1024).toFixed(1)} KB` : `日志 ${size} B`;
    } catch (e) {
      return '暂无日志';
    }
  }

  static async exportLog(ctx: common.UIAbilityContext, onStatus: (msg: string) => void): Promise<boolean> {
    if (InputLogService.path.length === 0 || !fs.accessSync(InputLogService.path)) {
      onStatus('暂无输入日志可导出');
      return false;
    }
    const name: string = 'PAL4_input_log_' + InputLogService.stamp() + '.txt';
    try {
      const saveOptions = new picker.DocumentSaveOptions();
      saveOptions.newFileNames = [name];
      const docPicker = new picker.DocumentViewPicker(ctx);
      const destUris: string[] = await docPicker.save(saveOptions);
      if (!destUris || destUris.length === 0) {
        onStatus('未选择导出位置');
        return false;
      }
      onStatus('正在导出 ' + name + ' ...');
      const ok: boolean = await InputLogService.copyToUri(InputLogService.path, destUris[0]);
      onStatus(ok ? `导出完成：${name}` : '导出失败：' + name);
      return ok;
    } catch (e) {
      hilog.error(DOMAIN, TAG, 'exportLog failed: %{public}s', `${e}`);
      onStatus('导出异常：' + `${e}`);
      return false;
    }
  }

  private static async copyToUri(sourcePath: string, destUri: string): Promise<boolean> {
    let srcFd: number = -1;
    let dstFd: number = -1;
    try {
      const src = fs.openSync(sourcePath, fs.OpenMode.READ_ONLY);
      srcFd = src.fd;
      const dst = fs.openSync(destUri, fs.OpenMode.WRITE_ONLY | fs.OpenMode.TRUNC);
      dstFd = dst.fd;
      const buf = new ArrayBuffer(CHUNK);
      const total: number = fs.statSync(sourcePath).size;
      let copied: number = 0;
      while (copied < total) {
        const read: number = fs.readSync(srcFd, buf, { offset: copied, length: CHUNK });
        if (read <= 0) break;
        fs.writeSync(dstFd, buf, { offset: copied, length: read });
        copied += read;
      }
      return copied === total;
    } catch (e) {
      hilog.error(DOMAIN, TAG, 'copyToUri failed: %{public}s', `${e}`);
      return false;
    } finally {
      if (srcFd >= 0) { try { fs.closeSync(srcFd); } catch (e) { /* 忽略 */ } }
      if (dstFd >= 0) { try { fs.closeSync(dstFd); } catch (e) { /* 忽略 */ } }
    }
  }

  private static stamp(): string {
    const d = new Date();
    const pad = (n: number): string => n < 10 ? '0' + n : String(n);
    return `${d.getFullYear()}${pad(d.getMonth() + 1)}${pad(d.getDate())}_` +
      `${pad(d.getHours())}${pad(d.getMinutes())}${pad(d.getSeconds())}`;
  }
}
