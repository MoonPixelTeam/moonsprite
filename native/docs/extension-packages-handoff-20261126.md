# 已安装扩展目录跨版本承接（2026-11-26）

依据为legacy/src-tauri/src/platform_extensions.rs：可执行文件旁extensions目录、ID目录/manifest.json、sideload读取、普通目录安全检查、.state.json启停及seededBuiltin/builtinRevisions状态。检查与合并复用既有RuntimeDirectory::inspect与ExtensionState精确整数编解码，不另写清单或版本规则。

来源只从已配置/已注册旧程序的extensions目录发现，目标为唯一正式程序旁extensions。冻结所有资源文件（含未声明资源），完整目录清单复核，拒绝链接/异常文件，初版套用了256文件/256MiB解包预算（后由sideload流式模块按旧版目录规则移除）；冻结后使用现有原生检查器校验。源目录和状态只读。

先建立持久导入意图并归档完整旧目录，再在目标extensions的隐藏暂存目录复制/验证。启停状态在目录可见前发布，原生既有启停选择优先，旧停用扩展不短暂启用。保留原ID和所有资源字节，不改名重装。同ID原生目录保留，旧目录归档；删除后的新旧源版本也通过稳定ID预留记录防止复活。隐藏prepared标记区分发布前暂存和已移动完成，即使发布后尚未写完done就中断，再删除原生目录也不恢复。

Builtin状态沿用原生codec保留u32/u64（含UINT64_MAX），不经过double。原生同ID既有状态和其它ID保持；不修改原生同ID包。空目录保留。长路径必要适配为Win32扩展路径前缀，避免深层归档的原子写临时文件受MAX_PATH限制；不通过删除数据/换交付目录解决。

检查范围：源码/后台文件与状态承接。不会增加HTML/DOM/WebView兼容；已导入包的实际可执行能力仍由现有原生扩展能力子集决定，未知功能不能因此算已迁移。桌面操作继续停止。最终构建/运行证据在完成后补记。

后台最终检查：legacy-data-handoff CTest通过（2.18秒），新增固定60字符父目录，使隐藏暂存清单路径稳定超过MAX_PATH；冻结、目录创建、检查器和原子写均走扩展路径。规范化比较/父级检查先去掉Win32前缀，避免把\\?虚拟根当真实祖先；现有恢复/备份/笔刷检查同轮通过。测试还覆盖来源发现、原生同ID整包和状态优先、原生独立启停状态、锁定源失败/解锁恢复、完整资源、UINT64_MAX、发布中断后删除、旧源新版本不复活。

正式交付复核：build/extension-packages-handoff-release-build.log退出0，正式exe SHA256 807D9D51A02CFD78E01D5AB3C95C242C41A1FDAE535F117F0DF3C03F61321F65。隔离AppData正式CLI首轮退出0、重复退出0，既有30条浏览器承接和原生修改/删除保护无回归；该CLI故意不提供extensions目录，不向Release实际扩展库写测试包，包资源承接证据来自上述隔离CTest，不将CLI的extensions=0表述为真实包迁移通过。证据build/extension-packages-handoff-cli-result.json。来源1266文件、架构749源码/309目标通过。桌面与扩展代码实际执行未验收。

后续纠正：压缩包配额不适用于旧版直接加载目录，本模块最初使用的256文件/256MiB/1024目录项边界已由[sideload流式承接](sideload-streaming-migration-20261126.md)移除；资源改为冻结句柄与分块SHA/原子复制。其它原生扩展API/旧HTML功能缺口保持原登记，不因目录承接改变完成状态。
