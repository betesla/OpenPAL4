// Steam3 CM WebSocket transport: encrypted channel handshake, protobuf framing,
// heartbeat and UnifiedMessages RPC dispatch.
import { webSocket } from '@kit.NetworkKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import steamCodec from 'libsteam_codec.so';
import { PbReader, PbWriter, concatBytes, hexOf, readLeUint32, utf8Encode } from './SteamProto';

const DOMAIN: number = 0x0000;
const TAG: string = 'PAL4/SteamCM';

interface EMsgValues {
  MULTI: number;
  SERVICE_METHOD: number;
  SERVICE_METHOD_RESPONSE: number;
  SERVICE_METHOD_CALL_FROM_CLIENT: number;
  CLIENT_HEARTBEAT: number;
  CLIENT_LOGON_RESPONSE: number;
  CHANNEL_ENCRYPT_REQUEST: number;
  CHANNEL_ENCRYPT_RESPONSE: number;
  CHANNEL_ENCRYPT_RESULT: number;
  CLIENT_HELLO: number;
  CLIENT_LOGON: number;
  CLIENT_GET_DEPOT_DECRYPTION_KEY: number;
  CLIENT_GET_DEPOT_DECRYPTION_KEY_RESPONSE: number;
  CLIENT_GET_CDN_AUTH_TOKEN: number;
  CLIENT_GET_CDN_AUTH_TOKEN_RESPONSE: number;
  CLIENT_PICS_PRODUCT_INFO_REQUEST: number;
  CLIENT_PICS_PRODUCT_INFO_RESPONSE: number;
  CLIENT_PICS_ACCESS_TOKEN_REQUEST: number;
  CLIENT_PICS_ACCESS_TOKEN_RESPONSE: number;
  SERVICE_METHOD_CALL_FROM_CLIENT_NON_AUTHED: number;
}

export const EMsg: EMsgValues = {
  MULTI: 1,
  SERVICE_METHOD: 146,
  SERVICE_METHOD_RESPONSE: 147,
  SERVICE_METHOD_CALL_FROM_CLIENT: 151,
  CLIENT_HEARTBEAT: 703,
  CLIENT_LOGON_RESPONSE: 751,
  CHANNEL_ENCRYPT_REQUEST: 1303,
  CHANNEL_ENCRYPT_RESPONSE: 1304,
  CHANNEL_ENCRYPT_RESULT: 1305,
  CLIENT_HELLO: 9805,
  // [PAL4_OHOS 修复] 对齐 SteamKit2 / JavaSteam 的 EMsg.ClientLogon = 5514（protobuf 帧），
  // 响应为 751。701 是旧版非 protobuf 登录消息，CM 会回 legacy 格式的 751 而不被解析。
  CLIENT_LOGON: 5514,
  CLIENT_GET_DEPOT_DECRYPTION_KEY: 5438,
  CLIENT_GET_DEPOT_DECRYPTION_KEY_RESPONSE: 5439,
  CLIENT_GET_CDN_AUTH_TOKEN: 5546,
  CLIENT_GET_CDN_AUTH_TOKEN_RESPONSE: 5547,
  CLIENT_PICS_PRODUCT_INFO_REQUEST: 8903,
  CLIENT_PICS_PRODUCT_INFO_RESPONSE: 8904,
  CLIENT_PICS_ACCESS_TOKEN_REQUEST: 8905,
  CLIENT_PICS_ACCESS_TOKEN_RESPONSE: 8906,
  SERVICE_METHOD_CALL_FROM_CLIENT_NON_AUTHED: 9804
};

export const DEFAULT_CM_HOST: string = 'cmp1-sea1.steamserver.net:443';
// [PAL4_OHOS 修复] Steam3 CM 协议版本对齐 JavaSteam 1.8.0 / SteamKit2（65580~65581）。
// 之前误填 257655 会被 CM 以 EResult=7 (InvalidProtocolVer) 拒绝 ClientLogon。
export const PROTOCOL_VERSION: number = 65581;

export function hexToBytes(hex: string): Uint8Array {
  const out = new Uint8Array(hex.length / 2);
  for (let i = 0; i < out.length; i++) out[i] = parseInt(hex.substring(i * 2, i * 2 + 2), 16);
  return out;
}

