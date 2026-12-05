# 索引色新建与模式转换模块（2026-11-21）

状态：本模块功能接入及定向自动验证完成；未完成整体替换验收。

## 范围与旧版依据

承接 legacy/src/renderer/src/core/document-model.ts 的 createDocument、ensureIndexedPalette、convertDocumentColorMode，store/lua-script-service.ts 的 createScriptDocument、rasterLayerFromScript、createdLayerPixelCount，以及 store/workspace-commands-document-io.ts 的 convertColorMode 独立历史事务。

GUI 新建与 MSE 工作区新建沿用用户指定的 legacy/palettes/pixel-core-32.palette.json 32色默认预设，索引模式增加透明 ID0，槽位按8列补空；初始 Cel 存储为 indexed，像素全0，不通过转换事务初始化，不产生创建撤销项。新建对话框原生分段按钮、预设持久化、录制设置沿用原控件和流程，不改变布局。

Lua Sprite 按旧执行器继承当前工程颜色模式（第三个参数不会切换模式）；索引源工程的新建保留旧版透明 ID0、墨黑 ID1、月蓝 ID2、nextColorId=3及稀疏帧/图层结构，初始 dirty 且无历史。原始颜色ID与 surface.format 保留；格式不匹配在采纳前拒绝。创建像素计数使用非零ID，与旧版 createdLayerPixelCount 相同，避免把ID误作RGBA透明度。

颜色模式菜单启用 indexed，直接复用已有 Document::convertColorMode，不另写转换算法。该事务保留源存储身份、色板、原始ID和必要特殊资源快照，支持 Undo/Redo；同模式请求不新增历史。已有转换矩阵与混合格式测试继续作为事务证据。

## 验证范围

新增定向核心检查：GUI默认工厂的透明ID、槽位、空Cel格式、绘制/转换/撤销/重做、工程和恢复往返；真实Lua执行器的 indexed Sprite、原始ID写入、默认色板、计数、独立源工程与保存重开。已有 mismatch 输入继续拒绝。

正式程序入口 --script-entry-check --indexed-creation-only 检查实际新建对话框分段选择、预设保存/重新加载/应用、MSE工作区新建、RGBA/索引/灰度菜单与Undo/Redo、同模式无历史及保存独立重开。输出使用带 test-owned.marker 的独立构建内目录；原工程和用户数据不改。

## 验证中的发现

文档核心目标首次执行退出0（1.16秒）。真实Lua首轮在夹具的模式断言失败，核对 legacy/src-tauri/src/platform_scripts/lua_api.rs 的 Sprite 构造器确认其读取 target_mode，忽略第三参数。夹具已改为从索引色源工程执行，不扩展旧API语义；修正后的真实 lua-script-invocation 目标执行退出0，包含原始ID、默认色板、非零ID计数、源工程隔离及保存重开。

首次正式目标编译发现旧三参数创建回调误引用另一回调的 mode 变量；恢复该默认RGBA回调，带模式创建仍由原 createWithMode 负责。增量正式构建结果另记，不以核心测试通过替代。

## 最终结果

唯一正式 Release 增量构建退出0，日志 native/build/indexed-creation-module-fix-build.log。document-pixel-format-tests 执行退出0（1.16秒），修正后的 lua-script-invocation-tests 执行退出0；保留两次失败及原目录，不清理用户数据或缓存。未重复已通过且未变化的核心目标，没有全量回归或重新生成旧版oracle。

同一正式程序 --script-entry-check --indexed-creation-only 实际进程退出0（1.37秒）；证据 native/build/Release/indexed-creation-test-owned-7504828/indexed-creation-formal-passed.txt，包含保存产物 created-indexed.moonsprite。随后既有 --script-entry-check 实际进程退出0，覆盖修改过的真实Lua/MSE新建边界及新建后后续操作。没有人工鼠标、多显示器/DPI或全工具组合验收，不能把本模块验证扩大为全部索引色行为及整体迁移完成。
