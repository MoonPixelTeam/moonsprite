# 工具参数十文件事务与中断恢复（2026-11-27）

实际旧版 `workspace-session.ts::persistToolSettings` 构建完整快照，经 `tool-preferences.ts::saveToolSettings` 与 `storage.ts::writeStoredJson` 一次setItem提交。上一轮只保证各原生接收文件完整，仍可能在失败后混用新旧参数；此记录实施十文件批次的一致性，不把独立specialized偏好文件算作同一事务。

保留原十文件名、字节格式、读取器、readable保护、LatestTaskQueue及现有单文件原子writer。新持久undo记录仅含固定文件索引、原存在性/字节及预期新字节，64MiB总预算和CNG SHA256校验；先原子发布记录，再发布各文件，完成后删除记录作为提交点。失败恢复旧批次；未确认完整提交的进程中断也在下次读取/写入前恢复旧批次。原来不存在的接收文件恢复为不存在。

目录锁直接复用 `recovery_store.cpp::DirectoryGuard` 的卷/文件身份及命名mutex方案，使用独立BrushPreferences命名空间。SHA256沿用 `legacy_data_handoff.cpp` 的CNG实现方式。整次loadSessionToolPreferences在读取器外持有同一锁，恢复失败则通过既有状态通道退出加载，不读取半批数据；独立墨水/动态/填充/魔术橡皮读取，以及墨水/动态独立写入也接入同一锁与恢复入口。没有新建偏好VM或替换工具状态架构。

恢复先检查所有接收文件：只能是本批旧值或预期新值。发现任何外部修改，或记录损坏/超预算/格式无效，则保留原件与恢复记录并报告错误，不覆盖外部内容，也不在发现冲突前先回滚一部分。恢复文件暂被锁住时保留记录，解除后显式再读/再写会继续恢复。停止/失败都不盲重试。

无窗口测试调用正式写入器并实际终止子进程：记录持久化后及十个接收文件发布后共11个位置，正常ReadScope重开均只见完整旧批次。新增缺失文件恢复、损坏记录拒绝、外部修改冲突保留；已有十目标真实锁拒绝、CRLF/嵌NUL字节oracle、保护接收文件、显式重试与LatestTaskQueue失败→最新快照回归同组运行。第一轮完整检查3.13秒（CTest总3.20秒），日志 `build/brush-preference-transaction-ctest.log`。随后补充活动writer/read scope隔离与恢复目标被锁的显式重试，最终结果见下方。

测试只操作native/build下自有目录，子进程CREATE_NO_WINDOW；没有窗口/CUA、用户设置/工程/恢复/剪贴板访问或真实满盘操作。此范围不证明OS断电/文件系统损坏、用户不遵守目录锁的任意并发修改、独立选区/smooth/airbrush/liquify等文件的全设置跨文件事务，或实际桌面错误提示。整体迁移仍未完成。

最终无窗口完整检查通过3.20秒（CTest总3.26秒），`build/brush-preference-transaction-accepted-ctest.log`；覆盖活动writer/read scope互斥、被锁恢复记录保留与解锁后恢复。首次新增隔离检查误沿用了前一“保护文件”场景的readable=false夹具，导致期望十项更新却实际正确保留后三项；已将该隔离夹具恢复为完整可读批次后重跑通过，未为此修改生产逻辑。失败日志 `build/brush-preference-transaction-final-ctest.log` 保留。

首选项重置在归档参数前，也持有同一恢复/读取锁，确保未完成记录先收敛，避免重置后旧记录再次重放。本次没有扩展重置文件目录；复核发现既有resettableRecords未列tool-brush-profiles-v1.txt，单独保留为后续重置覆盖缺口，不能因本事务模块通过宣布全部设置重置完成。

最终正式Release构建退出0，日志 `build/brush-preference-transaction-final-build.log`；唯一正式exe `build/Release/moonsprite-native.exe` SHA256：`76E9F6B5434E023C923269B0C3088A59FB7802785C24E1C5F16623F3A392CFBD`。源码登记1277、编辑器756、架构756源码/312目标和diff检查通过。未执行真实设置重置、窗口诊断或无关测试。
