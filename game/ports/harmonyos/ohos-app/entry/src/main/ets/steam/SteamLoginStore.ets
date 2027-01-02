// 持久化 Steam refresh_token：HUKS 硬件密钥 AES-256-GCM 加密后写入应用私有 Preferences。
// 早期直接使用 HUKS AssetStoreKit 在真机回读 SECRET 失败（save login failed: Steam 凭据回读校验失败），
// 改为明文 Preferences 又无法满足长期凭据保护（PR #4 审查问题 05）。
// 现由 HUKS 保管不可导出的 AES 密钥，Preferences 只存密文、IV 与版本标记；
// 若 HUKS 不可用或校验失败，仅保留当前进程内存会话，重启后需要重新登录，绝不回落为明文写盘。
import { common } from '@kit.AbilityKit';
import { preferences } from '@kit.ArkData';
import { huks } from '@kit.UniversalKeystoreKit';
import { cryptoFramework } from '@kit.CryptoArchitectureKit';
import { BusinessError } from '@kit.BasicServicesKit';
import { hilog } from '@kit.PerformanceAnalysisKit';

const DOMAIN: number = 0x0000;
const TAG: string = 'PAL4/SteamAuth';
const STORE_NAME: string = 'pal4_steam_login';
const KEY_ALIAS: string = 'pal4_steam_refresh_aes_gcm';
const KEY_ACCOUNT: string = 'account';
const KEY_TOKEN: string = 'refresh_token'; // 历史明文键，仅用于迁移清理
const KEY_TOKEN_ENC: string = 'refresh_token_enc';
const KEY_TOKEN_IV: string = 'refresh_token_iv';
const KEY_TOKEN_TAG: string = 'refresh_token_tag';
const KEY_TOKEN_VER: string = 'refresh_token_ver';
const TOKEN_VERSION: string = 'huks-aes-gcm-v1';
const NONCE_LEN: number = 12;
const GCM_TAG_LEN: number = 16;

export interface SteamCredential {
  account: string;
  // 长期 refresh_token（ClientLogon.access_token 实际使用此令牌）
  token: string;
  // 短期 access_token（仅本次使用，不写盘）
  accessToken?: string;
  // ClientLogon proto 头所需 steamid（仅本次使用，不写盘）
  steamid?: bigint;
}

interface SealedToken {
  cipher: string;
  iv: string;
  tag: string;
}

// ArkTS 的 BusinessError 直接 String(e) 会变成 [object Object]，这里展开 code/message 便于定位。
function describeError(e: Object): string {
  const err = e as BusinessError;
  const code = err.code !== undefined ? String(err.code) : 'none';
  const message = err.message !== undefined ? err.message : String(e);
  return `code=${code} message=${message}`;
}

function hexEncode(bytes: Uint8Array): string {
  let out = '';
  for (let i = 0; i < bytes.length; i++) {
    out += (bytes[i] < 16 ? '0' : '') + bytes[i].toString(16);
  }
  return out;
}

function hexDecode(text: string): Uint8Array {
  if (text.length === 0 || text.length % 2 !== 0 || !/^[0-9a-f]+$/i.test(text)) {
    throw new Error('无效十六进制数据');
  }
  const out = new Uint8Array(text.length / 2);
  for (let i = 0; i < out.length; i++) {
    out[i] = parseInt(text.substring(i * 2, i * 2 + 2), 16);
  }
  return out;
}

function randomNonce(): Uint8Array {
  return new Uint8Array(cryptoFramework.createRandom().generateRandomSync(NONCE_LEN).data);
}

// 生成密钥只需要算法、长度与用途；GCM 的块模式/填充/NONCE 属于会话参数，写进密钥规格会导致 401。
function keyParams(): huks.HuksParam[] {
  return [
    { tag: huks.HuksTag.HUKS_TAG_ALGORITHM, value: huks.HuksKeyAlg.HUKS_ALG_AES },
    { tag: huks.HuksTag.HUKS_TAG_KEY_SIZE, value: huks.HuksKeySize.HUKS_AES_KEY_SIZE_256 },
    { tag: huks.HuksTag.HUKS_TAG_PURPOSE,
      value: huks.HuksKeyPurpose.HUKS_KEY_PURPOSE_ENCRYPT | huks.HuksKeyPurpose.HUKS_KEY_PURPOSE_DECRYPT }
  ];
}

