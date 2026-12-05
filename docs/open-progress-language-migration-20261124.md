# 共享文件加载进度九语言（2026-11-24）

依据 legacy/src/renderer/src/components/OpenProgressOverlay.tsx、core/open-progress.ts 及其实际测试。旧版可见内容固定使用 workspace.open.progressTitle、workspace.open.decoding、app.progress.processing；关闭仅隐藏进度，读取继续，快速任务在下一帧前完成时不显示。

保留原生 DocumentLoadingDialog 的后台future、16ms首次显示门控、隐藏后继续事件泵、候选发布保护、嵌套关闭保护和原图标／模拟进度动画。普通文件、恢复、图片序列与首页横幅读取均设置当前语言；不把隐藏按钮改成取消解码。

本轮补齐实际九语言标题、解析说明和保持窗口说明。标题测量最小宽度，正文与底部说明按字体测量换行，进度条与窗口高度随实际行数布局。沿用原生边框与素材，不复制旧DOM。

现有完整 timeline-gif-drop 检查加入九个真实待完成GIF候选窗口：延后显示、当前语言、行宽、隐藏继续完成、当前作品身份／像素／历史保护，并保留原快速成功／失败、慢任务、可编辑、退出延后、部分录像恢复及导出检查。首页横幅和恢复消费者各保留完整专项验证。未新增测试目标或重新运行全套编解码测试。

首轮构建因新增验收方法的const与既有Widget语言查询接口不匹配而失败，方法签名已修正；该次不计通过。最终唯一正式Release构建成功；完整 --timeline-gif-drop-check 13.720秒、--home-recovery-check 5.314秒、--home-banner-check 3.673秒均exit0。九个待完成GIF候选窗口、既有快速成功／失败／隐藏继续编辑／关闭保护、原图片序列／恢复／横幅和缩时导出链路通过。已查看实际2× open-progress-language.bmp：标题、解析正文、原进度素材／轨道及底部保持窗口说明完整，无重叠。本次未逐语言人工截图；来源1170文件／快照与diff通过，strict因其它已知迁移缺口保持exit1。完整文件失败提示本地化、九语言字形与全软件替换验收不据此宣告完成。
