# Runtime 启动、重载与停用模块（2026-11-25）

本轮承接实际 `legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx` 的加载／销毁effect及相关现有测试。该effect依赖整个extension对象；现有测试明确要求替换包即使ID与版本不变也重新读取入口，并等旧窗口关闭后再启动替换运行时。语言变化则不重新读取入口。

## 实现与兼容行为

原生JsRuntimeHost此前只用清单字符串和入口mtime判重，会忽略保留mtime的同版本替换；读取／启动失败后，内容和mtime不变的重新发现也无法恢复。现把现有ScriptClient.listingRevision传入reconcile并计入判重。一次成功／失败目录列表完成已由现有客户端推进该值，不增加监听器、计时器或后台重试；同一列表修订与相同签名仍复用会话，语言变化不重启。新一轮列表对应旧版新StoredExtension对象，触发新会话；已有入口时间戳检测继续保留。

沿用解绑旧命令、同步结束旧JsSession／窗口、再绑定新令牌和执行入口的顺序。禁用或移除仍销毁所属会话、窗口及文件拖放规则；重新启用使用新代际，旧令牌不能访问新会话。某个扩展启动失败不影响其它扩展；失败代际在同一列表修订内不反复尝试，新的显式目录刷新可重新加载。

另补齐JsSession.start的WinRT异常分支：在初始项目事件的JSON／WinRT发布失败时，与原std异常分支一样记录原始错误、标记加载失败并停止会话，再重抛原HRESULT。此前这类异常会绕过清理。退出时待处理的脚本写入不会进入宿主，旧命令与请求令牌同步失效。没有改写脚本API、事件格式或存储格式。

## 验证

直接运行现有旧版ExtensionRuntimeHost.test.tsx中的三项实际测试：当前语言／变更不重启、同ID同版本替换重新读取、旧窗口关闭后才读取新入口。三项通过，另五项明确未运行，耗时3.01秒；不是全旧版扩展测试通过声明。

现有extension-js-tests新增生命周期模式，使用两个真实目录／manifest／入口、实际QuickJS和JsRuntimeHost。验证首次启动、同一修订／语言不重启、保持mtime替换、解绑→关窗→新绑定顺序、旧令牌拒绝、语法失败与另一扩展隔离、文件拖放清理、同一失败修订不盲重试、新修订恢复、禁用／移除／重新启用和最后析构关窗。独立WinRT启动失败场景核对原始HRESULT文本、未提交存储、失效命令／令牌和幂等停止。CTest `extension-runtime-lifecycle` 0.14秒通过，总0.19秒（extension-runtime-lifecycle-ctest.log），复用原测试可执行文件。

唯一正式Release／公共头和相关测试目标构建成功（extension-runtime-lifecycle-build.log）。同程序 `--script-entry-check --hello-runtime-only` 真实退出0，3.4993302秒（extension-runtime-lifecycle-formal-result.json），保留真实旧Hello Runtime示例的菜单、握手、窗口重开、Unicode设置／重置／持久化、关闭／禁用及作品像素／历史隔离检查。来源1212文件与快照、架构723源文件／302目标、差异检查通过，strict按剩余缺口返回1。

本结论覆盖已列启动／列表代际重载／失败恢复／停用路径，不扩展为任意外部回调异常、全部扩展包或所有OS窗口异常的穷尽验收。不新增UI／图标、应用版本、发布、外部工程、preview或用户数据清理。整体迁移仍INCOMPLETE。
