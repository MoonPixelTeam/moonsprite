# 时间轴帧与Cel属性输入迁移（2026-11-23）

对照实际useTimelineContextActions.tsx、NumberInput、RangeField和FormField。Cel Z坐标之前在每次Change立即预览，与旧NumberInput默认live=false不一致；现复用ScriptNumberEntry，输入为草稿、失焦／Enter提交，表达式Enter不关闭，限值-999..999、步长1，保留既有Math.trunc与单次属性历史。数值标签接入同一原生拖动，关闭释放捕获。Escape沿现有关闭路径结束属性窗口；已应用预览仍按旧属性事务保存，不增加独立的显式文字提交。

帧时长保留原校验、1..60000、Math.trunc、选定帧目标快照、关闭／Escape差异和事务，补共享10ms步进器及EnterPad；步进以已接受时长为基线，未提交文字不参与。离开帧时长后关闭专用步进状态，其他共用字段不继承本入口行为。

实际旧版属性／选择保留两个测试文件16项通过（20.95秒，测试2.53秒）。新增原生检查覆盖Cel Z草稿／表达式Enter／非法恢复／步进和帧时长从已接受值步进；保留关联Cel、帧多选、关闭事务、UndoRedo和与作品绘图分离等原断言。唯一正式Release构建成功；--frame-duration-input-check最终1.163秒、--cel-picker-check最终0.820秒均exit0，保留原有完整断言。共用paletteInput退出帧时长时恢复numericStep=1及原0..100字段默认边界，清除临时numericValue／wheel和步进显示，避免影响后续调色板输入。来源1146／快照与diff通过，strict因全局缺口保持exit1。未新增人工图像验收，使用既有原生输入／标签素材。

整体仍INCOMPLETE，不将两个属性入口验收泛化成全部动画或长期组合通过。无新模型、公有Document／Editor接口、素材重绘、版本发布或用户数据清理。
