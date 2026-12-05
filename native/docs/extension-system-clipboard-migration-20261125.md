# 扩展系统文本剪贴板适配（2026-11-25）

## 来源及实际缺口

旧 ExtensionRuntimeHost.tsx 的 clipboard.readText/writeText 使用 navigator.clipboard；空字符串是有效文本，没有文本表示时 readText 返回空字符串。原生 factory 直接使用现有 MIT clip::get_text/set_text。检查 clip.cpp/clip_win.cpp 确认：set_text先clear，零长度随后被set_data拒绝；get_text在无文本格式时返回false。这会导致扩展清空文本后收到失败，或从图片剪贴板读文本时收到错误。

原生 factory 继续复用 clip，不改vendor源码：空字符串通过单个UTF8 NUL写出有效空CF_UNICODETEXT；读取复用clip::lock，获取失败仍报错，无文本格式返回空，有文本时检查get_data结果。既有非空UTF8／Windows文本终止规则、权限、Promise回执和注入回调保持。此适配没有证明Windows对换行、嵌入NUL或孤立代理与浏览器完全等价。

## 验证设计与真实阻碍

新增 extension-system-clipboard-tests：在任何VM／WinRT／窗口初始化前创建专用window station和desktop，Windows为其隔离剪贴板；真实JsSession调用生产factory，独立进程仅加入该station并直接读取CF_UNICODETEXT。覆盖无文本、自定义非文本、空／Unicode／LF／CRLF／64K、真实持锁拒绝及失败后内容保留。测试不打开、复制、清空、恢复或打印交互用户剪贴板。

当前机器拒绝CreateWindowStationW，Windows错误5（Access denied）。初次和补诊断的失败日志分别为 `build/extension-system-clipboard-ctest.log`、`extension-system-clipboard-diagnostic-ctest.log`。停止发生在任何系统剪贴板访问之前。最终CTest将此明确环境缺失返回77／Skipped；其它创建／桌面选择／运行错误仍失败，不能把Skipped算作系统往返通过。没有改用用户剪贴板冒险替代隔离环境，也没有权限升级或盲重试。

独立 `extension-clipboard-adapter` 不打开系统剪贴板，检查真实factory底层适配函数的空／无文本／终止符、锁失败、数据失败与writer失败；初版0.04秒通过。它不代替独立进程／系统写入验收。

初次测试目标编译缺少clip头文件父目录，添加既有laf include路径后成功，失败日志保留。来源1225文件及证据快照通过。唯一正式产物及测试最终构建成功（`build/extension-system-clipboard-formal-build.log`）；最终CTest适配检查通过0.04秒，系统往返明确Skipped，见 `build/extension-system-clipboard-final-ctest.log`，不能将CTest汇总的100%解释为两项都已运行。

正式同程序 `--extension-workspace-check` 退出0，3.7002796秒，保留已有服务注入／失败／权限与只读系统文本探针；不增加交互剪贴板写入。结果 `build/extension-system-clipboard-formal-test-owned/result.json`，程序SHA256 `6b585e5913407c676e00cbee3648c52cee97b829a53da0b7dc4a06887a4a32cb`。此诊断同样不证明真实空文本写入或跨进程粘贴已通过。系统交互验收仍开放。没有修改应用版本、发布、创建外部工程或删除用户数据。
