# 扩展宿主服务请求核对（2026-11-25）

本轮完成以下完整请求边界的实际旧版对照：`resources.read`、`ui.notify`、`notifications.show`、`ui.openSettings`、`clipboard.readText`／`writeText`。来源是 `legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx` 的真实 `handleRequest`、`objectParams`／`stringParam`，以及 `core/extension-runtime.ts` 权限表和检查函数。生产实现已有接入，本轮没有修改产品源码，也没有重复构建正式程序。

## 已验证行为

- 权限先于参数检查与外部读取；扩展身份来自会话，params中的extensionId不能改变资源／设置所有者。
- 资源ID严格字符串、大小写敏感且必须在当前扩展声明中；成功返回原始数值字节数组，读取失败透传。
- 两个通知入口共用消息逻辑，严格字符串、截取前500个UTF16代码单元（包括截断代理对），忽略额外level参数，空消息有效。
- 设置入口先检查hasSettings，再调用当前代际的设置处理器；不根据params选择其它扩展。
- 文本剪贴板请求保留空文本、中文、补充平面字符、嵌入NUL、CRLF及孤立代理代码单元的宿主参数；类型错误不调用服务，回调失败返回错误。这里确认请求层，不声称操作系统CF_UNICODETEXT能保存所有JS字符串。
- 成功无值请求返回null；失败不带result；读取返回值与已触发回调的次数／顺序按旧版。

`make-extension-service-oracle.cjs` 提取并执行真实旧版函数，去除TS类型；仅替代浏览器／平台副作用，不复制请求算法。472组实际结果、错误、回调所有者／值／次序均通过。首次失败是测试通过普通UTF8转换重编码WinRT JSON，孤立U+D800被变成U+FFFD；现用产品既有javascriptJsonUtf8保留该代码单元，未修改或放宽产品断言。

真实QuickJS `JsSession` 检查经现有bootstrap和认证SessionHost完成文本写读、实际ResourceCatalog文件的0／127／128／255字节、两种通知、UTF16截断、当前设置处理器和异步Promise失败（包括服务抛错后文本不变）。剪贴板回调注入，不覆盖用户系统剪贴板。新CTest条目只复用现有extension-js-tests可执行文件，不新建测试目标。

## 验证与未关闭问题

最终472组对照及原请求回归通过，见 `native/build/extension-service-oracle-result.log`。两项CTest `extension-request-host`／`extension-service-transport` 通过，分别0.04／0.08秒，总0.17秒，见 `extension-service-final-ctest.log`。测试目标最终构建成功（`extension-service-corrected-build.log`），来源1210文件和快照、架构723源文件／302目标、差异检查通过。

较广的原 `extension-js` 检查在服务块之后的生产观察器测试失败：`Cannot replace extension storage (Windows 1175)`，stage=extension-storage，target=`native/build/extension-js-test-owned/observer-52408593/storage.json`，临时名=`storage.json.29160.52408609.7.tmp`。现场目录和最终文件保留，最终文件仍含完整事件／语言／pointer／keyboard／clock记录；这不足以证明错误无害。原生产代码已采用一次flush后ReplaceFileW、不重试，读取句柄允许delete sharing；本轮未确定1175根因，未改写原测试、未盲目重跑或声称全套通过。后续需定位文件替换失败的触发条件与错误语义，不能用独立服务检查掩盖此问题。

本轮收口已列宿主服务请求边界，整体扩展替换验收及全软件迁移仍INCOMPLETE。操作系统跨应用剪贴板／物理设置入口、通用HTML兼容不在本轮通过声明中；后者继续遵循用户原生API技术路线。不新增UI、图标、版本、发布、外部工程或删除缓存／用户数据。

后续更新：本轮记录的1175已由[快照发布模块](extension-snapshot-publication-migration-20261125.md)复现并更换现有目标的提交API；最终完整extension-js及正式operation-events入口通过。上面的失败现场仍保留，不改写原失败记录；外部过滤器／内核原因仍未确定。
