// Steam3 authentication: QR / credentials + Steam Guard + persistent refresh token.
import { common } from '@kit.AbilityKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import { PbReader, PbWriter, hexOf, utf8Decode } from './SteamProto';
import { rsaPkcs1EncryptBase64, utf8, randomBytes } from './SteamCrypto';
import { EMsg, PROTOCOL_VERSION, SteamCmClient } from './SteamCm';
import { SteamCredential, SteamLoginStore } from './SteamLoginStore';

const DOMAIN: number = 0x0000;
const TAG: string = 'PAL4/SteamAuth';
const DEVICE_NAME: string = 'OpenPAL4 HarmonyOS';
// [PAL4_OHOS 修复] device_details.platform_type 属于 EAuthTokenPlatformType
// (Unknown=0, SteamClient=1, WebBrowser=2, MobileApp=3, PAT=4)，
// 之前误填 Android 平台号 8 属于非法枚举值，可能导致认证 RPC 返回 InvalidParams。
const PLATFORM_STEAM_CLIENT: number = 1;
const OS_ANDROID_9: number = -496;

export interface SteamAuthPrompts {
  qr(url: string): void;
  status(message: string): void;
  guardCode(type: number, retry: boolean): Promise<string>;
  rememberFailed(): void;
}

export interface SteamLoginOptions {
  remember: boolean;
  username: string;
  password: string;
  useQr: boolean;
}

function needsNewLogin(result: number): boolean {
  // EResult 官方枚举：InvalidPassword=5, InvalidParam=8, InvalidSignature=9,
  // AccessDenied=15, Revoked=26, Expired=27, AccountLogonDenied=34, AccountLoginDeniedNeedTwoFactor=35。
  // 注意：7 是 InvalidProtocolVer（协议版本错误），不是令牌失效，绝不能因此清除已保存的令牌。
  return result === 5 || result === 8 || result === 9 || result === 15 ||
    result === 26 || result === 27 || result === 34 || result === 35;
}

function waitSeconds(seconds: number): Promise<void> {
  return new Promise<void>((resolve) => setTimeout(resolve, Math.max(1, seconds) * 1000));
}

export class SteamAuth {
  private cm: SteamCmClient;
  private store: SteamLoginStore;
  private authed: boolean = false;
  private savedFailures: number = 0;
  private machineId: Uint8Array;

  constructor(cm: SteamCmClient, ctx: common.UIAbilityContext) {
    this.cm = cm;
    this.store = new SteamLoginStore(ctx);
    const seed = randomBytes(16);
    // A stable per-install machine id is optional; this satisfies CM's login field shape.
    this.machineId = seed;
  }

  isAuthed(): boolean {
    return this.authed;
  }

  async clearSavedLogin(): Promise<void> {
    await this.store.remove();
  }

  async login(options: SteamLoginOptions, prompts: SteamAuthPrompts): Promise<string> {
    const saved = options.remember ? await this.store.load() : null;
    let credential: SteamCredential;
    if (saved) {
      prompts.status('正在恢复 Steam 登录…');
      credential = saved;
    } else {
      prompts.status('正在等待 Steam 身份验证…');
      credential = await this.freshLogin(options, prompts);
      if (options.remember) {
        try {
          // [PAL4_OHOS 修复] 只持久化 refresh_token，短期 access_token 仅本次使用。
          await this.store.save({ account: credential.account, token: credential.token });
        } catch (_) {
          prompts.rememberFailed();
        }
      }
    }
    prompts.status('正在登录 Steam…');
    // [PAL4_OHOS 修复] Steam 的 CMsgClientLogon.access_token 字段实际要传 refresh_token
    // (PollAuthSessionStatus field 3，JWT iss=steam 且 aud 含 client)，不是 field 4 的短期
    // WebAPI access_token；且 account_name 仍必须一并提交（对齐 SteamKit2 SteamUser.LogOn）。
    const logonSteamId = credential.steamid ?? jwtSub(credential.token);
    hilog.info(DOMAIN, TAG, 'logon start account=%{public}s steamid=%{public}s refreshLen=%{public}d claims=%{public}s',
      credential.account, logonSteamId.toString(),
      credential.token.length, jwtClaims(credential.token));
    const result = await this.logOn(credential.account, credential.token, logonSteamId);
    if (saved && needsNewLogin(result)) {
      // [PAL4_OHOS] 已保存令牌连续失败 3 次才清除，避免单点参数问题导致令牌被误删、用户被迫重新验证。
      this.savedFailures += 1;
      if (this.savedFailures >= 3) {
        await this.store.remove();
        this.savedFailures = 0;
        throw new Error('Steam 要求重新验证，请重新登录。');
      }
    }
    if (result !== 1) throw new Error('Steam 登录未完成 (EResult=' + result + ')');
    this.authed = true;
    return credential.account;
  }