// HUKS AES/GCM 的 initSession 需要完整算法参数与 NONCE；解密还必须带 AE_TAG（密文末尾 16 字节）。
function sessionParams(purpose: huks.HuksKeyPurpose, nonce: Uint8Array,
  tag?: Uint8Array): huks.HuksParam[] {
  const params: huks.HuksParam[] = [
    { tag: huks.HuksTag.HUKS_TAG_ALGORITHM, value: huks.HuksKeyAlg.HUKS_ALG_AES },
    { tag: huks.HuksTag.HUKS_TAG_KEY_SIZE, value: huks.HuksKeySize.HUKS_AES_KEY_SIZE_256 },
    { tag: huks.HuksTag.HUKS_TAG_PURPOSE, value: purpose },
    { tag: huks.HuksTag.HUKS_TAG_BLOCK_MODE, value: huks.HuksCipherMode.HUKS_MODE_GCM },
    { tag: huks.HuksTag.HUKS_TAG_PADDING, value: huks.HuksKeyPadding.HUKS_PADDING_NONE },
    { tag: huks.HuksTag.HUKS_TAG_NONCE, value: nonce }
  ];
  if (tag !== undefined) {
    params.push({ tag: huks.HuksTag.HUKS_TAG_AE_TAG, value: tag });
  }
  return params;
}

export class SteamLoginStore {
  private ctx: common.UIAbilityContext;
  // 安全存储不可用时的会话内令牌：只存在于进程内存，重启即失效
  private sessionToken: string | null = null;
  private sessionAccount: string = '';

  constructor(ctx: common.UIAbilityContext) {
    this.ctx = ctx;
  }

  private async store(): Promise<preferences.Preferences> {
    return preferences.getPreferences(this.ctx, STORE_NAME);
  }

  private async ensureKey(): Promise<void> {
    const empty: huks.HuksOptions = { properties: [] };
    if (await huks.isKeyItemExist(KEY_ALIAS, empty)) return;
    await huks.generateKeyItem(KEY_ALIAS, { properties: keyParams() });
  }

  // 官方 AES/GCM 流程：initSession -> finishSession(handle, options)，inData 与会话参数在 options 中一并传入。
  private async encryptToken(token: string): Promise<SealedToken> {
    let stage = 'ensureKey';
    try {
      await this.ensureKey();
      const nonce = randomNonce();
      const plain = new Uint8Array(token.length);
      for (let i = 0; i < token.length; i++) plain[i] = token.charCodeAt(i) & 0xff;
      const options: huks.HuksOptions = {
        properties: sessionParams(huks.HuksKeyPurpose.HUKS_KEY_PURPOSE_ENCRYPT, nonce),
        inData: plain
      };
      stage = 'initSession';
      const handle = await huks.initSession(KEY_ALIAS, options);
      stage = 'finishSession';
      const finished: huks.HuksReturnResult = await huks.finishSession(handle.handle, options);
      if (finished === null || finished === undefined || finished.outData === undefined ||
        finished.outData === null || finished.outData.length <= GCM_TAG_LEN) {
        throw new Error('HUKS 加密返回为空');
      }
      const cipherBytes: Uint8Array = finished.outData;
      // GCM 输出为「密文 + 16 字节认证标签」，拆分保存，解密时须把标签经 HUKS_TAG_AE_TAG 传回。
      const tag = cipherBytes.subarray(cipherBytes.length - GCM_TAG_LEN);
      const cipher = cipherBytes.subarray(0, cipherBytes.length - GCM_TAG_LEN);
      const sealed: SealedToken = {
        cipher: hexEncode(cipher), iv: hexEncode(nonce), tag: hexEncode(tag)
      };
      hilog.info(DOMAIN, TAG, 'huks encrypt ok len=%{public}d', cipherBytes.length);
      return sealed;
    } catch (e) {
      const info = describeError(e);
      hilog.warn(DOMAIN, TAG, 'huks encrypt failed at %{public}s: %{public}s', stage, info);
      throw new Error(info);
    }
  }

  private async decryptToken(cipherHex: string, ivHex: string, tagHex: string): Promise<string> {
    let stage = 'initSession';
    try {
      const options: huks.HuksOptions = {
        properties: sessionParams(huks.HuksKeyPurpose.HUKS_KEY_PURPOSE_DECRYPT,
          hexDecode(ivHex), hexDecode(tagHex)),
        inData: hexDecode(cipherHex)
      };
      const handle = await huks.initSession(KEY_ALIAS, options);
      stage = 'finishSession';
      const finished: huks.HuksReturnResult = await huks.finishSession(handle.handle, options);
      if (finished === null || finished === undefined || finished.outData === undefined ||
        finished.outData === null) {
        throw new Error('HUKS 解密返回为空');
      }
      const plainBytes: Uint8Array = finished.outData;
      let text = '';
      for (let i = 0; i < plainBytes.length; i++) text += String.fromCharCode(plainBytes[i]);
      return text;
    } catch (e) {
      const info = describeError(e);
      hilog.warn(DOMAIN, TAG, 'huks decrypt failed at %{public}s: %{public}s', stage, info);
      throw new Error(info);
    }
  }

