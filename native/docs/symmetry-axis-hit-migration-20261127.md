# 对称轴有限线段与重复画布命中（2026-11-27）

最初检查更多菜单，现有showSymmetryMenu已经接入复位/锁定/线宽/颜色及九语言，因此不重复重写。实际新缺口在Editor::symmetryHit：原生按无限直线距离选轴，并要求点位于原画布；旧useCanvasSymmetryControls先取得连续局部坐标，中心优先，随后对symmetryAxisSegment返回的有限线段计算距离。斜轴仅触及单角时线段为null，端点外的投影不能作为无限轴命中。旧useCanvasViewportGeometry连续坐标经tileRepeatMappedPointForCopies，off不裁切画布坐标，重复模式只接相邻副本并回映局部点。

本轮在独立纯头symmetry_axis_hit.h移植旧段构建：epsilon1e-6、画布候选裁切/去重、排序取首尾，少于两点拒绝；水平/垂直保留旧边界规则。有限点到段投影clamp0–1；中心优先，半径max(.35,9/zoom)，轴半径max(.25,max(7,thickness/2+4)/zoom)，稳定水平/垂直/上斜/下斜顺序，旋转对称仅启用水平/垂直引导。锁定只在Ctrl时允许，与旧版一致。

Editor沿用当前连续逆旋转/镜像坐标及物理canvasScale，保持viewport输入面裁切；取消旧canvasDocumentContains提前拒绝，用现有repeat::map承接旧off/相邻重复副本映射后命中。轴开启的可见性核对也复用同一有限段构造，删除原重复候选几何代码，保留原显示变换/视口相交及重新定位流程。未更改轴拖动中心/取消/历史、样式偏好、图标、菜单或像素绘制算法。

新oracle直接执行旧useCanvasSymmetryControls完整函数，React仅用useRef空ref替身，实际旧symmetryAxisSegment、symmetryGuideAxisEnabled及tileRepeatMappedPointForCopies也由原源码切片加载。外层只提供文档/指针/缩放/锁定字段与重复坐标映射，不替换命中算法。生成69120组：32轴组合、3个画布/中心（角点与细长画布含半像素）、3倍率、2线宽、锁定/未锁/Ctrl三状态、off/x/y/both及10点位置，含中心阈值两侧、外端点、相邻和超出副本。C++实际生产helper逐项比较，两个CTest通过0.51/0.31秒（总0.89秒），日志build/symmetry-axis-hit-ctest.log。

最初generator取片锚点误写为export const tileRepeatAxisOffsets，实际函数未导出；构建前执行即失败，已修正为实际const锚点，不改旧语句。脚本初次工具传输因正则反向引用转义失败、未执行；随后改用不需该转义的import擦除。此处均非生产行为回退。

编辑器753源码、架构753源码/310目标和修改diff检查通过。来源1273文件及证据快照通过。正式Release构建退出0，日志 `build/symmetry-axis-hit-build.log`；唯一正式exe SHA256为 `F1BC6E9343EC0DE5CF975415C4E33E1522A8EB996D5E569D6F776DF723FC9B78`。桌面仍停止，未执行真实光标/捕获/旋转/多DPI验收；oracle只证明连续坐标域命中，不证明完整桌面输入链。全部功能迁移保持INCOMPLETE。