interface PendingCall {
  resolve: (reader: PbReader) => void;
  reject: (error: Error) => void;
  expectedMsg: number;
  timer: number;
}

interface Packet {
  msg: number;
  header: PbReader;
  body: PbReader;
  rawBody: Uint8Array;
}

export class SteamCmClient {
  private socket: webSocket.WebSocket | null = null;
  private connected: boolean = false;
  private closed: boolean = false;
  private nextJob: bigint = 1n;
  private pending: Map<bigint, PendingCall> = new Map();
  private sessionId: number = 0;
  private steamId: bigint = 0n;
  private heartbeatTimer: number = -1;
  private handshakeResolve: (() => void) | null = null;
  private handshakeReject: ((error: Error) => void) | null = null;
  private disconnectHandler: (() => void) | null = null;

  onDisconnected(handler: () => void): void {
    this.disconnectHandler = handler;
  }

  isConnected(): boolean {
    return this.connected;
  }

  getSessionId(): number {
    return this.sessionId;
  }

  nextJobId(): bigint {
    const id = this.nextJob;
    this.nextJob += 1n;
    return id;
  }

  async connect(host: string = DEFAULT_CM_HOST): Promise<void> {
    this.closed = false;
    const url = 'wss://' + host + '/cmsocket/';
    hilog.info(DOMAIN, TAG, 'connecting %{public}s', url);
    const ws = webSocket.createWebSocket();
    this.socket = ws;
    const handshake = new Promise<void>((resolve, reject) => {
      this.handshakeResolve = resolve;
      this.handshakeReject = reject;
      setTimeout(() => {
        if (!this.connected && this.handshakeReject) {
          this.handshakeReject(new Error('Steam CM 握手超时'));
        }
      }, 20000);
    });

    ws.on('open', () => {
      hilog.info(DOMAIN, TAG, 'websocket opened: %{public}s', url);
      // [PAL4_OHOS 修复] Steam CM 的 wss://.../cmsocket/ 通道由 TLS 提供加密，
      // 不走 TCP 的 ChannelEncryptRequest/Response/Result RSA+AES 握手；
      // 但必须首先发送 ClientHello(9805, protocol_version=65581)，
      // 否则后续认证服务调用会被 CM 以 1000 NormalClosure 直接断开。
      this.connected = true;
      try {
        const hello = new PbWriter();
        hello.varint(1, PROTOCOL_VERSION); // CMsgClientHello.protocol_version
        this.sendRawPacket(EMsg.CLIENT_HELLO, hello.toBytes());
        hilog.info(DOMAIN, TAG, 'client hello sent');
      } catch (e) {
        hilog.error(DOMAIN, TAG, 'client hello failed: %{public}s', String(e));
        this.markConnected();
        return;
      }
      this.markConnected();
    });
    ws.on('message', (err: Object, data: string | ArrayBuffer) => {
      if (err) {
        hilog.error(DOMAIN, TAG, 'ws message error: %{public}s', JSON.stringify(err));
        this.failAll(new Error('Steam CM 消息读取失败'));
        return;
      }
      const bytes = typeof data === 'string' ? utf8Encode(data) : new Uint8Array(data);
      hilog.info(DOMAIN, TAG, 'ws message bytes=%{public}d emsg=%{public}d',
        bytes.length, bytes.length >= 4 ? new DataView(bytes.buffer, bytes.byteOffset, 4).getUint32(0, true) & 0x7fffffff : -1);
      try {
        this.onFrame(bytes);
      } catch (e) {
        hilog.error(DOMAIN, TAG, 'frame error: %{public}s', String(e));
        this.failAll(e instanceof Error ? e : new Error(String(e)));
      }
    });
    ws.on('close', () => {
      hilog.info(DOMAIN, TAG, 'ws closed: %{public}s', url);
      this.onClose();
    });
    ws.on('error', (err: Object) => {
      hilog.error(DOMAIN, TAG, 'socket error: %{public}s', String(err));
      this.onClose();
      if (this.handshakeReject) this.handshakeReject(new Error('Steam CM 连接失败'));
    });
    // [PAL4_OHOS 修复] ws.connect() 在弱网/被拦截时可能永远 pending，
    // 因此加 10s 超时，避免界面永久停在「正在连接 Steam…」且无法切换下一个 CM 节点。
    let connectTimer: number = -1;
    const connectTimeout = new Promise<void>((_, reject) => {
      connectTimer = setTimeout(() => {
        hilog.warn(DOMAIN, TAG, 'websocket connect timeout: %{public}s', url);
        try { ws.close(); } catch (e) { /* ignore */ }
        reject(new Error('Steam CM 连接超时'));
      }, 10000);
    });
    try {
      await Promise.race([ws.connect(url), connectTimeout]);
    } catch (e) {
      const err: Error = e instanceof Error ? e : new Error(String(e));
      if (this.handshakeReject) this.handshakeReject(err);
      try { ws.close(); } catch (closeErr) { /* ignore */ }
      throw err;
    } finally {
      if (connectTimer >= 0) clearTimeout(connectTimer);
    }
    await handshake;
  }