  private async logOn(account: string, refreshToken: string, steamid: bigint): Promise<number> {
    const body = new PbWriter();
    body.varint(1, PROTOCOL_VERSION); // protocol_version（与 ClientHello 一致，65581）
    body.varint(5, 1771); // client_package_version
    body.str(6, 'schinese'); // client_language
    body.varint(7, OS_ANDROID_9); // client_os_type
    body.varint(8, true); // should_remember_password
    body.bytes(11, new Uint8Array(0)); // obfuscated_private_ip { v4: 0 }
    body.bytes(30, this.machineId); // machine_id
    body.varint(33, 2); // chat_mode (2 = new chat)
    // [PAL4_OHOS 修复] 对齐 SteamKit2 SteamUser.LogOn 与官方 steammessages_clientserver_login.proto：
    // 令牌登录也必须带 account_name(field 50，不是 field 22——22 是 client_supplied_steam_id)，
    // 且 access_token 字段 108 填 refresh_token（PollAuthSessionStatus field 3）。
    body.str(50, account); // account_name
    body.varint(108, refreshToken); // access_token (Steam refresh token)
    body.varint(102, true); // supports_rate_limit_response
    body.str(96, DEVICE_NAME); // machine_name
    const resp = await this.cm.callProto(EMsg.CLIENT_LOGON, EMsg.CLIENT_LOGON_RESPONSE,
      body, 45000, steamid);
    // client_sessionid is parsed from the protobuf header by SteamCmClient.
    // CMsgClientLogonResponse field 1 = eresult.
    const result = resp.int32(1);
    if (result === 1) hilog.info(DOMAIN, TAG, 'logon accepted');
    else hilog.warn(DOMAIN, TAG, 'logon rejected eresult=%{public}d', result);
    return result;
  }

  private deviceDetails(): PbWriter {
    const d = new PbWriter();
    d.varint(1, DEVICE_NAME);
    d.varint(2, PLATFORM_STEAM_CLIENT);
    d.varint(3, OS_ANDROID_9);
    d.bytes(6, this.machineId); // machine_id，与 ClientLogon.machine_id 一致
    return d;
  }

