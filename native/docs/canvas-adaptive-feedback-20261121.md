# 画笔、选区与指针自适应预览模块（2026-11-21）

状态：本模块功能接线、核心像素与正式入口定向验证完成。整体功能迁移和完整桌面替换验收仍为 INCOMPLETE。

## 旧版行为与原生承接

直接依据 canvas-render-brush.ts、canvas-adaptive-outline.ts、canvas-render-selection-paths.ts、canvas-render-selection-preview.ts、canvas-magic-preview.ts、useCanvasBrushOverlay.ts、canvas-visuals.ts 和 CanvasStage.tsx。没有按工具名称推断交互，也没有引入浏览器或新的图标系统。

普通画笔、橡皮与液化边缘使用已经渲染的冻结背景，继承上一模块的浏览器滤镜量化及裁切快照。普通“边缘”模式先裁切笔刷覆盖范围，再提取边界；“完整边缘”保留画布外的轮廓。复用已有边界缓存、重复邻点映射、像素预览合成和事务。奇数物理描边按旧版 alignCanvasStrokePath 对齐，完整像素预览之后再绘制轮廓。液化直接承接旧 overlay 的行跨度和相邻行暴露边规则。

画笔边缘、液化边缘和动态十字指针读取 cursorColor 设置；选区角标和魔棒读取独立 selectionPreviewColor 设置。两套自定义颜色均保留 alpha，设置可持久化，自动模式不启用自定义颜色字段。矩形／套索路径仍按旧版从文档采样，不擅自替换成背景滤镜。喷枪沿用自己的自动滤镜，不因新增自定义指针设置改变行为；其线宽纠正为按实际画布物理缩放夹取1–2px，独立于界面缩放。

十字指针复用实际旧版31×31 SVG路径、黑色外描边、方形端点和15,15热点，将浏览器CSS颜色语法转换为原生SVG解码器接受的 rgb＋stroke-opacity，并适配下述实际端点栅格差异。复用现有SVG解码器及OS cursor接口，保持原生指针缩放1，一次缓存一个自定义颜色。铅笔和选区的固定指针素材及语义保持。

魔棒预览只在后台新结果发布、取消或工程／几何变化时上传一次A8蒙版；旧布尔字节在上传时归一化为255。每帧以最近邻、标准DstIn和一次路径绘制保留透明孔洞，不逐点读取文档合成，不为大选区建立逐像素矩形。外边界用Clamp配合目标矩形覆盖率，保持位图绘制在半像素边缘的语义。选区八个角标共用同一冻结背景，各矩形依次SrcOver，保留重叠处的透明度。

## 定向检查

扩展既有 canvas-adaptive-contrast-tests，复用24组真实Edge滤镜背景，新增填充路径、重叠矩形批次、稀疏A8位图和半透明自定义颜色，共96组附加原生参考比较。参考使用完整滤镜背景及普通Skia着色器／绘制，不复用生产裁切。检查发现Graphics::drawRect在矩阵之前偏移坐标，而drawPath先应用物理偏移再组合矩阵；新增绘制统一经drawPath，保留旋转／镜像与非零偏移。

24组原描边检查及96组附加检查通过，8位通道容差2；原浏览器与Skia124亚像素AA差异仍独立登记，未提高滤镜容差。设置默认／RGBA保存重载／非法颜色检查通过。后台魔棒既有生命周期检查通过；新发布修订用于位图失效，没有更改工作队列和选区事务。

同一oracle脚本提取并实际执行旧 crosshairCursorForColor，Edge生成三组不透明、半透明和透明颜色的31×31位图；保留源码SHA256与浏览器版本，供正式程序比较实际原生SVG解码结果和OS指针缓存。

## 验收边界

首次正式Release构建退出0（adaptive-feedback-module-build.log）。正式入口发现1px彩色十字线的8个端点：实际Edge为半覆盖，SkSVG square端点为全覆盖。保留3px黑色square外描边，将原生SVG彩色线端点转换为butt后，三组颜色全部961像素在原通道容差2内通过；这是保持旧位图的格式适配，不把后端差异直接放宽为通过。相关增量构建退出0（adaptive-feedback-cursor-cap-build.log），正式adaptive-feedback实际进程退出0，轨迹adaptive-feedback-cursor-final-trace.tsv。

正式入口还覆盖完整轮廓完全位于画布外、none/full绘制中不额外描边、画笔/橡皮跨显示背景自适应、动态十字与固定铅笔角色分离、稀疏魔棒孔洞及alpha、选区角标alpha、液化彩色轮廓，以及作品/历史/修订只读。adaptive-airbrush、indexed-tools、free-source-preview已有受影响入口实际退出0。mask-brush-preview旧断言在AA角点要求纯白，现改采同一条边的中段，保持隔离蒙版取色检查；最终复核结果追加于下。

查看正式入口生成的brush/wand/corners/liquify四张80×64裁切位图，轮廓与孔洞可见、角标及彩色线位置正常；不把小图当作整窗或桌面输入验收。最终唯一正式Release构建退出0，日志native/build/adaptive-feedback-final-build.log。最终mask-brush-preview与adaptive-feedback实际进程退出均0，轨迹分别为adaptive-feedback-final-mask-brush-preview.tsv、adaptive-feedback-final-adaptive-feedback.tsv。四个受影响既有入口加一个新增入口均有实际运行通过证据，没有全量回归。来源1075文件及快照、647源码／288目标架构边界和diff检查通过。没有版本修改、打包发布、提交生成物或清理用户数据。真实鼠标、多显示器／DPI、GPU硬件及长期使用仍属于整体替换验收。