  private markConnected(): void {
    this.connected = true;
    if (this.heartbeatTimer < 0) {
      this.heartbeatTimer = setInterval(() => {
        if (this.connected) {
          try {
            this.sendProto(EMsg.CLIENT_HEARTBEAT, new PbWriter());
          } catch (e) {
            hilog.warn(DOMAIN, TAG, 'heartbeat failed: %{public}s', String(e));
          }
        }
      }, 30000);
    }
    if (this.handshakeResolve) {
      const resolve = this.handshakeResolve;
      this.handshakeResolve = null;
      this.handshakeReject = null;
      resolve();
    }
  }

  private onClose(): void {
    this.connected = false;
    if (this.heartbeatTimer >= 0) {
      clearInterval(this.heartbeatTimer);
      this.heartbeatTimer = -1;
    }
    this.failAll(new Error('Steam 连接已断开，请重新登录继续下载。'));
    if (this.disconnectHandler) this.disconnectHandler();
  }

  private failAll(error: Error): void {
    for (const call of this.pending.values()) {
      clearTimeout(call.timer);
      call.reject(error);
    }
    this.pending.clear();
    if (this.handshakeReject) {
      const reject = this.handshakeReject;
      this.handshakeReject = null;
      this.handshakeResolve = null;
      reject(error);
    }
  }

  private onFrame(frame: Uint8Array): void {
    // [PAL4_OHOS 修复] WebSocket CM 由 TLS 保护，帧内容直接是 Steam3 protobuf 包。
    this.parsePacket(frame);
  }

  private parsePacket(plain: Uint8Array): void {
    if (plain.length < 4) return;
    const view = new DataView(plain.buffer, plain.byteOffset, plain.byteLength);
    const rawMsg = view.getUint32(0, true);
    const msg = rawMsg & 0x7fffffff;
    const isProto = (rawMsg & 0x80000000) !== 0;
    if (msg === EMsg.MULTI && isProto) {
      const headerLen = view.getInt32(4, true);
      // CMsgMulti: field 1 = size_unzipped (uint32), field 2 = message_body (bytes).
      const multi = new PbReader(plain.slice(8 + headerLen));
      const sizeUnzipped = multi.uint(1);
      let packed = multi.bytes(2);
      // [PAL4_OHOS 修复] Steam CM 的 Multi 包在 size_unzipped > 0 时使用 gzip 压缩，
      // 需要解压后才能逐条解析子消息；libsteam_codec.so 的 rawInflate 接受去掉 gzip 头尾的裸 deflate。
      if (sizeUnzipped > 0 && packed.length > 18 && packed[0] === 0x1f && packed[1] === 0x8b) {
        const flags = packed[3];
        let start = 10;
        if ((flags & 0x04) !== 0 && start + 2 <= packed.length) {
          const xlen = packed[start] | (packed[start + 1] << 8);
          start += 2 + xlen;
        }
        if ((flags & 0x08) !== 0) {
          while (start < packed.length && packed[start] !== 0) start++;
          start++;
        }
        if ((flags & 0x10) !== 0) {
          while (start < packed.length && packed[start] !== 0) start++;
          start++;
        }
        if ((flags & 0x02) !== 0) start += 2;
        packed = new Uint8Array(
          steamCodec.rawInflate(sizeUnzipped, packed.slice(start, packed.length - 8)));
      }
      let offset = 0;
      while (offset + 4 <= packed.length) {
        const len = readLeUint32(packed, offset);
        offset += 4;
        if (len <= 0 || offset + len > packed.length) break;
        this.parsePacket(packed.slice(offset, offset + len));
        offset += len;
      }
      return;
    }
    if (!isProto) return;
    const headerLen = view.getInt32(4, true);
    if (headerLen < 0 || 8 + headerLen > plain.length) return;
    const header = new PbReader(plain.slice(8, 8 + headerLen));
    const rawBody = plain.slice(8 + headerLen);
    const sid = header.uint(2);
    if (sid > 0) this.sessionId = sid;
    // [PAL4_OHOS 修复] ClientLogonResponse(751) 的 protobuf 头带登录后的 steamid，
    // 保存后供后续所有已登录请求（5438 解密密钥、PICS、UnifiedMessages）填写 header field 1。
    if (msg === EMsg.CLIENT_LOGON_RESPONSE && header.has(1)) {
      this.steamId = header.fixed64(1);
    }
    const packet: Packet = { msg, header, body: new PbReader(rawBody), rawBody };
    this.dispatch(packet);
  }

