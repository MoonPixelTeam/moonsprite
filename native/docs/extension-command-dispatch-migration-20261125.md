# 扩展命令请求派发迁移（2026-11-25）

本模块覆盖 `commands.execute` 从参数／权限检查到 Lua、Runtime、设置回调的完整派发边界。来源是 `legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx` 的 `handleRequest`、`objectParams`／`stringParam`，以及 `legacy/src/renderer/src/core/extension-runtime.ts` 的权限表、`extensionRuntimeAllows` 和 `executeExtensionCommand`。不扩展为全部扩展 API 兼容完成声明。

原生此前把缺失／非字符串 commandId 折叠为空字符串，再查找命令。这既改变可观察错误，也可能在存在空 ID 命令声明时误执行该命令。现按旧版先严格验证字符串类型，再按大小写敏感 ID 查找，保留空字符串本身的旧版语义。复用现有 RequestHost、RuntimeRegistry 和 CommandHandlers，不改变派发架构。

完整优先级保持：Lua 优先，其次非空 Runtime event，其次已声明且扩展确有设置页的设置操作。Runtime 未注册时返回 false，不转而打开设置；回调失败返回错误，已发生的外部回调按旧版保留。权限检查先于参数／查找。无操作成功返回 boolean false，失败响应不包含 result。

`make-extension-command-oracle.cjs` 提取并执行上述真实旧版函数，Node 仅去除 TypeScript 类型，不复制参数／派发算法；工作区查询和宿主回调用隔离记录器替代。2400组覆盖五种命令定义、设置存在与否、Runtime注册与否、权限、四种回调失败条件、15种参数。包含声明空ID后传入错误类型的回归，按准确错误、boolean结果、回调顺序／次数逐项对比。该测试不验证 React 生命周期或操作系统物理菜单点击。

复现：

```powershell
& 'C:/Program Files/nodejs/node.exe' native/scripts/make-extension-command-oracle.cjs . native/build/Release/extension-command-oracle.json
& native/build/Release/extension-request-host-tests.exe native/build/extension-storage-test-owned native/build/Release/extension-command-oracle.json
```

原请求测试保留，增加可选第三参数读取 oracle；测试入口使用 wmain／filesystem::path 保留当前中文工作区路径。输出限于 native/build，产品不增加 Node／浏览器依赖。既有禁用扩展／失效会话、Runtime注销、作用域回调撤销等检查继续保留。

## 验证结果

2400组实际旧版请求全部逐项通过，原请求宿主测试同时通过。独立 CTest `extension-request-host` 通过（0.04秒，总0.09秒）。唯一正式 Release 及公共头编译成功，见 `native/build/extension-command-build.log`；同一正式程序 `--extension-workspace-check` 真实退出0，2.7666586秒，见 `extension-command-workspace-result.json`。来源1209文件及快照检查、架构723源文件／302目标检查、修改范围diff检查通过；strict按整体未完成返回1。

本模块收口命令请求派发边界；全部扩展替换验收与整体迁移仍 INCOMPLETE。没有新UI、图标、版本、发布、外部工程或用户数据清理。
