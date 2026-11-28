# 扩展存储快照发布修正（2026-11-25）

旧版来源是 `legacy/src/renderer/src/core/extension-runtime.ts` 的 extensionStorage、对应测试，以及 `legacy/src-tauri/src/platform_storage.rs` 的临时文件／刷盘／原子发布失败契约。浏览器localStorage到私有Windows JSON文件的必要适配仍保留原命名空间、JSON编码、配额、键排序和失败不发布内存。共享原子写入器的其它工程／图片／恢复调用方不改变提交方法。

## 实际触发证据

上一轮完整extension-js在观察器保存中报告ReplaceFileW 1175。现有代码已经只写一个未发布临时文件，不能把二次提交当成这次失败的原因。独立探针按相同小文件工作负载创建／写入／Flush／关闭，再直接发布并回读；每种条件最多256次，失败即停，不重试：

| 发布方法 | 无保留句柄 | 保留允许删除共享的旧快照 |
| --- | --- | --- |
| ReplaceFileW | 完成200次，第201次错误1175 | 256次通过 |
| MoveFileExW覆盖 | 256次通过 | 首次错误5 |
| FileRenameInfoEx POSIX | 256次通过 | 256次通过 |

另以不允许删除共享的句柄验证POSIX发布：首次错误32，旧文件保持。证据位于 `native/build/snapshot-1175-probe-639311806123913493/result.json` 和 `native/build/snapshot-posix-probe-639311806760535346/result.json`，探针脚本与所有现场均保留。第一次POSIX探针没有为Win32绝对路径补NUL终止，曾生成带额外尾字符的测试文件；修正缓冲区终止后才取得表中结果，不把该失败算通过，产品实现从首次实现就包含终止和零初始化。

这些证据证明单次直接ReplaceFile在当前NTFS环境也会触发1175，并说明MoveFileEx不能替代旧快照语义；没有定位外部过滤器或内核内部原因，也不声称全部Windows竞争已消失。

## 原生适配

扩展存储仍通过现有atomic_write.h进行CREATE_NEW、分块WriteFile、Flush、关闭和失败时本次临时文件清理。已有目标的发布改为对该临时文件获取DELETE句柄，再调用一次FileRenameInfoEx，使用REPLACE_IF_EXISTS与POSIX_SEMANTICS；缓冲区为零初始化、绝对UTF16路径和完整NUL终止。旧的delete-sharing读句柄保留旧文件对象，新路径读取完整新值；不启用忽略只读的标志，非协作占用和只读仍报错。句柄通过RAII关闭，内存仍只在磁盘成功后交换。目标不存在时继续原有不覆盖的MoveFileExW／MOVEFILE_WRITE_THROUGH，保留首次创建的写穿透与缺失观察后不覆盖竞争者的规则。没有失败重试或先删除目标的流程。

这是Windows桌面私有存储的提交适配，不引入新存储格式、队列、配额、架构或产品操作。所用Windows接口为FileRenameInfoEx／POSIX语义，运行环境需支持该接口（Windows 10 1607起）；不增加旧Windows版本回退路径或静默降级。

## 回归范围

现有extension-storage检查增加两组各256次小文件写入与实际磁盘重开，包括中文路径、保留旧快照逐字节语义、只读拒绝后内存／磁盘旧值保持和资源移除。原配额／Unicode键／类型／占用下set和remove拒绝／清理／同实例恢复／另一实例改值后重新保存检查不变。测试入口改为wmain，保留中文工作区文件参数；首次构建遇Windows small宏与测试局部变量冲突，改名snapshotPath后构建，不改变断言。

完整extension-js仍运行原有生产观察器、事件顺序、脚本／窗口／资源／存储等检查；不会只选上轮服务测试代替这次完整验收。无用户工程或扩展数据删除，无新图标、UI、版本、发布、外部工程或preview产物。整个功能迁移仍INCOMPLETE。

## 最终结果

唯一正式Release与相关测试目标构建成功（extension-snapshot-rename-final-build.log）。最终extension-storage2.69秒、完整extension-js14.44秒，两项17.18秒全部通过；共享atomic-write此前0.22秒通过，后续仅保留新文件原有MoveFileEx路径，没有修改其通用协议。正式同一程序`--script-entry-check --operation-events-only`真实退出0，4.1073639秒，见extension-snapshot-rename-formal-result.json。来源1210文件与快照、架构723源文件／302目标、diff检查通过，strict因其它迁移缺口保持1。

以上解除上一轮extension-service-dispatch-audit记录的当前生产观察器失败：使用修正后的完整扩展检查及正式入口验证，不将重跑旧代码通过当作修复依据。外部过滤器／内核具体原因仍未知；不把本模块结果扩大为任意文件竞争或硬件断电保证，整体迁移继续INCOMPLETE。
