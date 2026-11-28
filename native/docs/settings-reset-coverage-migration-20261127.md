# 全部设置重置：原生接收文件覆盖与恢复记录归档（2026-11-27）

实际旧版 `PreferencesDialog.tsx::resetAllSettings` 调用 `clearStoredValuesExcept`，仅保留recent-projects、gallery-pins、WORKSPACE_LAYOUT_STORAGE_KEYS及extension-runtime前缀。执行真实storage/workspace-layout/home-history模块的内存Storage检查，12个设置键被清除，38个受保护键（含窗口/浮动/弹出栏目/工作区及扩展私有键）保持；常量均来自实际源码，结果 `build/settings-reset-legacy-oracle.json`。原生资源保护不是把同属localStorage的命名新建/导出预设全部排除的依据；归档仍保留原件。

补齐resettableRecords中遗漏的：tool-brush-profiles-v1.txt、tool-rail-memory-v1.txt、recent-colors-v1.txt、new-document-presets-v1.txt、export-presets-v1.txt、moonsprite.home-sections.v1、moonsprite.home-file-display-formats.v1、moonsprite.home-section.v1、moonsprite.home-project-layout.v1、moonsprite.home-recent-privacy.v1、moonsprite.latest-release-seen，以及原生brush-write-transaction-v1.bin恢复记录。其余原有已登记设置继续归档。主窗口、popup-panel-sizes及工作区布局属于旧版明确保留，不能扩大清理。

显式重置使用已有物理目录锁的Archive访问模式，锁住目录而不先解析/重放恢复记录；与接收文件一起原字节归档，所以未完成、损坏或外部冲突记录也能安全重置，重启不会重放旧设置。正常读写仍使用默认Recover模式，未放宽其校验/冲突保护。预检普通文件/拒绝目录和符号链接、失败逆序回滚、备份目录保留均继续使用原resetStoredSettings实现。

归档成功后清空共享最近颜色及导出预设缓存，允许后续有效保存；此前因损坏接收文件形成的readable保护也解除。失败前不改变这些缓存/保护标记。当前打开工程及文档工具会话按旧版继续保留，不重建作品或加入历史。命名新建预设每次新对话框读取，归档后由现有加载器得到默认空库。标准工具栏组记忆在存储中被清除，现有活动工具/UI缓存不额外重设计。

现有headless生产写入检查增加真实重置：独立期望检查12项确实在归档表，受保护窗口/工作区/最近工程/图库pins/扩展及未知用户文件不在表；逐文件备份字节一致，后来配置被锁时所有已移动文件回滚，非普通接收路径预检拒绝，重复重置不复活配置。损坏的opaque恢复记录与实际终止进程留下的记录分别被归档，正常ReadScope重开无工具文件重放；笔刷/色板/工作区/恢复/录像目录内容保持。不是模拟窗口点击或操作用户配置。

brush-preference-write与editor-preferences两项CTest通过，5.19秒和0.05秒（总5.33秒），`build/settings-reset-coverage-ctest.log`。窗口确认取消/Escape/关闭、真实控件默认值及最近颜色/预设缓存保护诊断已同步，但用户保持桌面停止，仅编译不运行。既有旧阶段文档把命名预设一概排除的表述由此纠正，备份原件/不删除用户资源继续有效；不以本项声明整体迁移完成。

来源1277、编辑器756、架构756源码/312目标及diff已通过；最终正式Release补记如下。

正式Release构建退出0，日志 `build/settings-reset-coverage-build.log`，包括共享设置头涉及的完整依赖重编和更新后的窗口诊断；最终exe中已核对新增缓存诊断字符串存在，仅是编译产物检查。唯一正式exe `build/Release/moonsprite-native.exe` SHA256：`3D71071B9A4D9CCD398B19DC3D098D21D4BB5CF0A987FAE15F9985308598D335`。未启动正式程序、窗口/CUA或访问真实用户配置；没有执行设置重置到用户目录。
