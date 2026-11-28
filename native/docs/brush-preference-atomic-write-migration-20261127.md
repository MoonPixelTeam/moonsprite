# 工具偏好文件原子发布与失败重试（2026-11-27）

旧版实际来源：`workspace-session.ts::persistToolSettings` 构建完整工具快照，`tool-preferences.ts::saveToolSettings` 经 `storage.ts::writeStoredJson` / setItem 发布；单次存储拒绝不能把原值截断。原生保留既有十个接收文件、独立选区/平滑文件以及LatestTaskQueue原生适配，本模块修复其中单文件发布失败会破坏旧值的部分。

原生writeBrushBatch此前仅最后三个文件原子写入，前七个使用ofstream直接截断覆盖。saveSelectionPreferences也未开启流异常/检查流失败，写入失败后仍可能继续排队保存；saveSmoothPreferences虽检查异常，但已直接覆盖旧文件。现把既有BrushWrite、文件顺序、readable保护和批量循环提取为共用头，所有文件复用现有writeBinaryFileAtomic的同目录CREATE_NEW/写入/flush/replace/失败清理机制。选区和smooth使用同一文本发布入口，失败进入既有错误通道；smooth自身文件成功后才排队相关工具快照。

没有改变文件名、字段、默认值、版本、来源目录或异步队列合并/回执/停机排空策略。前七个文件与选区/smooth此前是Windows文本模式，新入口保留CRT的LF→CRLF字节转换；最后三个保持原二进制LF和空记录拒绝。未把换行变化当作迁移优化。原窗口队列失败恢复夹具只初始化七项而检查忽略后三项的潜在错误，现补齐全部十项；该窗口诊断只编译不运行。

新增无窗口测试直接调用正式写入入口及系统原子writer：自有目录逐一锁住十个文件，允许FILE_SHARE_WRITE但拒绝删除共享，使旧ofstream本可覆盖而原子替换必须失败；检查原文件完整保留、此前文件已发布、之后文件未写、私有tmp清理，释放锁后显式重试全部成功。字节期望通过真实原CRT ofstream独立生成，包含LF/CRLF/内嵌NUL；检查后三个unreadable文件不尝试发布、选区/smooth失败保留及重试。真实LatestTaskQueue从错误目录回执转到40次合并后的最新完整快照也通过，错误目录原文件保留。

完整brush-preference-write CTest通过1.14秒（总1.22秒），日志 `build/brush-preference-atomic-ctest.log`。测试只操作当前构建目录下自有brush-preference-write-owned，不访问用户设置、工程、恢复或剪贴板，没有删除用户数据、窗口/CUA或真实满盘操作。

边界：此处原子性是单文件发布。十文件整体仍按原生既有顺序独立提交，测试明确核对失败前已发布的前缀；未冒充旧单键快照的跨文件崩溃事务一致性。真实满盘/长期/桌面提示验收及整体迁移仍开放。来源1276、编辑器755已通过；最终架构及Release结果补记如下。

正式Release及headless测试目标同轮构建退出0，日志 `build/brush-preference-atomic-build.log`；唯一正式exe `build/Release/moonsprite-native.exe` SHA256：`1717EB6215DF146B4FFBB9CC01538DD63AEA1010AD8EDDA3C1F51CE760EE109E`。来源1276/编辑器755/架构755源码311目标/diff通过，没有运行窗口诊断或重跑无关测试。
