# Runtime 与附属窗口字符串传输模块（2026-11-25）

旧版来源为 `legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx` 的真实runtimeBootstrap／handleRequest、`core/extension-runtime.ts` 的extensionStorage，以及 `components/extensions/ExtensionWindow.tsx` 的postMessage与2000个UTF16代码单元诊断截断。旧版结构化消息保留JS字符串代码单元；原生协议继续使用已登记的JSON数据子集，不增加DOM或浏览器兼容层。

## 修正

四个传输点把WinRT Stringify结果直接交给winrt::to_string：Runtime同步回执、异步网络回执、附属窗口向Runtime转发的消息，以及窗口诊断事件。这会将JSON字符串值／对象键中的孤立UTF16代理代码单元替换为U+FFFD；诊断截断还可能将合法补充平面字符截成这样的单元。

上述四处统一复用已有javascriptJsonUtf8：孤立代理写为JSON Unicode 转义，合法代理对保留标准UTF8；JS_ParseJSON再还原原值。请求／回执／事件的结构、顺序、权限、缓冲预算、网络取消、存储格式和窗口API均不改变。不是把无效UTF8或WTF8传入引擎，也不新建编码器。已有窗口响应／assets／media／presentation消息路径原本就使用该函数，继续复用。

## 实际旧版对照与原生链路

`make-extension-wire-oracle.cjs` 在开发VM中执行原始runtimeBootstrap、handleRequest和extensionStorage；仅以structuredClone替代postMessage边界、注入剪贴板和localStorage副作用，去掉TS类型。捕获22组成功文本、嵌套数组／对象／动态键和失败信息，实际旧版结果均保留原代码单元。覆盖空串、中文／Emoji、嵌入NUL／CRLF、BOM／方向控制／行分隔、Unicode非字符、孤立高低代理极值、重复／反向／合法代理对、脚本结束分隔文本、__proto__对象键，以及第2000个代码单元切断代理对的诊断。

现有extension-js-tests的wire模式逐组使用真实QuickJS／JsSession／SessionHost／Storage／ResourceCatalog／JsForms，验证剪贴板同步往返、复杂值存储回读、延迟worker错误回执、窗口→Runtime→窗口消息、窗口存储读取和诊断截断。网络仅注入future回执，不请求外部URL；剪贴板注入，不覆盖用户系统数据。每组结束确认窗口关闭。另一个未完成future在会话停止时被取消，之后完成的旧回执不能进入新代际。

复现命令（仓库根目录）：

```powershell
& 'C:/Program Files/nodejs/node.exe' native/scripts/make-extension-wire-oracle.cjs . native/build/Release/extension-wire-oracle.json
& native/build/Release/extension-js-tests.exe --wire-only native/build/Release/extension-wire-oracle.json
```

测试入口改为wmain以保留Unicode路径；wire模式输出固定在测试程序所在的native/build/Release目录下，不再受调用目录影响。首次直接调用产生的三个自有夹具完整移至native/build/extension-wire-initial-root-fixture-54516890，未删除或混入旧用户文件；原CTest各模式的目录规则保持。

## 验证与边界

22组完整原生链路及停止后隔离检查通过，见extension-wire-final-result.log。原完整extension-js CTest12.66秒通过，总12.72秒（extension-wire-regression-ctest.log），保留现有消息额度／超时、文件批量、资源、窗口／存储和生命周期检查。唯一正式Release／公共头和测试目标构建成功（extension-wire-build.log），同一程序hello-runtime-only真实退出0，3.4506331秒（extension-wire-formal-result.json），保留真实旧Hello示例菜单、Unicode设置／重置／持久化、窗口和作品历史隔离。输出目录修正后仅重建并重验wire测试（extension-wire-final-test-build.log／extension-wire-final-result.log），产品源码及正式程序未再变化。

来源1213文件与快照、架构723源文件／302目标及差异检查通过，strict因其它迁移缺口仍为1。不把Node结构化消息替身算作浏览器／OS跨应用剪贴板或人工原生UI验收；完整软件迁移仍INCOMPLETE。无新UI／图标／版本、发布、外部工程、preview或用户数据删除。
