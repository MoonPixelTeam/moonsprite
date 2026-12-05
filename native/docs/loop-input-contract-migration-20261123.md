# 循环节数值输入契约（2026-11-23）

实际来源：AnimationLoopSectionDialog.tsx调用NumberInput未指定live，而NumberInput默认false；此前原生LoopNumberEntry监听Change并立即更新value，与旧版不同。现保留普通数字草稿直到失焦／Enter／提交，表达式仍仅在提交时计算。复用PixelEntry现有步进按钮与轮询／加速机制、numericValue和原字段范围，步进及滚轮从已接受的数值按1增减，不从尚未提交的文本偷取数值。

原开始／结束帧范围1..frameCount、重复1..9999、显示预览Math.trunc及反向范围排序、有限／无限切换重置1、无效表达式恢复、默认名称和Unicode修剪、四方向和单次文档历史保持原有实现。EnterPad同步采用Enter语义，禁用或只读字段不执行提交。没有改循环节模型、序列化或播放算法。

旧版核心／工作区循环节与NumberInput共27测试通过（16.85秒，测试本体534ms）。原有smokeLoopDialogInteractions的“输入即更新”断言替换为实际旧版草稿／提交断言，保留原表达式、范围、有限无限、四方向、取消、无操作保存及UndoRedo检查；补共享步进检查。该完整数字流程由现有loop-unicode-name检查入口同时调用，避免为本次创建另一个程序或新增公开Editor接口。

唯一正式Release构建成功；--loop-unicode-name-check现先运行完整数字交互再运行原Unicode名称流程，1.297秒exit0。覆盖非live草稿、普通数字提交、共享步进、表达式Enter不保存、无效恢复、上下界、范围逆序、有限无限、四方向之一的实际保存、单次历史、no-op、取消、UndoRedo及名称修剪。未改变布局或素材；共享步进器复用既有渲染，没有新增人工图像验收。来源1144／证据快照及diff检查通过，strict仍因全局缺口失败。整体迁移仍INCOMPLETE，本项只关闭循环节数值契约差异，不将其泛化为全部工作区或长期运行验收。
