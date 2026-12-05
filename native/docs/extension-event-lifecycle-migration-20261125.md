# 扩展事件权限／预加载／停用模块（2026-11-25）

## 范围与旧版依据

本轮收口 ExtensionRuntimeHost.tsx 的 send、sendAuthorized、onLoad 与卸载中的事件清理；订阅差量依据 workspace-extension-events.ts 的 editorEventSnapshot／changedEditorEvents。沿用既有 EventLifecycle、SessionHost、EditorEventSubscription 与 RuntimeRegistry，不增加另一套事件总线、定时重试或队列。

加载前仅缓存 command 与 settings-changed，设置按整个事件类型合并，跨 key 也只保留最新一条；合并发生在256条上限检查之前。其它已授权事件不缓存，队列满检查仍在可缓存类型判断之前。加载先发 locale、activate、可读 project，再依序冲刷缓存；权限按旧版各事件族过滤。失败清空缓存，停用解除注册／订阅并发送一次 deactivate，旧 token 不可重新投递。

## 实际修正

EventLifecycle 原已有 queue-full 回调，但 SessionHost 未接线，导致丢弃事件时漏掉旧版 console.error。现通过已有 setDiagnosticServices 同时绑定会话诊断，回调使用既有 console 通道，错误级别及 `[Extension ID] runtime event queue is full` 文案与旧版一致。没有新增权限要求、弹窗、重试或更改队列上限。其它数据对照未发现需要改写的差异。

## 对照与边界

make-extension-event-oracle.cjs 执行真实旧 send／sendAuthorized／onLoad／卸载语句，捕获12条事件序列：无权限、七个单独权限族、全部权限、加载失败、纯命令满队列、含待合并设置的满队列。原生实际 SessionHost／RuntimeRegistry 对照逐阶段事件的完整结构、精确错误级别／所有者／文案及次数，并验证关闭后投递失效。另执行真实旧快照及差量函数捕获20组：独立字段、组合变化、创建／打开／关闭／切换、顺序、相同选区对象／替换／清空。经过真实订阅输出结构化JSON比较，时间固定，非生产时钟替换。合计888阶段通过（extension-events-final-oracle-result.log），保留原会话文件、网络失败、重入和代际回归。

旧 workspace-extension-events.test.ts 四项真实测试通过，6.93秒（extension-events-legacy-result.log）。既有原生会话检查继续覆盖500ms指针边界、加载前节流基线、键盘无节流、时钟回拨、独立代际及停止后的计时回调。

这里的20组证明标量差量算法与会话订阅，不证明所有原生 UI 状态投影都已等价。后续[快捷栏模块核对](quick-command-state-migration-20261125.md)纠正了本轮对快捷栏的推断：旧 ViewState 同名字段只有初始化，实际 QuickCommandBar 的位置／展开保存在全局偏好，操作不触发 view.changed；原生不应增加该事件。不能据本轮对照宣称整个编辑器事件源已完成。未新增图像／物理输入／硬件或连续使用验收，整体仍INCOMPLETE。

最终唯一正式Release／公共头构建成功（extension-events-final-build.log）；事件生命周期与完整extension-js两项CTest全部通过，17.12秒（extension-events-final-ctest.log）。正式同一程序 --script-entry-check --operation-events-only 5.031秒exit0，验证实际操作／保存事件路径（extension-events-final-native-result.json）。来源1217文件及证据快照、架构723源文件／302目标与差异检查通过；strict因其它已知迁移缺口仍为1。未发布、改版本或新增外部工程／preview，保留用户数据和失败证据。
