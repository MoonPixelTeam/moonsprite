# 补间曲线与路径子窗口迁移（2026-11-23）

直接对照旧版TweenEasingDialog／TweenEasingEditor／CurvePlot／NumberInput／FormField和AnimationTweenPathEditor／AnimationTweenPathPresets。旧版曲线窗口不是form，数值Enter只提交并离开字段，不触发Apply；原生此前全窗口Enter直接应用，现已修正。四字段0–1、步长0.01、默认非live、预设转custom、reset、指针cancel／lost capture原语义保留，改为共享ScriptNumberEntry与ScriptNumberLabel；表达式Enter、非法恢复、步进和物理标签拖动均定向检查。

曲线绘制保留实际101采样曲线、最多40帧位置标记和原124单位坐标换算，补坐标轴说明及8逻辑像素控制点。实际窗口原点加入标签／提示坐标，消除移动子窗后的错位。字段使用to_chars最短往返显示，不改内部double值，避免0.58显示为0.57999999999999996。

路径窗口保留既有完美像素绘制、Shift线段、Ctrl+Shift约束、局部UndoRedo、锚点、平移／缩放和路径预设算法。补原路径名称、路径库标签、相对路径复用说明和原操作提示。修复固定尺寸子窗直接沿父窗原点导致右侧操作出屏；现按现有显示器坐标居中，最大不超过显示器可见范围。使用现有原素材和原格式，未引入新图标或另一套路径逻辑。

## 验证记录

旧版两测试文件共10项通过，总12.01秒、测试本体2.03秒；传入不存在的TweenEasingDialog.test.tsx并无对应文件，不算作第三文件通过。两个原生核心测试通过0.89秒。第一次正式完整quantization-morph流程7.290秒exit0，包含曲线／路径取消应用、原路径本地历史、终点、生成与工程重开。首次图像核对发现小数显示过长与路径窗口右侧出屏，均修正；最终唯一Release构建成功，完整quantization-morph窗口检查7.343秒exit0，新增普通数字Enter仅失焦及最短小数显示断言通过。两张最终2×图像tween-easing-child-reviewed.bmp、tween-path-child-reviewed.bmp已核对，曲线标签及数值清晰，路径窗口全部按钮在屏幕内。来源1144文件及快照、diff检查通过，strict继续因整体缺口exit1。

新增夹具仅验证用户可观察契约；不改变产品栈大小、不替换算法。未修改public Document／Editor接口。所有图标继续来自已登记legacy素材。已核对legacy许可证允许内部开发／测试，无打包发布或二进制分发。

整体仍INCOMPLETE，不能将子窗口完成解释为全部迁移或硬件／长期验收完成。