  private dispatch(packet: Packet): void {
    const targetJob = packet.header.fixed64(11);
    if (targetJob !== 0n && this.pending.has(targetJob)) {
      const call = this.pending.get(targetJob)!;
      this.pending.delete(targetJob);
      clearTimeout(call.timer);
      if (call.expectedMsg !== 0 && call.expectedMsg !== packet.msg) {
        call.reject(new Error('Steam 返回了非预期的消息 ' + packet.msg));
      } else if (packet.msg === EMsg.SERVICE_METHOD_RESPONSE) {
        // ServiceMethodResponse carries EResult in the protobuf header (field 13).
        if (packet.header.has(13)) {
          const code = packet.header.int32(13);
          // [PAL4_OHOS 修复] 28=DuplicateRequest：用户在手机令牌点了确认后再提交验证码时
          // Steam 会返回此状态，按 SteamKit2 做法视为成功，交给后续 PollAuthSessionStatus 判断。
          if (code !== 0 && code !== 1 && code !== 28) {
            hilog.warn(DOMAIN, TAG, 'rpc failed job=%{public}d eresult=%{public}d',
              Number(targetJob), code);
            call.reject(new Error('Steam RPC 失败 (EResult=' + code + ')'));
            return;
          }
        }
        call.resolve(packet.body);
      } else {
        call.resolve(packet.body);
      }
      return;
    }
    // [PAL4_OHOS 修复] ClientLogonResponse(751) 是 CM 主动推送的应答，protobuf 头里不带
    // jobid_target，所以上面的 targetJob 匹配不到 callProto 的等待项；必须按 expectedMsg
    // 找到等待登录的调用并 resolve，否则界面会一直停在「正在登录 Steam…」直到超时。
    if (packet.msg === EMsg.CLIENT_LOGON_RESPONSE) {
      const result: number = packet.body.int32(1);
      const headerErr: string = packet.header.str(14);
      const extended: number = packet.body.int32(10);
      hilog.info(DOMAIN, TAG, 'logon response eresult=%{public}d extended=%{public}d headerErr=%{public}s body=%{public}s',
        result, extended, headerErr, hexOf(packet.rawBody));
      for (const id of this.pending.keys()) {
        const call: PendingCall | undefined = this.pending.get(id);
        if (call && call.expectedMsg === EMsg.CLIENT_LOGON_RESPONSE) {
          this.pending.delete(id);
          clearTimeout(call.timer);
          if (result !== 1) call.reject(new Error('Steam 登录未完成 (EResult=' + result + ')'));
          else call.resolve(packet.body);
          break;
        }
      }
    }
  }

