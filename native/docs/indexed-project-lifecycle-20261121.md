# 索引色工程读写与恢复模块（2026-11-21）

后续进展：2026-11-21已完成[索引色新建与转换入口](indexed-creation-conversion-20261121.md)，下文入口关闭描述保留为本阶段历史边界。
## 范围与来源

本模块承接已有索引色工程及混合RGBA/索引Cel的可编辑打开、保存重开与恢复，不把读取DTO支持当成生产编辑准入。旧版来源为project-format-decode.ts、project-format-encode.ts、document-model.ts和animation.ts；沿用已有真实legacy编码/解码、隐藏ID重映射及活动帧投影样本。已有颜色ID、色板顺序/空槽、链接、特殊资源和错误边界继续沿用，不新增工程格式、版本或布局。

新建对话框、颜色模式转换菜单和Lua新建索引色工程属于创建/转换入口，本模块未解除这些入口的独立守卫，也不将它们登记为完成。整体迁移保持INCOMPLETE。

## 必要原生适配

- 已知indexed模式不再登记为未支持内容；未知模式、格式、资源和结构继续拒绝。原生模式解析区分三个已知模式，不用RGBA替代索引存储。
- 可编辑导入与Document构造只接受RGBA/Indexed两种栅格枚举，Cel保留独立format；索引颜色ID不被重新解释为RGBA。蒙版仍要求RGBA。
- 无效链接修复及缺失帧补建继承原图层格式，索引空槽填充0；活动帧沿用已有legacy投影及修复语义。
- 网格/自由瓦片继续使用现有资源验证与重建路径，随后按原始特殊Cel格式使用已有可见色板匹配生成索引缓存；资源自身仍为原始RGBA。链接图层一致性同时比较格式和原始值。
- 保存时从原始清单回收明确登记、且不再由任何当前栅格/蒙版/笔刷/参考图引用的旧layer/Cel资源。活动帧投影会替换DTO的图层表面，仅依赖DTO的旧清理漏掉原显示缓存，导致下一次打开报“unmapped archive resource”；生命周期用例实际发现并修正。没有按扩展名删除未知归档内容，也不修改原文件。

## 验证与状态

indexed-project-reader既有实际legacy样本已扩展到可编辑构造、保存/独立重开、恢复；检查模式、原始ID、格式、偏移、Cel及显示内容，并保留原归档不变、坏tag/截断/资源缺失和解码预算检查。包含60组存储/布局、48组隐藏ID重映射、78组活动帧/瓦片重建和4组混合格式缓存样本；RGBA/灰度普通布局仍保留原断言。

正式检查入口为`--script-entry-check --indexed-lifecycle-only`：使用既有实际legacy索引归档，通过生产加载弹窗打开，提交现有笔画事务，调用Undo/Redo菜单、savePath写入及独立重开；所有输出位于标记的native/build测试目录，不改原样本或用户工程。

唯一正式Release构建通过（indexed-lifecycle-fixture-build.log），正式主题/指针下上述程序入口取得实际进程退出0。证据位于native/build/Release/indexed-lifecycle-test-owned-5784609/indexed-lifecycle-formal-passed.txt，保存产物及标记目录保留。首轮正式断言失败是夹具误把canvasPixels的原始ID当成已解析RGBA，选择了已有颜色；改用既有wandReferencePixels接口选取不同颜色后通过，没有改变无变化笔画语义。

三个受影响测试目标构建成功并直接运行通过，共3.67秒：indexed-project-reader、indexed-runtime、document-pixel-format。包含53组旧版真实合成及12组内容检查、共享/快照/蒙版边界，以及八种RGBA像素精度的转换/工具/预览/历史/脚本/保存/恢复回归。修正夹具时给工程生命周期增加实际合成颜色对比，单独复核indexed-project-reader通过（2.43秒）；没有重新生成未变化的oracle、重跑其余已通过目标或运行全量回归。

来源1071文件及快照、645源码/287目标架构边界通过，构建含Editor边界检查。文档/来源检查不代表程序运行验收；未进行人工鼠标、全工具组合或多显示器/DPI验收。创建/转换入口仍有独立迁移工作，不能据此宣称全部颜色模式模块或软件替换验收完成。
