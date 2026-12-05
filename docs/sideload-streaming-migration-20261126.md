# 手工扩展目录与流式承接（2026-11-26）

旧版证据：platform_extensions.rs 的压缩包inspect_archive使用MAX_PACKAGE_FILES=256和MAX_UNPACKED_BYTES=256MiB；ensure_safe_directory/manifest_from_directory直接加载目录只校验普通目录、链接、规范路径归属和清单，不施加这些ZIP资源配额。上一模块误将压缩包限制用于已安装/sideload目录，本模块纠正该差异。

移除目录承接的256文件、256MiB资源合计/单文件以及1024目录项限制。资源冻结保留现有拒绝写入/删除的源文件句柄，文件内容以1MiB以内块执行SHA256和复制，不把所有资源读入Bytes。源/原生状态读取也不增加低于既有原生状态解析器的文件上限。目录/清单验证仍复用RuntimeDirectory，原ID、资源内容、启停、冲突归档、稳定ID预留与中断恢复语义保持。

writeAtomicChunks与writeAtomicBytes共用原原子写入协议：CREATE_NEW私有临时、分块、flush、close、校验/备份钩子、rename；失败只关闭/移除本次创建的临时。系统流式接口复用相同WindowsFileOperations与全进程临时序号，没有第二种提交语义。资源读取失败会终止提交，既有目标保留。

必要检查：真实夹具含256MiB+17字节资源（首/中/尾非零标记）、300个小资源、1030个空目录，验证迁移、长度/内容采样和重复不再导入；合并原扩展长路径/冲突/删除/冻结失败与工程恢复/备份/笔刷检查，legacy-data-handoff通过18.22秒。atomic-write通过，含逻辑4GiB+17偏移的4097块、读取失败时不发布并清理，以及原有磁盘满/短写/flush/校验/替换失败。测试的4GiB是逻辑偏移验证，不声称实际写入4GiB。

正式构建与无窗口入口复核完成后补记。桌面仍停止，扩展代码未执行，整体迁移仍未完成。

最终交付：正式Release构建退出0，build/sideload-streaming-release-build.log；最终legacy-data-handoff及atomic-write两项CTest通过19.00秒（18.92/0.02秒）。正式exe隔离无窗口CLI首次30条、重复0条，原生修改/删除及源库SHA保留；CLI未提供包目录，未向实际扩展库写测试包。大目录迁移证据来自上述真实隔离文件夹CTest。build/sideload-streaming-cli-result.json记录exe SHA256 5007E8BE55751E883692E1358B221160F018625BD001DD7FD975ABBB379C9B13。来源1266文件、架构749源码/309目标通过。旧模块的超预算手工目录缺口已关闭；桌面/扩展代码实际执行和整体迁移仍未完成。
