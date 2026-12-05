# 恢复列表任务启动失败

## 依据与缺口

`legacy/src/renderer/src/store/workspace-commands-recovery.ts::restoreRecoveries` 在 list 失败时清空列表、报告 `workspace.recovery.readError`，之后显式读取仍可再次执行。`recovery-service.ts::list` 直接传递平台读取结果。

原生 `Editor::loadRecoveries` 原先先调用 beginLoad（置 Loading），再读取恢复目录并启动 std::async。目录准备/线程创建若同步抛错，没有 future 可供 homeRecoveryTick 接收失败，catalog 永久处于 Loading，后续 beginLoad 均拒绝。源码已确认该路径；没有声称在用户机器上实际发生过线程资源耗尽。

## 实现与验证

沿用现有 catalog 状态机，增加 dispatchLoad 包住 beginLoad 与任务启动；启动失败走现有 loadFailed，保留诊断。编辑器使用已有本地化 readError 并 refresh。后台执行中的失败继续由现有 homeRecoveryTick 处理。startupOnce、加载中不重复启动、手动刷新重试语义保持；没有自动盲重试。

Release recovery-catalog-tests 自有目录检查通过：bad_alloc、system_error、非标准异常均进入 Failed；启动一次限制不被重试绕开；手动加载可重试；加载期间不会再次派发。然后实际 std::async→listRecoveryRecords→loaded 使用自有磁盘 json/payload，确认原名称和原始json逐字节不变。列表不完整解码opaque payload，不冒充工程恢复/窗口验收。

来源登记1228文件和快照通过。2026-11-26恢复暂停前构建：旧进程句柄缺失且无编译器进程，旧日志未到链接结束；继续同一正式目标增量构建退出0。产物SHA-256：`4a1436350b69cc053aeb5e1babcb5b066516a608bbf59c335271336a45fbac78`，日志 `native/build/recovery-catalog-dispatch-resume-build.log`；用户明确保持桌面停止，因此本轮未执行菜单/界面点击或启动程序。整体迁移、恢复桌面验收、真实满盘和历史提交故障继续开放。

## 相邻路径仍需处理

源码复查确认 `editor_home_recovery.cpp::discardHomeRecovery` 另有独立启动边界：先从会话移走之前的future，再在 std::async 捕获中移入；若启动抛错，主线程可能等待捕获future销毁，且恢复放弃ID已设置但没有结果future。此路径未被本轮列表dispatch修正覆盖，后续需保留前驱任务所有权并返回既有discardError。没有执行用户删除操作或把现有真实锁拒绝测试当作线程启动验证。

2026-11-26更新：上述放弃启动边界已由[完整派发修正](recovery-discard-dispatch-migration-20261126.md)实施并通过正式构建和后台定向检查，不再登记为未实施。实际窗口仍未验收。
