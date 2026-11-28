# 跨版本恢复、默认备份及录像承接（2026-11-26）

用户最新授权“不用提问，直接按照你推荐的最优解解决”。本模块采用已审阅推荐方案：复制接纳，旧原件不变，冲突保留两份；此前等待选择的状态由本次实施取代。

## 实际来源与入口

旧 `platform_recovery.rs::initialize_session_marker/migrate_legacy_data` 在启动阶段复制旧恢复根。旧 `platform_files.rs` 提供路径稳定哈希备份组及更早flat备份；`platform_timelapse.rs` 优先读取旧程序旁的库，只有NotFound才回退旧AppData。本轮复用现有原生工程准入、恢复成对提交、备份列举、录像CRC读取、编码和原子写入；不共用旧清理根，不复制会话标记、本地历史或浏览器localStorage。

正式非自动化主实例在创建编辑器之前，同旧版启动时机执行承接。仅枚举 `APPDATA/art.moonpx.moonsprite` 和 `APPDATA/moonsprite` 下的恢复／默认备份；新目录为现有 `LOCALAPPDATA/MoonSprite/Native`。自动诊断入口不执行用户数据承接。二次实例仍转交原主实例，不重复启动迁移。

旧程序位置优先使用原生目录内 `legacy-executable-v1.txt` 中的显式配置；没有配置时读取Windows卸载登记中DisplayName为MoonSprite的InstallLocation及其中MoonSprite.exe。只使用已登记位置，不扫描用户磁盘、不假设工程旁同名录像库。未登记的便携旧版可通过唯一启动入口指定：

```
native/start-native.bat --import-legacy-data "C:\旧版目录\MoonSprite.exe"
```

该模式在创建UI之前返回，同时记住来源位置并执行同一接纳函数。接受启动器附加的theme/cursors参数，缺参数／无效来源／失败只写stderr并返回非零，不打开错误窗口。报告位于原生数据根 `legacy-handoff-v1/last-result.txt`。这是一项显式的文件位置输入；没有找到来源不代表录像不存在，缺帧也不被悄悄丢弃。后续正常启动／再次显式调用重试，未添加计时盲重试或后台监视。

## 一致性、冲突与恢复

输入文件通过真实Windows只读句柄读取，禁止其它句柄的写入／删除共享，阻止读取时原子替换；payload和存在的sidecar一起保持到接纳结束。不在来源目录创建锁或迁移文件。完整工程先经过现有版本／结构／像素／预算准入；坏描述及没有描述的完整工程按payload内容名称和原文件时间承接，描述不参与作品名称/时间的接纳，即使名称一致也不采纳旧侧车时间；坏／不支持工程保持原件并报告。旧版两文件提交没有CRC绑定，不能从旧侧车证明其与payload属于同一历史修订，故不把不一致描述的名称套给作品。

新文件保留图层／帧／Cel／共享资源／透明RGB／参考资源，恢复ID改为合法稳定新ID，侧车同步映射；不占用旧ID或覆盖同名原生记录。备份保留原项目目录尾部的完整路径哈希，旧flat名称仍保留原路径哈希前缀和`.moonsprite.bak`，因此现有回档列表可发现；时间沿用来源mtime。大小写扩展承接旧Rust约定。

每个来源实际路径＋payload SHA256＋原描述共同形成的SHA256身份在原生`legacy-handoff-v1`保存独立账本。完整SHA用于账本，公开副本使用短展示ID，冲突再分配后缀并持久记住目标，避免长目录叠加64位十六进制叶名及原子temp超过Windows路径长度。原子写入接纳意图先于发布，现有恢复描述/payload/metadata协议负责可发现的一致副本，成功后才标记完成。发布后进程退出可按意图继续；既有目标字节不符时拒绝覆盖。完成记录保留，即使副本后来被用户删除或被原生期限清理，也不重新复活。

原生目的根以卷/目录文件身份互斥，路径大小写别名不绕过锁；输入使用句柄最终路径稳定识别。来源与目的不能互相包含，路径检查忽略Windows大小写差异。链接／junction拒绝，避免从登记目录跳转到其它用户数据。异常按文件报告；独立备份目录失败不取消已经接纳的恢复副本。每类一次枚举最多10000文件，单工程沿用256MiB原生读取预算；超限明确报告而非无限占内存。

## 录像及普通旧工程

恢复和备份中合法local帧按旧程序库→旧AppData读取并核对范围／CRC，用原有工程编码器转为便携内嵌帧后才接纳。已经内嵌的帧保留。缺库／坏帧／被解码器丢弃的录像元数据均报告失败、保留原件和重试机会，不把只有画作的部分副本标为完整迁移。

