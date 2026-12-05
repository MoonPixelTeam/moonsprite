# EX-004 Runtime 验收台账（2026-11-25）

结论：已登记宿主 API 的实现、旧版行为对照及下表组合场景已有证据；系统交互与整体替换验收仍未完成。这里整理已有事实，不新增一轮重复测试，不把源码／自动诊断算成人工或硬件验收。

## 需求到证据

| EX-004 范围 | 已有权威证据与适用边界 | 状态 |
| --- | --- | --- |
| 权限与真实能力 | `extension_capabilities_test.cpp` 从实际旧 extension-runtime.ts 提取34方法／23事件；RequestHost 先验证认证会话和权限，再解析参数／调用服务；EventLifecycle 按事件族过滤。窗口 presentation 来自已连接呈现器，非硬编码声称有独立窗口 | 源码及已有对照；不由此证明OS调用成功 |
| 工程、帧层、工具和颜色 | [工作区](extension-workspace-migration-20261125.md)、[控制](extension-controls-migration-20261125.md)：旧请求／工作区对照及正式 extension-workspace-check；活动／非活动会话、浮动确认、共享颜色及历史 | 已有定向运行证据 |
| 撤销／重做及事件 | [事件生命周期](extension-event-lifecycle-migration-20261125.md)、[JS与编辑器往返](extension-editor-history-roundtrip-20261125.md)：权限、加载顺序、差量，以及实际JS请求到像素／历史／事件回执，空动作不误发完成 | 已有定向运行证据 |
| 动态菜单及命令 | [动态菜单](extension-dynamic-menu-migration-20261125.md)、[命令派发](extension-command-dispatch-migration-20261125.md)：实际旧请求对照，真实原生菜单状态／派发、失效代际与清理 | 已有定向运行证据 |
| 资源、设置、通知和文本剪贴板请求 | [服务请求](extension-service-dispatch-audit-20261125.md)：472组旧处理器结果及实际VM传输；资源所有者、精确参数、失败无伪成功 | 请求／VM已验收；跨应用系统剪贴板待验收 |
| 网络 | [网络入口](extension-network-input-migration-20261125.md)：23份实际线上字节对照及完整本地HTTP检查，响应／预算／超时／停用取消和隔离 | 已登记HTTP(S)子集有证据；不声称完整浏览器URL/CORS兼容 |
| 窗口及消息 | [窗口路由](extension-window-routing-migration-20261125.md)、[字符串往返](extension-wire-migration-20261125.md)：旧状态／请求对照、实际VM／原生宿主表单、代际与关闭；22组UTF16数据保持 | 已登记原生组件API有证据；物理输入／DPI另验收 |
| 隔离、禁用和资源清理 | [运行时生命周期](extension-runtime-lifecycle-migration-20261125.md)、[双扩展组合](extension-combination-lifecycle-acceptance-20261125.md)：同名存储键／窗口ID、停止／重启、失败不影响另一扩展、拒绝旧令牌、事件停止、存储保留 | 已有实际双VM组合证据；呈现器替身不证明窗口像素布局 |
| 旧随附包的功能映射 | [Hello Runtime](hello-runtime-native-migration-20261122.md)、[宠物](pet-companion-native-migration-20261120.md)、[条件与提醒](pet-trigger-reminder-acceptance-20261125.md) | 按各记录的实际功能／容量／原生窗口范围验收；不再登记为尚未迁移 |

## 本轮读取的实际结果

已打开并核对下列文件，而非仅引用文档中的成功描述：

- `build/extension-controls-formal-result.json`：extension-workspace-check exit0，2.79056秒。
- `build/extension-runtime-lifecycle-formal-result.json`：hello-runtime-only exit0，3.4993302秒。
- `build/extension-dynamic-menu-formal-result.json`：extension-menus-check exit0，7.0213856秒。
- `build/extension-network-input-native-result.json`、`extension-wire-formal-result.json`：hello-runtime-only exit0，分别3.6158259／3.4506331秒。
- `build/extension-events-final-native-result.json`：operation-events-only exit0，5.0311025秒。
- `build/extension-service-final-ctest.log`：请求及服务传输2/2；`extension-events-final-ctest.log`：事件及完整JS2/2；`extension-network-input-final-ctest.log`：网络1/1；`extension-combination-ctest.log`：双扩展生命周期1/1，均通过。
- 最近正式编辑器往返结果和确切程序SHA见 `build/extension-editor-history-test-owned-20261125/result.json`；其它结果属于各自专项记录的程序版本，不冒充当前版本全部重跑。

没有因本轮整理而重跑这些场景。此前1175存储失败的行为修正及尚不能确定的外部根因，继续按[快照发布记录](extension-snapshot-publication-migration-20261125.md)保留，不能用这些绿色记录抹去原失败。

## 仍需完成的验收

1. 系统文本剪贴板与其它应用的真实交互；现有Unicode／嵌入NUL／孤立代理用例只证明JS请求传输，不能据此宣称CF_UNICODETEXT保存全部JS字符串。

   后续[系统适配检查](extension-system-clipboard-migration-20261125.md)已修正空文本写入与无文本读取。真实隔离剪贴板／独立进程测试被Windows错误5阻止，明确Skipped；适配检查和正式工作区诊断通过，仍不关闭本项。
2. 原生扩展输入控件的真实中文IME、显示器DPI变化和物理输入。与 S-12 共用整体验收，不能以type_text的Unicode注入代替IME组合输入。
3. 按 S-13 固定场景的2小时阶段／8小时替换验收及资源释放趋势；有限的重复开关、计时和预算用例不代替该时长。
4. 按实际使用中发现的具体组合补缺口；不因尚未穷尽任意第三方脚本而重复改造已验收API，也不把未测场景标成通过。

Lua app/Dialog 占位及上游对标版本属于 EX-005，仍按公开兼容台账等待明确策略；不能用 Runtime document.undo 的真实实现替代 Lua app.command.Undo。九语言缺字方案也继续独立开放。

本台账没有关闭 EX-004 或全软件目标；它将“继续核对公开API组合”的泛称落实为以上具体剩余验收。
