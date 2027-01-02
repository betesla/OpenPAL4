// [PAL4_OHOS 路线] Steam 资源下载/安装后台保活与通知栏进度条。
// 下载阶段申请 MODE_DATA_TRANSFER + SUBMODE_LIVE_VIEW_NOTIFICATION 长时任务
// （仅需普通权限 ohos.permission.KEEP_BACKGROUND_RUNNING，无需受限 ACL）。
// DATA_TRANSFER 要求「10 分钟内必须更新进度」且进度通知必须是实况窗：
// 必须用 startBackgroundRunning 返回的 notificationId、SlotType.LIVE_VIEW、
// NOTIFICATION_CONTENT_SYSTEM_LIVE_VIEW(typeCode=8) + downloadTemplate 发布，
// 否则系统判定进度未更新，整 10 分钟后取消长时任务（continuousTaskCancel detailed=12）。
// 进入本地解压/校验安装阶段时主动释放 DATA_TRANSFER 长时任务，改用短时任务
// requestSuspendDelay + 独立进度通知，并提示「请保持前台」。
import { common, wantAgent, WantAgent } from '@kit.AbilityKit';
import { backgroundTaskManager } from '@kit.BackgroundTasksKit';
import { notificationManager } from '@kit.NotificationKit';
import { hilog } from '@kit.PerformanceAnalysisKit';

const DOMAIN: number = 0x0000;
const TAG: string = 'PAL4/SteamBG';
const TITLE: string = '仙剑四 Steam 资源下载';
const INSTALL_TITLE: string = '仙剑四 Steam 资源安装';
const UPDATE_INTERVAL_MS: number = 1500;
const HEARTBEAT_INTERVAL_MS: number = 30000;
const PROGRESS_NOTIFICATION_ID: number = 681821;
const MAX_SUSPEND_RENEWALS: number = 12;
const RENEW_LEAD_MS: number = 30000;

export class SteamBackground {
  private ctx: common.UIAbilityContext;
  private agent: WantAgent | null = null;
  private agentReady: boolean = false;
  private taskId: number = -1;
  private continuousNotificationId: number = -1;
  private stopped: boolean = false;
  private fallback: boolean = false;
  private lastUpdateMs: number = 0;
  private lastPercent: number = -1;
  private lastFileName: string = '正在准备 Steam 资源下载…';
  private heartbeatTimer: number = -1;
  private cancelListenerRegistered: boolean = false;

  private onCancel = (info: backgroundTaskManager.ContinuousTaskCancelInfo): void => {
    if (this.taskId < 0 || (info.id >= 0 && info.id !== this.taskId)) return;
    hilog.warn(DOMAIN, TAG, 'continuousTaskCancel id=%{public}d reason=%{public}d',
      info.id, info.reason);
    this.taskId = -1;
    this.continuousNotificationId = -1;
    this.stopHeartbeat();
    this.fallback = true;
    this.suspendLost = true;
    this.publishTemplate(this.currentTitle(), this.lastFileName + '（后台传输已中断，请保持前台）', this.lastPercent);
  };

  private suspendId: number = -1;
  private suspendTitle: string = '';
  private suspendRenewals: number = 0;
  private suspendLost: boolean = false;
  private renewTimer: number = -1;
  private phaseActive: boolean = false;
  private phaseTitle: string = TITLE;
  private phaseWarn: boolean = false;
  private phaseLastMs: number = 0;
  private phaseLastPercent: number = -1;

  constructor(ctx: common.UIAbilityContext) {
    this.ctx = ctx;
  }

  isActive(): boolean {
    return this.taskId >= 0 || this.fallback || this.phaseActive;
  }

  isComputeActive(): boolean {
    return this.taskId >= 0;
  }

  isSuspendLost(): boolean {
    return this.suspendLost;
  }

