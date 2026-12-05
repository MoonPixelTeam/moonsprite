# 使用统计跨版本承接（2026-11-26）

依据旧platform_usage_statistics.rs的AppData/usage-statistics.json和browser-api.ts的moonsprite.usage-statistics，两来源已接现有原生usage-statistics.json。桌面文件先于浏览器后备处理，冻结原文件并复用现有归档/发布账本，原字节和未知字段保留；原生数据优先，不合并累计计数，已导入后的编辑/删除不覆盖或复活。旧文件不修改。

自有目录验证中断发布后续接、原字节、原生编辑/删除保护和原库不变；真实压缩LevelDB验证浏览器接线。首次完整检查发现新增扫描对大小写自导入重复报错，已修正为由既有主导入路径报告一次，未放宽自导入保护。legacy-browser-storage20.76秒、usage-statistics0.29秒及修正后完整legacy-data-handoff22.80秒通过。正式Release最终构建退出0，日志native/build/usage-handoff-final-build.log；exe SHA256：3564C404CDD05E3713BF4F46E969BCB34CFEABE33A6C510716A74C027007FCFF。

本轮是数据承接，未修正既有统计解析器全部边界：旧版任意有限计数与原生安全整数上限等差异仍需单独核对。未运行真实统计窗口或长期计时验收，桌面仍停止，整体迁移未完成。

解析后续：修正exportFormats数组按旧Object.entries读取索引键，以及updatedAt空字符串被错误替换为当前时间。类型/取整/数组日期过滤和保存重开定向检查通过，usage-statistics CTest0.14秒；正式Release构建退出0（usage-parser-build.log）。u64计数上限与旧任意有限Number差异仍开放，未声称统计模块完全等价。

2026-11-26 使用统计计数范围修正：计数、按日/小时/格式累计和汇总改为binary64，取消安全整数截断，保留旧Number精度；显示同步适配。2^53、1e100、半整数及保存重开定向CTest0.15秒，来源/编辑器/架构检查与正式Release通过（usage-number-build.log，SHA25687D4F22C9A7FBB547036DFBDFF212F42335D7D21A9129CF44893A8E3EE829B54）。JSON十进制溢出、累计溢出后的序列化及极值显示尚未完整对照；桌面/长期验收仍开放，整体迁移未完成。

2026-11-26 统计累计溢出保存修正：按旧JSON.stringify将标量/格式/小时中的非有限值写null，快照复用旧encode/parse规范化顺序。定向CTest0.19秒、来源/架构及正式Release通过（usage-overflow-build.log，SHA2569A0BC2192556C2E301D1CFA6F0314BCDFFAB9BC5F7DD496EF46E7440E0151B91）。原始JSON十进制溢出输入及极端显示仍未完整对照；桌面保持停止，整体迁移未完成。

2026-11-26 统计十进制溢出解析修正：从既有偏好转换器提取共享数字适配，保留JSON字符串和非法数字拒绝；溢出字段按旧有限计数规则归零，下溢归零，其它字段保留。统计及压缩旧库两项CTest24.04秒、正式Release通过（usage-decimal-build.log，SHA256BDED2C40F141C0730837736C78F481864444FD05A9045448AD2E5F507374E688）。极端显示和桌面/长期验收仍开放，整体迁移未完成。

2026-11-26 统计时长显示修正：按实际旧UsageStatisticsDialog.formatDuration补回不足一分钟的秒数显示，分钟/小时分支保留。正式Release构建退出0（usage-duration-build.log，SHA256D0D7978D3A6A9B8FB162CA564A5DBAED925E2A1C7F8806E66E50AA9BC53A32AE）。本轮为源码对照与编译验证，未运行桌面；九语言统计界面、极端显示及长期验收仍开放，整体迁移未完成。

2026-11-26 统计界面九语言接线：标题、12项指标、时长/天数单位、趋势、隐私、重置确认及按钮复用旧字典，构造控件前继承编辑器语言，按钮与最小宽度按译文测量。部署资源25键×9语言非空核对及正式Release通过（usage-language-build.log，SHA2567D57162546F012E9AB1C1A5A4B9C542BAB4A9BAB9E1ED31AFF464CAFEF9CEEA2）。未运行桌面布局验收；诊断错误文案、趋势刻度/区间细节和交互仍需对照，整体未完成。

2026-11-26 统计趋势图源码承接：补齐小时纵轴三档刻度、周起止区间、按旧节奏的月/日标签、鼠标/焦点离开恢复最新项，绘制与鼠标列计算共用绘图区起点。柱高先求比例避免乘法溢出。正式Release退出0（usage-trend-build.log，SHA256444A33DC04E67239CFE91BBE228AFC320E73ED2370BC7965846AD77D5D6460A6）。仅源码对照和编译；逐柱焦点/键盘、极值刻度宽度及真实布局未验收，不能宣称趋势模块全部完成。桌面仍停止，整体迁移未完成。

