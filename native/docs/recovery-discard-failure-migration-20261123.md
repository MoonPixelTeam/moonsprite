# 恢复草稿删除失败与保留（2026-11-23）

依据recovery-service.test.ts要求discard透传删除失败、workspace-commands-recovery.ts的自动保存抑制及恢复卡片语义。旧platform_recovery.rs吞掉两次remove_file错误，已登记GAP-014要求原生纠正，不把旧错误成功返回当作兼容目标。

核对现有原生删除发现：payload先删除，随后metadata失败时，UI保留记录但工程已丢失。现将完整且descriptor匹配的临时文件、正式工程、pending描述及JSON描述先统一取得Windows DELETE／READ_ATTRIBUTES句柄，检查只读／目录属性，全部通过后才按原有顺序删除。句柄持有至删除结束，已有不共享删除的读取者使检查提前失败；不存在的文件继续幂等成功。保留原目录身份互斥、临时文件归属检查、ASCII错误码、异步UI操作及失败后的自动保存抑制。没有清理任何不匹配的临时文件或用户数据。

验证使用独立测试目录中的实际Windows文件句柄及只读属性：分别保护payload和JSON，断言失败后两份文件字节完全一致、记录可列出、工程可解码；解除后重试并重复删除成功。首页流程通过真实卡片操作锁定／只读JSON，保留当前像素、恢复卡片和抑制状态，随后实际卡片重试成功。既有中断写入、跨进程锁、恢复读写及保存清理回归保留。

唯一正式recovery-discard-preflight-build成功；CTest editor-recovery及saved-recovery-cleanup均通过，共5.09秒；真实--home-recovery-check 2.379秒exit0。

此保证覆盖删除开始前已存在的共享／访问失败。不是多文件物理原子删除：外部不遵守目录互斥的进程、权限在检查后变化、硬件故障或进程中断仍可能造成部分删除，不声称这些情形已完成验收。来源覆盖1158文件及证据快照通过；strict保持1，整体INCOMPLETE。
