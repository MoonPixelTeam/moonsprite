# 恢复保留期限清理迁移

## 旧版行为

依据 `legacy/src-tauri/src/platform_recovery.rs` 的 `list_recoveries`、`purge_expired_recoveries`、`recovery_timestamp_millis` 及相邻测试。列举前清理普通JSON记录对应的工程：天数夹到1–365，严格age>days才删除，未来时间保留；正整数时间支持秒/毫秒/微秒/纳秒，使用u128解析，非法时间或损坏描述回退到描述文件mtime。没有JSON的工程不由这条期限规则删除。与界面 `Number/Date.parse` 显示解析不同，不能共用显示用解析器。

## 原生实现与必要适配

新增 `recovery_retention.h` 声明，在现有 `recovery_store.cpp` 实现并使用已有目录身份mutex；扫描、清理与最后列表保持同一锁。Windows mutex允许同线程递归，因此复用 `removeOwnedRecovery` 和 `listRecoveryRecords` 的既有锁/预检实现，不新建第二条无锁删除通道。编辑器后台列表捕获当前配置days，调用完整保留期限列表入口，失败继续走原有readError/Failed/显式刷新重试。

时间解析按旧版十进制u128语法、Unicode White_Space及阈值，以十进制字符串处理溢出；超uint64毫秒的有效时间饱和为未来值，对uint64时钟的过期判断等价。未知/类型错误/过大元数据仍沿用原生现有严格UTF8/安全ID/字段及1MiB预算，失败时按mtime处理。重解析点JSON不参与期限删除，避免通过链接读取归属外元数据。

GAP-015原生中断提交协议是必要额外边界：CRC/长度匹配的pending描述优先于旧公共JSON，时间无效则用匹配payload（可能为完整临时文件）的mtime。无JSON孤儿及不匹配临时文件保留；过期待提交项通过原有owned删除入口清理匹配临时文件/工程/描述。删除先统一取得访问句柄，锁拒绝或只读失败保留恢复内容并报告，没有盲重试。

## 实际后台验证

- 提取并编译执行未经改写的旧版Rust `recovery_timestamp_millis`，四单位、正号/前导零/空白、阈值、零、u128上限与非法溢出/日期/小数等断言通过。文件在 `native/build/recovery-retention-oracle.rs`，不是另建工程或改旧版逻辑。
- `editor-recovery-tests <自有目录> --retention-only`通过：8天过期/6天保留、恰好7天保留/超1ms删除、未来时间、四单位、损坏JSON mtime回退、天数上下界，近期/过期待提交临时文件、非法pending时间按匹配payload mtime、无JSON孤儿和不匹配临时文件保护；真实Windows占用和只读JSON拒绝后payload保留，解除后显式重试成功。
- 当前完整 `editor-recovery` 与 `saved-recovery-cleanup` 2/2通过，5.05秒（4.83/0.16秒），包括既有跨进程/崩溃/提交拒绝和最近派发修正。日志 `native/build/recovery-retention-module-tests.log`。
- 来源覆盖1230文件及来源快照通过；架构边界728源码通过。测试构建既有storeChild的wchar_t→char警告保留。

唯一正式Release构建退出0，产物SHA-256：`f421c88c4a58e8b5ed03e608650979040f339e8d3e9c805916f3bff3fbb18352`，日志 `native/build/recovery-retention-build.log`。没有启动桌面、调用用户恢复目录或清理用户记录；仅测试自有目录发生删除。实际首页/菜单期限清理触发、错误提示与当前界面交互仍待桌面验收。未知历史child9436、真实隔离满盘及长期设备验收不由此关闭；整体迁移仍INCOMPLETE。


## 首选项保留天数接线（2026-11-27）

实际旧PreferencesDialog.tsx提供1–365天NumberInput，父级按Math.round取整；file-preferences.ts的空/非有限值默认7只属于存储读取规则。原生目录已有files.recoveryRetentionDays.Number，但runtimeSetting未包含它、binding为-1，因而不可编辑且未同步恢复草稿。本轮启用该现有行，在syncPreferenceCatalog从preferenceDraft_.recovery初始化，Apply提交共享数字控件表达式、取整夹到1–365；非法/空草稿恢复当前已接受值，继续通过既有recovery-preferences.txt原子写入与recoveryPreferences_发布。Cancel不提交；没有新增布局、文件或清理触发时点。

现有smokePreferences新增启用/初值、Cancel、42/9.5/0/999/空/nan、算术表达式、除零、不完整表达式与指数的Apply及重开检查，作品像素/历史检查继续保留。窗口诊断仅编译，按用户要求未启动桌面程序；不能声明控件实机、IME或跨进程设置验收已通过。复用PixelEntry的延迟提交、表达式过滤和步进器，保持NumberInput的无效草稿回退语义。

唯一正式Release构建退出0，build/recovery-retention-control-build.log；来源1277、构建编辑器边界及定向diff通过。正式exe SHA256：8BA7877D286515C7910D138223CE7691F828E3AA63853B55D3B1558BF58EE4D2。后台期限删除逻辑未改，本轮不重复已通过的核心测试。整体迁移未完成。

本轮输入语义修正：正式Release构建退出0，日志 build/recovery-retention-expression-build.log；来源覆盖1277、编辑器边界756及定向diff检查通过。正式exe SHA256：FCC32227F3E4E52508499465FB095BBC8C532A9AACA8F8BC0ED556DF2F203455。窗口诊断仅编译，未运行桌面验收。
