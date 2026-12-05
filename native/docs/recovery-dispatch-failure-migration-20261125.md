# 自动恢复准备与线程派发失败

## 旧版契约与原生缺口

`legacy/src/renderer/src/store/recovery-service.ts::saveTarget` 仅在编码和写入成功后登记恢复修订；`enqueue` 在前一任务失败后仍接下一任务。`recovery-service.test.ts` 的“reports autosave failures while keeping the queue usable”要求失败可见且下一次仍可保存。

原生 `RecoverySession::tick` 原先在同步路径构造/推进快照、创建后台线程。快照准备或线程派发异常会直接逃出 tick。特别是准备完成后已经 reset snapshot，再由 std::async 拒绝启动，会遗留 in-flight ticket；下一 tick 不重新构造快照便尝试访问它。既没有正常错误回执，也不能保证后续恢复队列可用。

## 实现

同步快照准备到线程派发统一捕获标准异常：按失败完成 ticket，清空 ticket/snapshot，保留恢复身份、源记录及已有成功基线，将错误返回原有编辑器可见通道。没有登记失败修订为成功，没有添加立即重试循环。正常定时间隔或显式 force 再试沿用原入口。

复用已有清理任务 executor 形态，供自动恢复派发作故障注入；生产仍使用 std::async。executor 必须启动前拒绝，或返回拥有任务的有效 future。无效 future 显式报告失败。此接口是线程资源故障的必要原生验证适配，不改变旧版恢复内容或调度产品语义。

## 后台证据与限制

新增定向 CLI `editor-recovery-tests <自有目录> --autosave-dispatch-only`：实际注入 bad_alloc、线程资源不可用、无效 future。修正前检查退出 1，修正后退出 0。验证错误回执、任务状态回收、失败修订未去重、原恢复工程/元数据逐字节保留、作品像素/身份/历史/dirty 不变、非强制下一 tick 不盲重试。随后走生产 std::async、真实编码和磁盘提交，重新载入确认像素一致。

既有 saved-recovery-cleanup 检查通过（0.11 秒），覆盖相邻的保存清理与持久错误回执。来源登记覆盖 1228 文件及快照通过。定向测试构建存在既有 storeChild 的 wchar_t→char C4244 警告，位于原测试第 52 行附近，与本修正无关，未宣称零警告。

旧版 recovery-service.test.ts 实际 8/8 通过（完整进程 9.63 秒，测试 206ms）。唯一正式 Release 构建退出 0，SHA-256：`0d9378daaa34906f31afd4015c4eb236adf0c95e60ac30c11bb12fa86da6c45d`。构建日志：`native/build/autosave-dispatch-build.log`。用户要求继续保持桌面停止，本轮未启动桌面。此证据不能解释历史 child9436 的 Cannot commit recovery 根因，不能代替真实隔离满盘、设备及长期验收；整体迁移仍未完成。
