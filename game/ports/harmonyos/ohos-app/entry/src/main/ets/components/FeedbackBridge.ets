// ArkTS <-> native feedback bridge for HarmonyOS.
// libmain.so's UploadGameFeedback runs on a std::async worker thread and hands
// the JSON body to libpal4input.so via a NAPI thread-safe function; this module
// performs the HTTPS POST on the JS thread and reports the server receipt back.
import { http } from '@kit.NetworkKit';
import { BusinessError, deviceInfo } from '@kit.BasicServicesKit';
import { cryptoFramework } from '@kit.CryptoArchitectureKit';
import { util } from '@kit.ArkTS';
import { hilog } from '@kit.PerformanceAnalysisKit';
import pal4Input from 'libpal4input.so';

const DOMAIN: number = 0x0000;
const TAG: string = 'PAL4/Feedback';
const FEEDBACK_URL: string = 'https://pal4.pal4funs.top/v1/game-feedback';
// Domain separation before hashing so the raw ODID is never sent to the server.
const DEVICE_ID_SALT: string = 'openpal4-harmonyos-feedback-v1|';

// Derive a PAL4-specific anonymous tester ID from the device ODID (API 12+,
// no permission required, reset on factory restore). Falls back to the
// app-local persistent random UUID in GameFeedback when ODID is unavailable.
async function applyDerivedDeviceId(): Promise<void> {
  try {
    const odid: string = deviceInfo.ODID;
    if (!odid) {
      hilog.info(DOMAIN, TAG, 'ODID unavailable, using app-local random UUID');
      return;
    }
    const md = cryptoFramework.createMd('SHA256');
    const input: Uint8Array = new util.TextEncoder().encode(DEVICE_ID_SALT + odid);
    await md.update({ data: input });
    const digest = await md.digest();
    const bytes: Uint8Array = digest.data;
    // GameFeedback::ValidId requires a UUID v4 shape; set version/variant bits
    // on the deterministic digest so the derived ID passes protocol validation.
    bytes[6] = (bytes[6] & 0x0f) | 0x40;
    bytes[8] = (bytes[8] & 0x3f) | 0x80;
    const hex: string[] = [];
    for (let i = 0; i < 16; i++) {
      const b: number = bytes[i];
      hex.push((b < 16 ? '0' : '') + b.toString(16));
    }
    const id: string = hex.slice(0, 4).join('') + '-' + hex.slice(4, 6).join('') + '-' +
      hex.slice(6, 8).join('') + '-' + hex.slice(8, 10).join('') + '-' + hex.slice(10, 16).join('');
    pal4Input.setDeviceId(id);
    hilog.info(DOMAIN, TAG, 'derived anonymous feedback device id applied');
  } catch (e) {
    hilog.warn(DOMAIN, TAG, 'derive device id failed: %{public}s', JSON.stringify(e));
  }
}

export function registerFeedbackBridge(onStateChange?: (open: boolean) => void): void {
  void applyDerivedDeviceId();
  const registered: boolean = pal4Input.setFeedbackUploader((body: string): void => {
    const request: http.HttpRequest = http.createHttp();
    request.request(FEEDBACK_URL, {
      method: http.RequestMethod.POST,
      header: {
        'Content-Type': 'application/json',
        'Accept': 'application/json'
      },
      extraData: body,
      connectTimeout: 10000,
      readTimeout: 20000
    }, (error: BusinessError, data: http.HttpResponse) => {
      if (error) {
        hilog.error(DOMAIN, TAG, 'feedback upload failed: %{public}s', JSON.stringify(error));
        pal4Input.feedbackUploadResult(0, 'HTTPS request failed');
      } else {
        const text: string = typeof data.result === 'string' ? data.result.slice(0, 4096) : '';
        hilog.info(DOMAIN, TAG, 'feedback upload status=%{public}d', data.responseCode);
        pal4Input.feedbackUploadResult(data.responseCode, text);
      }
      request.destroy();
    });
  });
  if (onStateChange) {
    pal4Input.setFeedbackStateListener(onStateChange);
  }
  hilog.info(DOMAIN, TAG, 'feedback bridge registered=%{public}s', registered ? 'true' : 'false');
}