  private async freshLogin(options: SteamLoginOptions,
    prompts: SteamAuthPrompts): Promise<SteamCredential> {
    let clientId: bigint;
    let requestId: Uint8Array;
    let interval: number;
    let guardType: number = 1; // None
    let steamid: bigint = 0n;

    if (options.useQr) {
      const req = new PbWriter();
      req.sub(3, this.deviceDetails());
      req.varint(4, 'Client');
      const resp = await this.cm.callService('Authentication.BeginAuthSessionViaQR#1', req, false, 45000);
      // CAuthentication_BeginAuthSessionViaQR_Response: 1=client_id, 2=challenge_url,
      // 3=request_id, 4=interval. EResult is checked by SteamCmClient from the header.
      requestId = resp.bytes(3);
      if (requestId.length === 0 || resp.str(2).length === 0) {
        throw new Error('Steam 二维码登录 initiation 失败');
      }
      clientId = resp.big(1);
      interval = resp.float(4);
      prompts.qr(resp.str(2));
      guardType = 1;
    } else {
      if (options.username.length === 0 || options.password.length === 0) {
        throw new Error('请输入 Steam 账号和密码');
      }
      const keyReq = new PbWriter();
      keyReq.varint(1, options.username);
      const keyResp = await this.cm.callService('Authentication.GetPasswordRSAPublicKey#1',
        keyReq, false, 45000);
      // CAuthentication_GetPasswordRSAPublicKey_Response: 1=publickey_mod, 2=publickey_exp, 3=timestamp.
      if (keyResp.str(1).length === 0 || keyResp.str(2).length === 0) {
        throw new Error('获取 Steam 密码公钥失败');
      }
      const encrypted = rsaPkcs1EncryptBase64(keyResp.str(1), keyResp.str(2), utf8(options.password));
      const req = new PbWriter();
      req.varint(2, options.username);
      req.varint(3, encrypted);
      // [PAL4_OHOS 修复] 顶层 platform_type 必须显式声明，否则 Steam 按 Unknown 签发令牌，
      // ClientLogon 校验令牌平台时可能拒绝登录。
      req.varint(6, PLATFORM_STEAM_CLIENT);
      req.varint(4, keyResp.big(3)); // encryption_timestamp
      req.varint(5, options.remember ? 1 : 0); // remember_login
      req.varint(7, options.remember ? 1 : 0); // persistence
      req.varint(8, 'Client'); // website_id
      req.sub(9, this.deviceDetails());
      const resp = await this.cm.callService('Authentication.BeginAuthSessionViaCredentials#1',
        req, false, 45000);
      // CAuthentication_BeginAuthSessionViaCredentials_Response: 1=client_id, 2=request_id,
      // 3=interval, 4=allowed_confirmations, 5=steamid (uint64；兼容 varint / fixed64 两种 wire)。
      clientId = resp.big(1);
      for (const field of resp.all(5)) {
        if (field.wire === 0) steamid = field.varint;
        else if (field.wire === 1 && field.bytes.length === 8) {
          steamid = new DataView(field.bytes.buffer, field.bytes.byteOffset, 8).getBigUint64(0, true);
        }
      }
      hilog.info(DOMAIN, TAG, 'credentials accepted clientId=%{public}s steamid=%{public}s',
        clientId.toString(), steamid.toString());
      requestId = resp.bytes(2);
      if (requestId.length === 0) throw new Error('Steam 账号验证失败');
      interval = resp.float(3);
      // CAuthentication_AllowedConfirmation: field 1 = confirmation_type enum.
      // 2=EmailCode, 3=DeviceCode, 4=DeviceConfirmation, 5=EmailConfirmation。
      // Steam 可能同时下发多种方式且顺序不固定，已绑定手机令牌的账号通常会返回 3,4。
      // 优先选手机令牌 6 位动态码（3），其次邮箱数字码（2），最后才是手机/邮件确认（4/5）。
      // 注意：走数字码时需在约 60 秒内提交，否则 CM 会以 EResult=48 断开，重新登录即可。
      const confirmations: number[] = [];
      for (const item of resp.all(4)) {
        const confirm = new PbReader(item.bytes).uint(1);
        if (confirm !== 0) confirmations.push(confirm);
      }
      hilog.info(DOMAIN, TAG, 'credentials confirmations=%{public}s', confirmations.join(','));
      for (const preferred of [3, 2, 4, 5]) {
        if (confirmations.includes(preferred)) {
          guardType = preferred;
          break;
        }
      }
    }

    // Steam Guard handling (2=EmailCode, 3=DeviceCode, 4=DeviceConfirmation, 5=EmailConfirmation).
    let retry = false;
    while (guardType === 2 || guardType === 3) {
      const code = await prompts.guardCode(guardType, retry);
      if (code.length === 0) continue;
      const guard = new PbWriter();
      guard.varint(1, clientId);
      // [PAL4_OHOS 修复] CAuthentication_UpdateAuthSessionWithSteamGuardCode_Request
      // field 2 = steamid (fixed64)，SteamKit2 的 SendSteamGuardCodeAsync 必填此字段。
      if (steamid !== 0n) guard.fixed64(2, steamid);
      guard.varint(3, code);
      guard.varint(4, guardType);
      try {
        // CAuthentication_UpdateAuthSessionWithSteamGuardCode_Response has no success field;
        // EResult is checked by SteamCmClient from the header.
        await this.cm.callService(
          'Authentication.UpdateAuthSessionWithSteamGuardCode#1', guard, false, 45000);
        break;
      } catch (e) {
        // [PAL4_OHOS 修复] SteamCm 报的是 "Steam RPC 失败 (EResult=N)"，不是错误名，
        // 需按 EResult 数值判断：65=InvalidLoginAuthCode, 88=TwoFactorCodeMismatch,
        // 8=Expired(会话过期需重新登录)。
        const text = String(e);
        if (text.includes('EResult=65') || text.includes('EResult=88')) {
          retry = true;
          continue;
        }
        if (text.includes('EResult=8')) {
          throw new Error('Steam 验证码或登录会话已过期，请重新登录获取新验证码。');
        }
        throw new Error(text);
      }
    }
    if (!options.useQr && guardType === 1) {
      hilog.warn(DOMAIN, TAG, 'credentials without confirmation: waiting poll only');
      prompts.status('Steam 未要求验证码，正在等待登录确认；如长时间无响应请取消并改用扫码登录。');
    } else if (guardType === 4) {
      prompts.status('请在 Steam 手机客户端确认本次登录（本次无数字验证码）；如未收到请取消并改用扫码登录。');
    } else if (guardType === 5) {
      prompts.status('请查看 Steam 验证邮件并点击确认链接（本次无数字验证码）；如未收到请取消并改用扫码登录。');
    } else if (guardType !== 1 && guardType !== 2 && guardType !== 3) {
      throw new Error('此账号的验证方式暂不支持，请改用扫码登录。');
    }

    hilog.info(DOMAIN, TAG, 'auth poll start guardType=%{public}d interval=%{public}d qr=%{public}d',
      guardType, Math.round(interval * 1000), options.useQr ? 1 : 0);
    let pollCount = 0;
    while (true) {
      const poll = new PbWriter();
      poll.varint(1, clientId);
      poll.bytes(2, requestId);
      const resp = await this.cm.callService('Authentication.PollAuthSessionStatus#1', poll, false, 45000)
        .catch((e: Object) => {
          // EResult=27(Expired)：二维码会话已过期，直接给出可操作提示，不再暴露原始错误码。
          if (String(e).includes('EResult=27')) {
            throw new Error('二维码登录已过期，请重新点击扫码登录并尽快确认。');
          }
          throw new Error(String(e));
        });
      const refresh = resp.str(3);
      pollCount++;
      hilog.info(DOMAIN, TAG, 'auth poll result #%{public}d refresh=%{public}d newUrl=%{public}d',
        pollCount, refresh.length, resp.str(2).length);
      if (refresh.length > 0) {
        const account = resp.str(6).length > 0 ? resp.str(6) : options.username;
        // [PAL4_OHOS 修复] 扫码登录没有 BeginAuthSessionViaCredentials 响应，steamid 需从
        // refresh_token 的 JWT sub 声明解析；ClientLogon 的 protobuf 头必须带该 steamid。
        const tokenSteamId = steamid !== 0n ? steamid : jwtSub(refresh);
        return { account, token: refresh, accessToken: resp.str(4), steamid: tokenSteamId };
      }
      const newUrl = resp.str(2);
      if (newUrl.length > 0) prompts.qr(newUrl);
      await waitSeconds(interval);
    }
  }
}

