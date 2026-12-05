# 扩展窗口请求路由模块（2026-11-25）

本轮核对windows.open／setVisible／postMessage／close的已登记JSON请求路径。旧版来源为 `legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx` 的外层onMessage handle、低层handleRequest，`extension-overlay-geometry.ts` 的overlayBounds，以及 `legacy/src-tauri/src/platform_extension_windows.rs` 的原生ID／尺寸／创建标志／关闭规则。继续采用既定原生组件路线，不恢复WebView2或通用HTML。

## 修正

旧版允许覆盖层／弹窗使用空字符串ID，但只有typeof windowId==='string'才进行该ID的嵌入窗口查找。原生此前将缺失／null／其它类型都折叠为空字符串，可能把消息投递给空ID窗口，或使没有windowId的“关闭全部”只关闭空ID覆盖层。现保留raw ID的字符串类型标记：嵌入窗口直接匹配只接受字符串，关闭全部仍按原JS truthiness，历史嵌入ID与覆盖层冲突仍按原String(...)转换。真正的空字符串ID、false、缺失、数组等不再混同。

原生窗口坐标还使用floor(n+.5)，会把0.49999999999999994误进为1。现比较floor之后的小数部分，再决定是否加1，保持JS Math.round半值向正方向及有符号i32边界；覆盖层仍保留小数，不改变原生32..2048尺寸、覆盖层1..8192／位置32768／16个上限、资源检查、窗口复用标志或消息体。

## 完整路径证据

`make-extension-window-oracle.cjs`执行真实旧版两个请求分支及overlayBounds；React状态操作映射为同一Map／dialog状态，平台调用仅替换为受控副作用记录。42组顺序场景逐步记录准确成功／错误、覆盖层／弹窗／原生窗口状态和消息接收者／值：空ID与缺失／null／boolean／数字／数组／对象的区别、关闭全部／单个、原生与弹窗同ID、迟到嵌入消息、冲突优先级、资源与可见性错误、16个覆盖层、标题转换、默认参数和坐标相邻半值。

图状态按ID排序比较，不将此视为窗口叠放顺序验收。原生平台替身只使用符合Rust ID／尺寸的输入，坐标等前端归一化直接执行实际旧代码；原生OS／Tauri创建不在该oracle中执行。原有原生测试继续验证非法原生ID／尺寸／资源、已有窗口保留资源及创建标志、失败打开不发布状态、关闭／失效令牌和关闭异常后的全量清理。

初始对照夹具漏注入两个低层函数签名所需但未调用的宿主回调，随后又发现原生平台状态快照被后续visible修改覆盖；现补齐回调并逐步deep-clone快照。原失败日志保留，没有改变产品预期或减弱比较。最终42组与原有窗口请求回归全部通过（extension-window-routing-oracle-final-result.log）。测试入口使用wmain，路径保留Unicode。

旧版实际ExtensionRuntimeHost.test.tsx八项测试通过，4.17秒；命令同时提供的overlay-geometry.test.ts并不存在，未计为运行或通过。overlayBounds仍已通过真实源函数oracle执行。没有额外重跑无变化旧测试。

唯一正式Release／公共头与窗口测试目标构建成功（extension-window-routing-build.log）。同程序 `--script-entry-check --pet-module-only` 真实退出0，2.8507819秒（extension-window-routing-formal-result.json），覆盖实际内置宠物的原生精灵覆盖层、菜单、FormWindow管理弹窗、名称／创建持久化和停用窗口清理，作品流程保持既有检查。

来源1215文件与快照、架构723源文件／302目标和差异检查通过；strict因其它缺口仍为1。生产呈现支持范围仍为dialog form／overlay sprite；旧非form／通用HTML窗口需按实际功能映射原生组件，本模块没有把路由模型测试当成这些呈现已迁移。任意非JSON JS对象／非有限数、OS窗口叠放／物理拖拽和全部硬件环境不在本次通过声明中。无新UI／图标／版本、发布、外部工程、preview或用户数据清理，整体迁移仍INCOMPLETE。