  async load(): Promise<SteamCredential | null> {
    try {
      const store = await this.store();
      const account = store.getSync(KEY_ACCOUNT, '') as string;
      const version = store.getSync(KEY_TOKEN_VER, '') as string;
      const cipher = store.getSync(KEY_TOKEN_ENC, '') as string;
      const iv = store.getSync(KEY_TOKEN_IV, '') as string;
      const tag = store.getSync(KEY_TOKEN_TAG, '') as string;
      // 迁移并清除早期明文 Preferences 里的令牌
      const legacy = store.getSync(KEY_TOKEN, '') as string;
      if (legacy.length > 0) {
        store.deleteSync(KEY_TOKEN);
        await store.flush();
        const legacyCred: SteamCredential = { account: account, token: legacy };
        try {
          await this.save(legacyCred);
        } catch (e) {
          hilog.warn(DOMAIN, TAG, 'migrate legacy token failed: %{public}s', String(e));
        }
      }
      if (version === TOKEN_VERSION && cipher.length > 0 && iv.length > 0 && tag.length > 0) {
        try {
          const token = await this.decryptToken(cipher, iv, tag);
          if (token.length > 0) {
            this.sessionToken = token;
            this.sessionAccount = account;
            const cred: SteamCredential = { account: account, token: token };
            hilog.info(DOMAIN, TAG, 'refresh token restored account=%{public}s len=%{public}d',
              account, token.length);
            return cred;
          }
        } catch (e) {
          hilog.warn(DOMAIN, TAG, 'decrypt login failed: %{public}s', describeError(e));
          // 密文损坏或密钥被重置：不回落为明文，清理后仅保留当前会话
          store.deleteSync(KEY_TOKEN_ENC);
          store.deleteSync(KEY_TOKEN_IV);
          store.deleteSync(KEY_TOKEN_TAG);
          store.deleteSync(KEY_TOKEN_VER);
          await store.flush();
        }
      }
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'load login failed: %{public}s', String(e));
    }
    if (this.sessionToken !== null) {
      const cred: SteamCredential = { account: this.sessionAccount, token: this.sessionToken };
      return cred;
    }
    return null;
  }

  async save(credential: SteamCredential): Promise<void> {
    this.sessionToken = credential.token;
    this.sessionAccount = credential.account;
    try {
      const sealed = await this.encryptToken(credential.token);
      const store = await this.store();
      store.putSync(KEY_ACCOUNT, credential.account);
      store.putSync(KEY_TOKEN_ENC, sealed.cipher);
      store.putSync(KEY_TOKEN_IV, sealed.iv);
      store.putSync(KEY_TOKEN_TAG, sealed.tag);
      store.putSync(KEY_TOKEN_VER, TOKEN_VERSION);
      store.deleteSync(KEY_TOKEN);
      await store.flush();
      // 回读校验：解密结果与待存令牌一致才认可持久化成功
      const check = await this.decryptToken(sealed.cipher, sealed.iv, sealed.tag);
      if (check !== credential.token) {
        throw new Error('Steam 凭据回读校验失败');
      }
      hilog.info(DOMAIN, TAG, 'refresh token sealed account=%{public}s len=%{public}d',
        credential.account, credential.token.length);
    } catch (e) {
      // 安全存储不可用：不写明文，仅维持当前会话，登录流程可继续
      hilog.warn(DOMAIN, TAG, 'secure login store unavailable, session only: %{public}s', describeError(e));
      try {
        const store = await this.store();
        store.deleteSync(KEY_TOKEN_ENC);
        store.deleteSync(KEY_TOKEN_IV);
        store.deleteSync(KEY_TOKEN_TAG);
        store.deleteSync(KEY_TOKEN_VER);
        store.deleteSync(KEY_TOKEN);
        await store.flush();
      } catch (cleanErr) {
        hilog.warn(DOMAIN, TAG, 'clean login store failed: %{public}s', String(cleanErr));
      }
    }
  }

  async remove(): Promise<void> {
    this.sessionToken = null;
    this.sessionAccount = '';
    try {
      const store = await this.store();
      store.deleteSync(KEY_ACCOUNT);
      store.deleteSync(KEY_TOKEN);
      store.deleteSync(KEY_TOKEN_ENC);
      store.deleteSync(KEY_TOKEN_IV);
      store.deleteSync(KEY_TOKEN_TAG);
      store.deleteSync(KEY_TOKEN_VER);
      await store.flush();
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'remove login failed: %{public}s', describeError(e));
    }
    try {
      await huks.deleteKeyItem(KEY_ALIAS, { properties: [] });
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'remove login key failed: %{public}s', String(e));
    }
  }
}