// 仅解析 JWT 载荷中的 iss / aud / sub 做诊断与 steamid 提取，不打印令牌本体。
function jwtPayload(token: string): string {
  const parts = token.split('.');
  if (parts.length < 2) return '';
  const b64 = parts[1].replace(/-/g, '+').replace(/_/g, '/');
  const alphabet = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
  const bytes: number[] = [];
  let acc = 0;
  let bits = 0;
  for (let i = 0; i < b64.length; i++) {
    const idx = alphabet.indexOf(b64[i]);
    if (idx < 0) break;
    acc = (acc << 6) | idx;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      bytes.push((acc >> bits) & 0xff);
    }
  }
  return utf8Decode(new Uint8Array(bytes));
}

function jwtClaims(token: string): string {
  const payload = jwtPayload(token);
  if (payload.length === 0) return 'not-jwt';
  return 'iss=' + jsonRawValue(payload, 'iss') + ' aud=' + jsonRawValue(payload, 'aud');
}

function jwtSub(token: string): bigint {
  const sub = jsonRawValue(jwtPayload(token), 'sub');
  return /^\d+$/.test(sub) ? BigInt(sub) : 0n;
}

function jsonRawValue(json: string, key: string): string {
  const needle = '"' + key + '"';
  const at = json.indexOf(needle);
  if (at < 0) return '?';
  const colon = json.indexOf(':', at + needle.length);
  if (colon < 0) return '?';
  let i = colon + 1;
  while (i < json.length && (json[i] === ' ' || json[i] === '\t')) i++;
  let out = '';
  while (i < json.length && json[i] !== ',' && json[i] !== '}' && json[i] !== ']') {
    if (json[i] !== '"') out += json[i];
    i++;
  }
  return out.length > 0 ? out : '?';
}

export function tokenFingerprint(token: string): string {
  return hexOf(new Uint8Array([...utf8(token)].slice(0, 4)));
}
