# 扩展动态菜单模块（2026-11-25）

本轮迁移依据为实际 `legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx` 的onMessage内部handle分支、`core/extension-command-state.ts` 的setExtensionMenuItems及既有测试；显示与组合依据为 `components/app/AppMenuBar.tsx`。menus.setItems在外层分支处理，不能拿不含此分支的低层handleRequest当作完整依据。

## 对齐行为

旧版检查顺序是menus权限→menuId字符串→当前扩展声明该菜单→commands权限→菜单内容。原生此前先检查额外commands权限，且部分坏参数直接产生WinRT类型错误。现复用MenuState的declaredMenu校验，将menuId类型／归属放在commands权限前，保留主权限仍最先检查。

内容验证对齐真实旧版：可选标题为非空trim字符串、最多80个UTF16代码单元；items必须为数组且不超过64；每项id／event为1..80位ASCII字母／数字／点／下划线／横线，name同样按UTF16长度与JS trim验证，checked必须boolean，dividerBefore可省略但提供时必须boolean。大小写敏感，重复ID拒绝，所有无效／重复项统一返回“菜单选项无效或重复。”。标题错误、数组错误保持各自原错误。有效数据中的空格／非trim字符不被改写。

先完成全数组验证，再发布标题和菜单项，失败保留原值。false分隔线与省略分隔线归一为同一结果，重复相同更新不增加revision或通知；标题与内容同时改变也只通知一次。未提供标题时保留原标题，清空条目不清空标题；停用清除所属标题／条目／命令状态，重复清理不通知。

checked／visible的独立补丁、扩展隔离、订阅者遍历和原生菜单呈现继续复用。已核对原AppMenuBar与presentTopMenu：动态条目保序、覆盖同ID静态项、分隔线、动态勾选值与隐藏命令语义保持，没有改写呈现架构、点击路由、字体或图标。

## 验证

`make-extension-menu-oracle.cjs`执行真实旧版onMessage内部handle和命令状态模块，去掉TS类型，不复制条件或验证公式。289组请求／状态覆盖四种权限组合、原始／缺失参数、未知菜单、Unicode／80代码单元标签、64／65条目、ID／事件／checked／dividerBefore错误、大小写与重复、失败标题更新、重复归一更新、清空及两次清理。原生准确回执、最终标题／条目、revision增量和通知次数全部通过；原请求宿主回归也通过，见extension-dynamic-menu-oracle-result.log。

旧版extension-command-state.test.ts与ExtensionRuntimeHost.test.tsx两文件14项测试全部通过，6.10秒，包含实际所有者／可见性／动态条目及禁用清理检查。未将源码比对或输入生成数量算作产品功能百分比。

唯一正式Release／公共头及请求测试目标构建成功（extension-dynamic-menu-build.log）。正式同一程序 `--extension-menus-check` 真实退出0，7.0213856秒（extension-dynamic-menu-formal-result.json）：现有真实原生菜单／面板、动态名称／勾选／显示／分隔与点击派发、旧代际排队动作、设置窗口／九语言以及关闭／禁用／移除清理检查通过。未新增人工物理点击或全软件替换验收。

来源1214文件与快照、架构723源文件／302目标和差异检查通过，strict因其它迁移缺口仍为1。无新UI／图标、版本、发布、外部工程、preview或用户数据清理。整体迁移仍INCOMPLETE。
