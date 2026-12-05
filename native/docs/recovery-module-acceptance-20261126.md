# 自动恢复模块后台复核

本轮对最近相同恢复状态机的修正做一次完整后台验证。没有改生产行为，没有启动桌面；不能将此记录当作FS-006整条需求已完成。

## 当前实际结果

Release CTest定向 `^(editor-recovery|saved-recovery-cleanup|recovery-codec|recovery-catalog|recovery-display)$` 5/5通过，4.42秒。完整日志 `native/build/recovery-module-20261126.log`。正式程序SHA-256：`e63191a2d28e8062130d119fb102b89531f1ed41e1852e22a9c0162af808ad37`，沿用已完成的正式构建，本轮没有为文档再次编译。

| 已核对链路 | 当前后台证据 |
| --- | --- |
| 自动恢复内容及文档隔离 | 完整editor-recovery实际写入、读取，像素/稀疏偏移/透明RGB/链接共享身份，作品历史和修订保持 |
| 恢复后编辑/Undo/Redo/另存/重开 | editor_recovery_test.cpp的local-owner链实际执行，来源草稿保留，重开像素和链接关系保持；不是实际桌面关闭验收 |
| 跨进程和中断提交 | 完整editor-recovery的目录身份锁、多个进程、descriptor/payload/metadata中断、完整/部分临时文件选择与显式再提交 |
| 异常及删除 | 原有真实共享锁/只读失败保护，新增自动保存和放弃的线程派发拒绝、前驱任务所有权及显式重试全部纳入完整editor-recovery |
| 完整保存后的恢复清理 | saved-recovery-cleanup的身份约束、持久错误回执、前驱失败及重试 |
| 描述/列表/时间 | recovery-codec、recovery-catalog、recovery-display；额外元数据字段和557个实际旧版时间/期限标签；专项真实磁盘列表证据另见前轮记录 |

## 本轮确认的未迁移功能

旧版`legacy/src-tauri/src/platform_recovery.rs::list_recoveries`先调用`purge_expired_recoveries`，读取配置的保留天数夹到1–365；严格超过期限才删除。`recovery_timestamp_millis`将秒/毫秒/微秒/纳秒转成毫秒，元数据时间无法解析则用文件修改时间。需求`requirements-baseline/file-lifecycle.md`的FS-006/R04和`requirements/files.md`明确保留此条件。

当前原生`Editor::loadRecoveries`只调用`listRecoveryRecords(directory)`，没有传保留天数；`recovery_preferences.cpp::retentionStale`注明Preview only，实际只有菜单过期提示。`recovery_store.cpp`发现过程没有期限删除。因此期限清理是明确功能缺口，不能仅凭设置项、剩余天数显示或本轮5项测试通过宣称已迁移。

下一步应按旧版实际时间归一化和严格期限边界迁移整个列举/过期策略，并结合原生pending/临时payload协议、目录锁及删除失败保护；先在自有目录验证，禁止用用户恢复目录试删。不能简单对无元数据孤儿使用旧版不存在的删除规则，也不能让清理与在途写入破坏已有记录。

## 其他开放边界

用户仍要求保持桌面停止，近期焦点/表单长度及读取/放弃启动失败的实际窗口操作未验收。未知历史child9436提交错误缺原始诊断，真实隔离满盘、物理设备/DPI和长期运行仍开放。5/5并不穷尽整个需求，整体迁移保持INCOMPLETE。

## 后续实施更新

上述期限清理缺口已由[期限清理模块](recovery-retention-migration-20261126.md)补齐并通过自有磁盘/完整后台检查及正式Release构建。此页的“当前缺口”描述保留为发现时证据，以该模块最终记录为当前状态；实际桌面期限触发仍未验收。