2026-11-26 统计趋势逐柱焦点源码接线：30日/12周各柱接原生焦点停靠，聚焦/指针进入显示该区间，离开恢复最新项；移除同时修改两图的父级方向键。重置确认时隐藏图柱焦点，取消/重置后恢复。正式Release退出0（usage-trend-focus-build.log，SHA25649493E7200330EADB652849FA57EC473617396E1D437B5EEFC3594EE6F525196）。本轮仅源码/编译；真实Tab焦点与桌面绘制尚未验收，整体迁移未完成。

2026-11-26 统计趋势刻度布局/焦点顺序修正：按两图实际译文刻度测量共用左侧宽度，实时统计跨刻度变化同步重排焦点列；图柱焦点位于导出/重置/关闭之前，承接旧内容顺序。正式Release退出0（usage-trend-layout-build.log，SHA2567DCCF292B69284A3791902A13C03A409F84281DA78AFC170FD5226FAA8C3CB95）。仅源码和编译证据，真实Tab顺序/极值窗口布局未验收；桌面仍停止，整体迁移未完成。

2026-11-26 统计导出与确认操作接线：按旧版使用UTC日期文件名，原子写成功后才播放现有受偏好控制的音效并显示已导出译文；取消/失败不触发成功。重置确认采用取消/重置文案并禁用导出。正式Release退出0（usage-actions-build.log，SHA256620869106250D0612CE05C7ED9CEE9FE2E04A9125D21183F92BE98A29CF96003）。仅源码与编译证据，系统选择器/音效/重置失败桌面验收仍开放，整体未完成。

2026-11-26 统计取整边界修正：按旧Math.round比较小数部分，避免紧邻半整数下方的值因先加0.5错误进位；标量/映射/小时与平均会话定向CTest0.27秒及正式Release通过（usage-rounding-build.log，SHA256732F170B772D2301FB7DE8BD8C5AC923828343D8CAFA21B5886A19BA67133F93）。桌面验收仍停止，整体迁移未完成。

2026-11-26 首次使用时间空值语义修正：按旧 core/platform usage-statistics 的 string|null 与 ??=，原生改为 optional string，空字符串保持原值，仅缺失/null/非字符串在初始化或重新启用时填当前时间；启用/禁用重置保持旧语义。usage-statistics 定向CTest0.26秒、来源1267文件、编辑器边界750源码与架构750源码/309目标通过。暂停前 usage-first-time-build.log 未完成，2026-11-27确认原进程已退出且正式exe仍为上一版；已从现有缓存增量续编 usage-first-time-resumed-build.log，尚未记为交付通过。桌面仍停止，整体迁移未完成。

2026-11-27 使用统计保存失败恢复：对照旧 platform/usage-statistics.ts 的 queuePersist catch，移除异步回执和同步派发失败后永久设置 ephemeral 的行为，后续事件/周期/重置/启停继续使用现有队列；读取失败保护及测试隔离不变。usage-statistics 与共享 LatestTaskQueue 的 local-history-persistence 两项CTest通过（1.52秒，包含异步/同步失败后重试），来源1267通过。编辑器接线为源码/编译验证，未运行桌面；正式续编状态待补记，整体未完成。

2026-11-27 首次使用时间修正正式构建补记：usage-first-time-resumed-build.log 已退出0，正式exe SHA2568505224323B01170BD2F42DCCF565B0DC54B163ECC173EA45AD4175EABDA633E。此前“续编待完成”由本结果取代；随后使用统计写入失败恢复修改另行增量构建 usage-write-recovery-build.log，不把前一产物当作该后续修改已验证。桌面保持停止。


2026-11-27 使用统计保存失败恢复交付补记：usage-write-recovery-build.log 正式增量构建退出0，唯一正式exe SHA256AE8A0D39B38F23D081A153B94290195E6981D83187DFEAFA4F2B4C5321873AE4。同步失败后消费本次已调度快照，避免每界面tick盲重试；下一事件/周期继续保存。现有隔离诊断已补编辑器失败后重试与无即时重试断言，但因桌面保持停止仅编译未运行。两项后台测试/来源检查结果见本页前记，整体迁移仍未完成。



## 数字显示精度修正（2026-11-27）

使用统计原先用setprecision(15)输出数值，会丢失9007199254740992等计数的末位，且科学计数法阈值与旧JavaScript字符串插值不同。现复用仓库isometric.h已有的ECMAScript最短数字拼写适配，提供usage::displayNumber并接入指标、时长参数和趋势刻度。沿用binary64值，不改变统计数据或持久化格式。