普通路径打开的旧工程也接通同一来源：Editor创建Recording Session时传入已配置／登记的旧程序库。会话和冻结reader持有该路径，预览、视频／序列和captured portable save继续使用既有reader链。优先级为当前原生库→旧程序库→旧AppData；只有文件缺失可向后读取，存在但损坏／不可访问时明确失败。已有内嵌数据优先于全部外库。保存便携副本不改实时工程的local引用，也不改旧工程文件或旧库。

## 验证与边界

本轮仅访问测试自有旧／新目录。整模块用例包括缺失来源、两个旧根、完整和孤儿／坏描述、非法工程、同ID冲突、分组/native-v1/flat备份及Unicode路径、重复启动、删除后不复活、真实源写入/替换共享拒绝和显式重试、目的路径拒绝、大小写别名/禁止自导入、独立栏目失败、来源新修订、录像便携化及普通工程Session→captured save往返。

包含真实独立子进程在发布后ExitProcess，父进程接管弃锁和持久意图后不产生重复副本；与模拟抛错分开。当前库／旧程序库损坏不得被健康后备库掩盖。来源完整目录与录像chunk按字节比较不变。真实满盘和历史child9436根因仍是各自旧缺证问题，本模块不冒称解决。

实施中的失败日志保留：首轮缺少report头导致编译失败；原先64字符展示名导致深层备份temp路径Windows3，已按上述短展示名修正并保留完整SHA；独立子进程夹具先用了窄字符argv处理中文路径，改为UTF16 wmain后通过。普通工程portable-save夹具最初未推进增量DocumentSnapshot，原接口明确拒绝incomplete；夹具按生产capture步骤完成后通过，未放宽快照协议。未通过放宽准入或移动目录规避失败。

最终唯一正式Release和模块测试构建退出0，日志 `build/legacy-data-handoff-final-source-build.log`。完整模块用例通过0.98秒（CTest总计1.03秒），见 `build/legacy-data-handoff-accepted-ctest.log`，包含最终时间戳失败后的显式重试。相邻captured-save和timelapse分别1.81秒、0.59秒通过；它们的结果位于早先 `legacy-data-handoff-complete-ctest.log`（该次模块夹具因未完成snapshot失败，因此不把整份日志宣称3/3通过）。之后只修复相同模块夹具/时间戳分支，没有无意义重复这两项相邻检查。

使用同一正式exe和测试专属APPDATA/LOCALAPPDATA运行无窗口入口三次：首次退出0、重复退出0且恢复只有一份、无效来源退出1；均带启动器theme/cursors附加参数。验证恢复payload实际包含内嵌录像文件、旧输入SHA不变、程序SHA全程一致；结果 `build/legacy-data-handoff-cli-result.json`。仅启动headless分支，没有创建桌面窗口或访问真实用户配置/原件。来源覆盖1238文件/快照和架构730源/305目标通过；完整strict迁移缺口继续保留。
真实首页／回档窗口／选择器未启动，未访问现有用户AppData或迁移用户实际数据。旧版浏览器偏好/最近记录需要schema转换，不能把本模块声称为所有用户设置已导入；其范围仍单独保留。全软件迁移保持INCOMPLETE。

正式exe SHA256：`457e30a99523358e5f4d6077fa5f00634710856f28dcd11d595abe4059d363f9`；十个相关输入与运行结果见 `build/legacy-data-handoff-result.json`。

最终补记：来源侧车即使名称相同也可能属于旧修订，因此名称与保留期限时间统一取锁定payload，新增过时侧车不使新作品过期的断言。对缺少日期字段且含local录像的旧工程，复用现有readManifestWithClock并同时保留丢帧报告，使用冻结来源mtime使便携重编码及发布后中断重试保持稳定；新增整模块检查通过1.07秒（CTest1.11秒），见 `build/legacy-data-handoff-stable-clock-ctest.log`。最终正式构建 `legacy-data-handoff-stable-clock-build.log` 退出0，替代上节旧构建身份；最终正式exe无窗口再次导入退出0且仍只有一个副本，见 `legacy-data-handoff-final-cli-result.json`。未重复已有相邻检查。

当前正式exe SHA256：`1ca068ae55cd9cd41e0a24e1923c80a9df3fc757fec75c96bbe8557b593321b4`。上文457e开头SHA对应时间一致性补充前的历史正式入口检查。

后续：最近记录与首页偏好的浏览器schema读取/转换已独立完成并接入同一正常/显式启动承接器，见[旧浏览器首页承接](browser-home-handoff-20261126.md)。此前“不复制浏览器localStorage”仍适用于原恢复模块；本后续通过只读冻结和内存数据库恢复提取七类已核对记录，不整体复制浏览器配置。通用编辑器/工具/扩展偏好仍开放。