  private async ensureCancelListener(): Promise<void> {
    if (this.cancelListenerRegistered) return;
    try {
      backgroundTaskManager.on('continuousTaskCancel', this.onCancel);
      this.cancelListenerRegistered = true;
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'on continuousTaskCancel failed: %{public}s', JSON.stringify(e));
    }
  }

  private async ensureAgent(): Promise<void> {
    if (this.agentReady) return;
    this.agentReady = true;
    try {
      const info: wantAgent.WantAgentInfo = {
        wants: [{
          bundleName: 'com.pal4.zhaowen',
          abilityName: 'EntryAbility',
          parameters: { steamEntry: 'setup' }
        }],
        actionType: wantAgent.OperationType.START_ABILITY,
        actionFlags: [wantAgent.WantAgentFlags.UPDATE_PRESENT_FLAG],
        requestCode: 0
      };
      this.agent = await wantAgent.getWantAgent(info);
      hilog.info(DOMAIN, TAG, 'getWantAgent ok');
    } catch (e) {
      hilog.error(DOMAIN, TAG, 'getWantAgent failed: %{public}s', JSON.stringify(e));
      this.agent = null;
    }
  }

  private stopRenewTimer(): void {
    if (this.renewTimer >= 0) {
      clearTimeout(this.renewTimer);
      this.renewTimer = -1;
    }
  }

  private scheduleRenew(delayMs: number): void {
    this.stopRenewTimer();
    const wait: number = Math.max(10000, delayMs - RENEW_LEAD_MS);
    this.renewTimer = setTimeout(() => {
      this.renewTimer = -1;
      if (!this.phaseActive || this.suspendId < 0) return;
      if (this.suspendRenewals >= MAX_SUSPEND_RENEWALS) {
        hilog.warn(DOMAIN, TAG, 'suspend renew limit reached=%{public}d', this.suspendRenewals);
        this.suspendLost = true;
        return;
      }
      // 主动续期：在到期前先释放旧短时任务再立即申请新任务。
      // 实测在超时回调内调用 requestSuspendDelay 会返回 9900002（Transient task verification failed）。
      this.cancelSuspend();
      this.suspendRenewals++;
      this.requestSuspend(this.suspendTitle);
    }, wait);
  }

  private requestSuspend(reason: string): void {
    if (this.suspendId >= 0) return;
    try {
      const info: backgroundTaskManager.DelaySuspendInfo =
        backgroundTaskManager.requestSuspendDelay(reason, () => {
          hilog.warn(DOMAIN, TAG, 'suspend delay expiring, renewals=%{public}d', this.suspendRenewals);
          this.suspendId = -1;
          this.stopRenewTimer();
          this.suspendLost = true;
        });
      this.suspendId = info.requestId;
      this.suspendLost = false;
      hilog.info(DOMAIN, TAG, 'requestSuspendDelay ok requestId=%{public}d delayMs=%{public}d renewals=%{public}d',
        info.requestId, info.actualDelayTime, this.suspendRenewals);
      if (this.phaseActive) this.scheduleRenew(info.actualDelayTime);
      backgroundTaskManager.getTransientTaskInfo().then((taskInfo) => {
        hilog.info(DOMAIN, TAG, 'transient quota remainingMs=%{public}d tasks=%{public}d',
          taskInfo.remainingQuota, taskInfo.transientTasks.length);
      }).catch(() => {});
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'requestSuspendDelay failed: %{public}s', JSON.stringify(e));
      this.stopRenewTimer();
      this.suspendLost = true;
    }
  }

  private cancelSuspend(): void {
    this.stopRenewTimer();
    if (this.suspendId < 0) return;
    const id: number = this.suspendId;
    this.suspendId = -1;
    try {
      backgroundTaskManager.cancelSuspendDelay(id);
      hilog.info(DOMAIN, TAG, 'cancelSuspendDelay ok requestId=%{public}d', id);
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'cancelSuspendDelay failed: %{public}s', JSON.stringify(e));
    }
  }

  private currentTitle(): string {
    return this.phaseActive ? this.phaseTitle : TITLE;
  }

  private progressText(detail: string): string {
    return this.phaseActive ? '安装 · ' + detail : detail;
  }

  // 登录阶段的短时任务与通知：覆盖连接验证等没有真实网络传输的耗时步骤。
  async beginPhase(title: string, detail: string, percent: number = 0,
    warnBackground: boolean = false): Promise<void> {
    await this.endPhase();
    this.phaseActive = true;
    this.phaseTitle = title;
    this.phaseWarn = warnBackground;
    this.suspendTitle = title;
    this.suspendRenewals = 0;
    this.suspendLost = false;
    this.requestSuspend(title);
    await this.publishTemplate(title, detail, percent);
  }

  // 下载→安装切换：DATA_TRANSFER 仅适用于后台传输，本地解压/校验前主动释放长时任务；
  // 后台禁止重新申请长时任务（9800005 on background），安装阶段改用短时任务 + 前台提示。
  async beginInstallPhase(title: string, detail: string, percent: number = 0): Promise<void> {
    await this.endPhase();
    await this.stopContinuousTask();
    this.phaseActive = true;
    this.phaseTitle = title;
    this.phaseWarn = true;
    this.suspendTitle = title;
    this.suspendRenewals = 0;
    this.suspendLost = false;
    this.lastFileName = detail;
    this.lastPercent = percent;
    this.requestSuspend(title);
    await this.publishTemplate(title, this.progressText(detail) + '（请保持前台）', percent);
  }

  updatePhase(detail: string, percent: number, force: boolean = false): void {
    if (!this.phaseActive) return;
    const value: number = Math.max(0, Math.min(100, Math.round(percent)));
    const now: number = Date.now();
    if (!force && now - this.phaseLastMs < UPDATE_INTERVAL_MS && value === this.phaseLastPercent) return;
    this.phaseLastMs = now;
    this.phaseLastPercent = value;
    this.lastFileName = detail;
    this.lastPercent = value;
    this.publishTemplate(this.phaseTitle, this.progressText(detail), value);
  }

  async endPhase(): Promise<void> {
    this.cancelSuspend();
    if (!this.phaseActive) return;
    this.phaseActive = false;
    this.phaseWarn = false;
    try {
      await notificationManager.cancel(PROGRESS_NOTIFICATION_ID);
      hilog.info(DOMAIN, TAG, 'phase notification cancelled');
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'cancel phase notification failed: %{public}s', JSON.stringify(e));
    }
  }

  async start(): Promise<void> {
    if (this.taskId >= 0) return;
    this.stopped = false;
    await this.ensureAgent();
    try {
      // 下载阶段申请 MODE_DATA_TRANSFER 长时任务（普通权限，无需 ACL），
      // 配合 downloadTemplate 实况窗通知每 30 秒刷新进度，避免 10 分钟超时被系统取消。
      const request: backgroundTaskManager.ContinuousTaskRequest =
        new backgroundTaskManager.ContinuousTaskRequest();
      request.backgroundTaskModes = [backgroundTaskManager.BackgroundTaskMode.MODE_DATA_TRANSFER];
      request.backgroundTaskSubmodes = [
        backgroundTaskManager.BackgroundTaskSubmode.SUBMODE_LIVE_VIEW_NOTIFICATION
      ];
      if (this.agent !== null) request.wantAgent = this.agent;
      const supported: boolean = request.isModeSupported();
      hilog.info(DOMAIN, TAG, 'MODE_DATA_TRANSFER isModeSupported=%{public}d', supported ? 1 : 0);
      if (!supported) throw new Error('MODE_DATA_TRANSFER unsupported');
      const notice: backgroundTaskManager.ContinuousTaskNotification =
        await backgroundTaskManager.startBackgroundRunning(this.ctx, request);
      this.taskId = notice.continuousTaskId ?? -1;
      this.continuousNotificationId = notice.notificationId ?? -1;
      this.fallback = false;
      hilog.info(DOMAIN, TAG, 'dataTransfer startBackgroundRunning ok taskId=%{public}d notificationId=%{public}d',
        this.taskId, this.continuousNotificationId);
      await this.ensureCancelListener();
      this.startHeartbeat();
      await this.publishTemplate(TITLE, this.lastFileName, this.lastPercent < 0 ? 0 : this.lastPercent);
    } catch (e) {
      hilog.error(DOMAIN, TAG, 'MODE_DATA_TRANSFER start failed: %{public}s', JSON.stringify(e));
      this.taskId = -1;
      this.fallback = true;
      this.requestSuspend(TITLE);
      await this.publishTemplate(TITLE, this.lastFileName + '（请保持前台）',
        this.lastPercent < 0 ? 0 : this.lastPercent);
    }
  }

  private async publishTemplate(title: string, fileName: string, percent: number): Promise<void> {
    if (this.stopped) return;
    const value: number = Math.max(0, Math.min(100, Math.round(percent)));
    const text: string = (this.phaseActive && this.phaseWarn && !this.phaseTitle.startsWith(INSTALL_TITLE))
      ? fileName + '（请保持前台）' : fileName;
    try {
      const enabled: boolean = await notificationManager.isNotificationEnabled();
      if (!enabled) {
        await notificationManager.requestEnableNotification(this.ctx);
      }
      const template: notificationManager.NotificationTemplate = {
        name: 'downloadTemplate',
        data: { title, fileName: text, progressValue: value }
      };
      let req: notificationManager.NotificationRequest;
      if (this.taskId >= 0 && this.continuousNotificationId > 0) {
        // DATA_TRANSFER 进度上报：必须用 startBackgroundRunning 返回的 notificationId
        // 且通知类型为实况窗（typeCode=8 上传下载），系统才会重置 10 分钟进度计时器。
        const live: notificationManager.NotificationSystemLiveViewContent = {
          typeCode: 8,
          title,
          text
        };
        req = {
          id: this.continuousNotificationId,
          notificationSlotType: notificationManager.SlotType.LIVE_VIEW,
          content: {
            notificationContentType:
              notificationManager.ContentType.NOTIFICATION_CONTENT_SYSTEM_LIVE_VIEW,
            systemLiveView: live
          },
          template
        };
      } else {
        req = {
          id: PROGRESS_NOTIFICATION_ID,
          notificationSlotType: notificationManager.SlotType.OTHER_TYPES,
          content: {
            notificationContentType: notificationManager.ContentType.NOTIFICATION_CONTENT_BASIC_TEXT,
            normal: { title, text }
          },
          template
        };
      }
      if (this.agent !== null) req.wantAgent = this.agent;
      await notificationManager.publish(req);
      hilog.info(DOMAIN, TAG, 'downloadTemplate published id=%{public}d title=%{public}s percent=%{public}d',
        req.id, title, value);
    } catch (e) {
      const msg: string = JSON.stringify(e);
      // 1600009：通知已被取消/停止，任务收尾时的并发发布属预期，不刷屏。
      if (!msg.includes('1600009')) {
        hilog.warn(DOMAIN, TAG, 'publishTemplate failed: %{public}s', msg);
      }
    }
  }

  private startHeartbeat(): void {
    this.stopHeartbeat();
    this.heartbeatTimer = setInterval(() => {
      if (this.stopped || this.taskId < 0) {
        this.stopHeartbeat();
        return;
      }
      // 每 30 秒刷新唯一进度通知，保持通知栏进度可见与系统活跃度。
      this.publishTemplate(this.currentTitle(), this.progressText(this.lastFileName),
        this.lastPercent < 0 ? 0 : this.lastPercent);
    }, HEARTBEAT_INTERVAL_MS);
  }

  private stopHeartbeat(): void {
    if (this.heartbeatTimer >= 0) {
      clearInterval(this.heartbeatTimer);
      this.heartbeatTimer = -1;
    }
  }

  update(fileName: string, percent: number, force: boolean = false): void {
    const value: number = Math.max(0, Math.min(100, Math.round(percent)));
    const now: number = Date.now();
    if (!force && now - this.lastUpdateMs < UPDATE_INTERVAL_MS && value === this.lastPercent) return;
    this.lastUpdateMs = now;
    this.lastPercent = value;
    this.lastFileName = fileName;
    this.publishTemplate(this.currentTitle(), this.progressText(fileName), value);
  }

  private async stopContinuousTask(): Promise<void> {
    this.stopHeartbeat();
    if (this.taskId < 0) return;
    const id: number = this.taskId;
    const noticeId: number = this.continuousNotificationId;
    this.taskId = -1;
    this.continuousNotificationId = -1;
    try {
      await backgroundTaskManager.stopBackgroundRunning(this.ctx, id);
      hilog.info(DOMAIN, TAG, 'stopBackgroundRunning ok taskId=%{public}d', id);
    } catch (e) {
      hilog.warn(DOMAIN, TAG, 'stopBackgroundRunning failed: %{public}s', JSON.stringify(e));
    }
    if (noticeId > 0) {
      try {
        await notificationManager.cancel(noticeId);
      } catch (e) {
        hilog.warn(DOMAIN, TAG, 'cancel continuous notice failed: %{public}s', JSON.stringify(e));
      }
    }
  }

  async stop(): Promise<void> {
    this.stopped = true;
    this.stopHeartbeat();
    await this.endPhase();
    if (this.cancelListenerRegistered) {
      this.cancelListenerRegistered = false;
      try {
        backgroundTaskManager.off('continuousTaskCancel', this.onCancel);
      } catch (e) {
        hilog.warn(DOMAIN, TAG, 'off continuousTaskCancel failed: %{public}s', JSON.stringify(e));
      }
    }
    await this.stopContinuousTask();
    if (this.fallback) {
      this.fallback = false;
      try {
        await notificationManager.cancel(PROGRESS_NOTIFICATION_ID);
        hilog.info(DOMAIN, TAG, 'fallback notification cancelled');
      } catch (e) {
        hilog.warn(DOMAIN, TAG, 'cancel fallback notification failed: %{public}s', JSON.stringify(e));
      }
    }
  }
}