  private sendRawPacket(msg: number, body: Uint8Array, headerBytes: Uint8Array = new Uint8Array(0)): void {
    if (!this.socket) throw new Error('Steam 未连接');
    const prefix = new Uint8Array(8);
    const view = new DataView(prefix.buffer);
    view.setUint32(0, msg | 0x80000000, true);
    view.setInt32(4, headerBytes.length, true);
    const packet = concatBytes([prefix, headerBytes, body]);
    if (msg === EMsg.CLIENT_LOGON) {
      hilog.info(DOMAIN, TAG, 'client logon sent total=%{public}d prefix=%{public}s header=%{public}s bodyHead=%{public}s bodyTail=%{public}s',
        packet.length, hexOf(prefix), hexOf(headerBytes),
        hexOf(body.slice(0, 40)), hexOf(body.slice(Math.max(0, body.length - 24))));
    }
    this.socket.send(packet.buffer).then((ok: boolean) => {
      if (!ok) hilog.warn(DOMAIN, TAG, 'ws send returned false emsg=%{public}d', msg);
    }).catch((e: Object) => {
      hilog.error(DOMAIN, TAG, 'ws send failed emsg=%{public}d err=%{public}s', msg, String(e));
    });
  }

  private sendFrame(msg: number, body: Uint8Array, jobId?: bigint, targetJobName?: string,
    steamid?: bigint, sessionIdOverride?: number): bigint {
    if (!this.connected || !this.socket || this.closed) {
      throw new Error('Steam 未连接');
    }
    const id = jobId ?? this.nextJobId();
    const header = new PbWriter();
    // [PAL4_OHOS 修复] 对齐 SteamKit2 / JavaSteam 的 CMClient.Send：protobuf 头必须带
    // steamid(fixed64 field 1) + jobid_source(fixed64 field 10) + client_sessionid(varint field 2)。
    // ClientLogon 显式传 steamid 且 sessionId=0；登录后自动带上 751 响应头中的 steamid，
    // 否则 5438 等已登录请求会被 CM 忽略并超时。
    const headerSteamid: bigint = steamid !== undefined ? steamid : this.steamId;
    if (headerSteamid !== 0n) header.fixed64(1, headerSteamid);
    header.fixed64(10, id); // jobid_source (fixed64)
    header.varint(2, sessionIdOverride ?? this.sessionId); // client_sessionid
    if (targetJobName) header.str(12, targetJobName);
    this.sendRawPacket(msg, body, header.toBytes());
    return id;
  }

  sendProto(msg: number, body: PbWriter): bigint {
    return this.sendFrame(msg, body.toBytes());
  }

  callProto(msg: number, responseMsg: number, body: PbWriter,
    timeoutMs: number = 30000, steamid?: bigint): Promise<PbReader> {
    const id = this.sendFrame(msg, body.toBytes(), undefined, undefined,
      steamid, steamid !== undefined && steamid !== 0n ? 0 : undefined);
    return this.waitJob(id, responseMsg, timeoutMs);
  }

  callService(method: string, body: PbWriter, authed: boolean = true,
    timeoutMs: number = 30000): Promise<PbReader> {
    const msg = authed ? EMsg.SERVICE_METHOD_CALL_FROM_CLIENT
      : EMsg.SERVICE_METHOD_CALL_FROM_CLIENT_NON_AUTHED;
    const id = this.sendFrame(msg, body.toBytes(), undefined, method);
    return this.waitJob(id, EMsg.SERVICE_METHOD_RESPONSE, timeoutMs);
  }

  private waitJob(id: bigint, expectedMsg: number, timeoutMs: number): Promise<PbReader> {
    return new Promise<PbReader>((resolve, reject) => {
      const timer = setTimeout(() => {
        this.pending.delete(id);
        reject(new Error('Steam 请求超时'));
      }, timeoutMs);
      this.pending.set(id, { resolve, reject, expectedMsg, timer });
    });
  }

  close(): void {
    this.closed = true;
    this.connected = false;
    if (this.heartbeatTimer >= 0) {
      clearInterval(this.heartbeatTimer);
      this.heartbeatTimer = -1;
    }
    this.failAll(new Error('Steam 连接已取消'));
    if (this.socket) {
      try { this.socket.close(); } catch (_) {}
      this.socket = null;
    }
  }
}

export function hexString(bytes: Uint8Array): string {
  return hexOf(bytes);
}