完整usage-statistics后台测试通过0.14秒（CTest总0.20秒），测试目标构建日志build/usage-display-number-tests-build.log。9项Node String(number)输出与新增断言一致，包括2^53、大整数、1e20/1e21、1e100、1e-6/1e-7、负零和Infinity。正式Release构建退出0（build/usage-display-number-release-build.log），正式exe SHA256：FAD207A09D34CA334ABD6C3599ED5AE00BED17544DC32F2B1AAEE32C81243CF7。来源1277及快照、编辑器边界756和定向diff通过。

未运行桌面或窗口诊断；极端数值的实际窗口宽度、趋势刻度布局和长期统计验收仍开放。上述有限数值检查不证明所有binary64边界或整个模块已完成。


## 趋势选择保留日期身份（2026-11-27）

按实际UsageStatisticsDialog.tsx::TrendBars的selected key/items.find语义，原生每日/每周趋势由固定列索引改为可选日期键。滚动统计刷新后继续显示同一日期；日期离开范围时回退最新项，鼠标/焦点离开清空选择。此前固定序号会在跨天/跨周后指向不同日期。

正式Release构建退出0（build/usage-trend-key-selection-build.log），正式exe SHA256：F9DEBF93B62C60FCD84A937C605E2961E0FA3C216F0151FF0789DBCF0FD862A6。源码与编译证据，不重复运行不覆盖UI选择状态的统计模型测试；未启动桌面。跨天/跨周实际焦点、悬停及更新交互仍待验收，整体迁移未完成。


## 滚动更新时焦点跟随日期（2026-11-27）

按旧TrendBars使用日期key保留按钮身份的行为，更新统计前记录聚焦日期，更新后将焦点移至对应日期的新列；日期离开范围时释放焦点。保留独立的选择日期状态，不让同步焦点回调覆盖它。此前仅显示选择改为日期键，键盘焦点仍保留原列，跨天后可能与显示日期不同。

正式Release构建退出0（build/usage-trend-focus-date-build.log），正式exe SHA256：67CDF6913377D0500B4A53B2BA91E71DC796E2E5C673B22BDA2693259F73D55E。编辑器边界756、定向diff通过；来源检查见build/usage-trend-focus-date-provenance.log。未运行桌面；真实键盘、排队焦点消息顺序和跨日期更新交互尚未验收，不能据编译声明运行通过。整体迁移未完成。


## 日期焦点迁移的排队通知（2026-11-27）

实际Manager::setFocus先更新焦点标志，再排队FocusLeave/FocusEnter。上一项立即恢复selected仍会被这些迟到通知覆盖。现为日期保持迁移登记对应离开/进入通知计数，派发时消费而不改变selected；普通用户焦点与鼠标行为保留。未强行派发消息或修改依赖源码。

正式Release构建退出0（build/usage-trend-queued-focus-build.log），正式exe SHA256：EAAA3A828727BD30ED1CFD8F526484B0C682A87E9C2A19BB20DCCFBFEF8F1CDF。编辑器边界756、定向diff通过；来源检查见build/usage-trend-queued-focus-provenance.log。未执行原生消息运行诊断或桌面验收，不能据编译认定所有焦点顺序已通过。整体迁移未完成。


## 趋势焦点控件无窗口源码检查（2026-11-27）

从当前editor_usage.cpp直接提取完整UsageTrendFocus类，在build/usage-trend-focus-source-check.cpp以最小Widget/Message替身编译并执行；没有手抄待测onProcessMessage逻辑，也没有创建窗口。MSVC编译及执行退出0：登记的迁移进入/离开通知不改变选择，后续普通进入/离开与鼠标进入/离开各触发预期回调，多次排队迁移通知消耗后普通焦点仍有效。

该检查只验证实际控件源码中的计数/消息分支；替身requestFocus不模拟真实Manager队列、窗口生命周期或键盘路由，因此不能作为真实焦点迁移运行验收。未修改生产源码、未重建正式程序。真实Manager消息交错、跨日更新、鼠标/键盘及桌面验收仍开放。


## 焦点通知按迁移身份匹配（2026-11-27）

无窗口提取类检查复现计数保护会误吞更早排队的用户进入通知（build/usage-trend-focus-interleave-check.cpp，执行退出1）。现改为匹配消息类型、oldFocus/newFocus及Other来源；普通键盘/鼠标来源和其它迁移不消耗登记。使用当前完整UsageTrendFocus类的替身消息检查通过：更早键盘、无关迁移、准确迁移、随后用户通知与离开匹配（build/usage-trend-focus-interleave-fixed.cpp，编译/运行退出0）。该检查仍不执行真实Manager或窗口。

正式Release构建退出0（build/usage-focus-transition-build.log），正式exe SHA256：6B51742A015FB204C073EE9B87ECD1AE0B7251D90578915D167CFBF43C902EA2。编辑器边界756与定向diff通过；来源检查见build/usage-focus-transition-provenance.log。桌面保持停止，真实队列/跨日期交互仍未验收，整体迁移未完成。
