# 扩展工作区／文档 API 与工程事件模块（2026-11-25）

本模块覆盖workspace.listProjects／getActiveProject／activateProject、document.getSummary／getLayers／getFrames／undo／redo，以及project／document-saved事件。来源是实际 `legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx` 的projectSnapshot、handleRequest、send／sendAuthorized、project effect和onLoad；会话事务来自workspace-commands-session／history，主页入口来自App及useAppDocumentPanes。

## 原生修正

协调器此前在loaded时发送初始project，第一次pump又因ProjectEventSubscription未初始化再次发送相同project。现沿用已有projectChanged，在loaded之前建立基线；原EventLifecycle按旧版规则丢弃加载前的project，loaded只发布一次可见快照。没有增加定时器、轮询或新订阅框架。初始摘要JSON同时复用已有无损编码，九个字段的输出顺序按原projectSnapshot字面量对齐。

旧版标签激活回调显式setHomeOpen(false)，Runtime则直接调用workspace.setActive：同ID立即返回，不确认浮动，也不关闭主页。原生此前复用标签点击入口，会关闭主页。现给现有activateProject／restoreProject流程增加默认reveal=true参数，Runtime传false：保持主页和同ID无操作；原鼠标／快捷键入口保持默认显示工程。仍复用原来的事务收尾、会话存取和布局协调，不复制另一套切换流程，也不先显示工程再隐藏造成中间事件。

不同工程激活继续确认原工程浮动并收尾事务，查询只返回标量摘要及明确层／帧字段。权限先于参数／当前工程检查，空工作区摘要为null，图层／帧／历史操作按旧版返回“当前没有打开的工程。”。撤销重做继续走既有延迟手势／工程身份／扩展代际检查，不绕过统一历史命令。

## 对照输入与已有结果

`make-extension-workspace-oracle.cjs`执行真实旧查询／动作处理器和投影：75组涵盖活动／空／活动ID失效的工作区、八个方法、各自权限、字符串ID／不存在目标、回调失败、九字段与层／帧顺序、私有字段不泄漏。原生准确回执／错误／副作用／活动ID及原请求回归通过（extension-workspace-oracle-result.log）。

同脚本执行实际旧send／project effect／onLoad，以React依赖比较的受控替身捕获两条状态序列：初始活动／初始为空、重复状态、无revision尺寸变化、revision、dirty变干净、主页、改名、跨工程和关闭。保留旧版跨ID dirty→clean也发送document-saved的实际行为，不改成自行设计的“只认同工程保存”。这些是数据／事件调用对照，不冒充浏览器画布渲染。

旧useAppDocumentPanes.test.tsx六项实际测试通过，11.88秒，覆盖程序化切换及已有分屏保持。第一次oracle边界断言遇CRLF，提取时规范换行后捕获成功；首个原生事件测试包漏runtime必需权限，按真实包契约补齐，原失败日志保留。不修改产品权限或放宽事件断言。

最终真实QuickJS／协调器两条旧工程事件序列全部通过（extension-workspace-events-final-result.log）。唯一正式Release构建成功；同一程序extension-workspace-check 3.053秒、multi-document-check 2.936秒均exit0，覆盖上述主页／浮动／撤销及普通UI默认显示工程回归（extension-workspace-final-native-result.json）。来源1216文件及快照通过，strict因其它迁移缺口仍为1；架构723源文件／302目标通过。整体迁移仍INCOMPLETE，不把本模块验收扩大为全部扩展或软件替换完成。
