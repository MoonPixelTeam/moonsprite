# 首页恢复记录失败提示（2026-11-24）

依据实际workspace-commands-recovery.ts的restoreRecoveries/discardRecovery catch路径，使用workspace.recovery.readError和discardError。删除失败保持恢复记录及已设置的recoverySuppressed，不回退自动恢复抑制。

本轮把原固定中文读取/删除失败状态改为当前界面语言的实际旧版消息。后台删除、等待已有写入、原始工程与sidecar保护、成功后清理来源、重试路径不改。现有原生进行中/成功提示和独立恢复打开窗口未在此条改写，不宣称整个恢复领域语言完成。

唯一正式Release构建成功；完整--home-recovery-check3.886秒exit0。真实Windows文件共享冲突下遍历九语言，验证每次错误文字、草稿文件及列表保留；原只读/占用sidecar保护、重试成功、恢复打开、保存清理、关闭保留、在途描述符、10000条目虚拟化检查继续保留并通过。读取失败文案接线已检查，未新增专门目录读取失败夹具；无新增人工截图。

来源1170文件及证据快照、diff通过；strict因整体已知迁移缺口仍退出1。全软件替换验收未完成。
