> 2026-11-26后续：用户委托按推荐最优解直接推进，本文待答/未实施为历史状态。恢复/默认备份复制接纳、旧程序库来源入口和普通工程录像读取已实施并后台/正式headless验收，见[模块记录](legacy-data-handoff-migration-20261126.md)。旧浏览器偏好/最近记录schema转换不由本模块宣称完成。

# 跨版本数据入口与待决承接策略

## 已确认的当前入口

| 数据 | 旧版实际来源 | 当前原生入口 | 状态 |
| --- | --- | --- | --- |
| 恢复记录 | platform_recovery.rs app_data_dir/recovery，Tauri identifier art.moonpx.moonsprite；Windows APPDATA/art.moonpx.moonsprite/recovery | Editor::recoveryDirectory只读LOCALAPPDATA/MoonSprite/Native/recovery及显式测试覆盖 | 未自动导入/枚举旧版目录 |
| 更早旧恢复根 | platform_recovery.rs::migrate_legacy_data从APPDATA/moonsprite/recovery迁到当时当前根，仅目标目录不存在时复制 | 原生无此步骤 | 未承接 |
| 默认工程备份 | platform_files.rs project_backup_directory → app_data_dir/project-backups | Editor::projectBackupPolicy默认palettePreferencePath父目录/project-backups；配置目录可覆盖 | 编解码/旧命名查找已支持，但默认根不同，未自动发现旧根 |
| 更早本地录像库 | APPDATA/art.moonpx.moonsprite/timelapse-v1 | timelapse_session.h legacyLibraryRoot、readLibraryFrameWithLegacy；Editor::applyDocumentPreferences和打开录像入口实际传入该根 | 已有读取回退接线，不能登记为全部未承接 |
| 旧版当前本地录像库 | platform_timelapse.rs::root → 旧版executable_directory()/timelapse-v1 | 原生executableLibraryRoot指向当前原生程序目录，另只回退上述AppData根 | 旧/新程序不在同目录时，旧程序旁录像库没有来源配置或自动承接 |
| 偏好及最近记录 | 旧renderer storage/localStorage的独立schema | 当前原生独立txt/json记录，home-recent.txt回退只针对更早原生文件 | 不是直接复制旧localStorage文件可转换；本轮未逐项定义导入方案 |

依据仅为当前源码和配置，不访问用户APPDATA/LOCALAPPDATA，不推断机器上实际有旧数据。native_session_state.h的登记明确其只迁移会话标记行为并保留Native隔离，不承担旧数据复制；没有找到本轮允许静默改变该边界的明确用户决定。

## 为什么需要策略决定

功能迁移要求不能静默改变产品语义。当前原生已接入恢复期限清理；直接枚举旧目录并调用同一清理入口会作用于旧版原件。旧/新恢复ID或备份名称冲突的覆盖规则也没有既定取舍。因此已向用户提出一个新问题：复制承接、保留原件/冲突两份（推荐），或保持隔离并提供手动导入。它不重复已有PNG/Lua/字体等问题。

## 可审阅的推荐行为

只复制旧版恢复及默认备份到原生所有的目录，保留所有旧原件；第一次承接不把已有原生记录覆盖掉。同一来源/版本需有可重复识别的承接记录，防止每次启动重新引入已经显式删除的副本。冲突两份保留意味着恢复ID/元数据必须一致地映射，不能仅改文件名或把别的记录描述套给旧payload；备份沿用原路径稳定哈希身份，不因移动根改变项目归属。

复制前后需保证旧版同时写入不会产生描述/工程混搭；不以“文件复制返回成功”证明成对一致。新建副本在完成和验证前不可被原生清理/列表当作完整记录；失败不覆盖旧/新已有数据，并保留重试信息。原生期限策略只作用于被原生接纳的副本，不能借升级删除旧原件。没有批准前不实现共用旧目录、自动复制、自动移除或批量偏好转换。

最低验收使用测试自有旧/新根：无旧根、正常两文件、孤儿工程、坏描述、同ID冲突、重复启动、失败重试、旧版写入变化、备份组/旧flat命名及来源原件逐字节保持。旧录像引用需按实际数据链核对，不能假设copy恢复文件就携带外部录像。实际窗口提示/导入入口需按用户选择后实现并另验收。

## 当前结论

跨版本恢复/默认备份数据入口是功能缺口，格式读得懂不代表默认能发现旧数据。本轮只有源码确认和待决方案，无用户数据读写、无生产改动、无新增运行通过结论。等待用户决定该模块的依赖分支；其余后台迁移工作不因此被自动判定整体阻塞或暂停。

## 本地录像引用链后续复核

已沿实际调用链确认：Editor::applyDocumentPreferences为载入文档建立Session，传原生程序库和旧AppData库；Session::reader捕获这两个路径；保存入口将reader冻结进worker，runCapturedSave的portableTimelapse分支逐帧读取并去掉local引用；视频/预览入口同样使用Session。故AppData根的回退确实接通，而非仅有一个无人调用的函数。

旧版当前platform_timelapse.rs::root使用旧版可执行文件旁timelapse-v1，read_timelapse_frame只在该文件缺失时回退AppData库。原生有同样的两级算法，但第一级已经是原生可执行文件目录，不能据此声称找得到旧版可执行文件旁的库。工程local引用只有store/chunk/offset/length/checksum，不包含旧版程序绝对路径，无法仅靠工程文件推导旧安装位置。

因此数据承接方案还需要旧程序录像库来源（用户指定或已确认安装路径），并复制/关联实际引用的chunk，不猜测工程目录旁的同名库。新库已存在但校验失败时不能悄悄改用旧库，因为旧版明确只有NotFound允许回退。现有localRecordingReadContract及portableSaves已分别覆盖当前回退/损坏优先/缺帧失败不发布和携带保存链，本轮未重复运行它们，也不把这些既有样本当作旧程序目录已承接。

本轮仍未实施承接、读取用户目录或增加运行通过结论。上次已提交的复制/手动导入选择继续待答，不擅自把无回答视为批准。实际旧版录像库路径的确定在用户选择承接方式后处理，不能先扫描用户磁盘寻找。
