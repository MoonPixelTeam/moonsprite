# 最近颜色记录入口对齐（2026-11-27）

本页纠正上一轮对“形状/渐变未接记录”的泛称。实际来源为 `canvas-recent-colors.ts`、`canvas-render-frame.ts`、`canvas-input-shape.ts`、`useCanvasRotatableGeometry.ts`、`useCanvasShapeCommit.ts`、`canvas-input-fill.ts`、`history.ts::pixelEditHasChanges` 及 `recent-colors.ts`。

## 最终行为

- 普通笔画、喷枪、填充使用已有首次真实像素编辑门控；前轮共享存储接线继续保留。
- 形状、直线、曲线、自由形状和多边形实际入口生成几何预览，不挂接 `drag.edit`；部分 kind 还不在通用门控允许列表中。因此旧版不会在这些预览或提交时记录最近颜色，原生也保持不记录。不能仅凭通用函数允许 kind=shape 就推断真实入口有编辑载荷。
- 普通渐变的实际 `endGradient` 仅在起终点有移动、图层允许编辑、栅格编辑存在且宿主提交成功时调用 `rememberRecentColors`。端色数组为 `[终色, 起色]`，依次前插后起色在前；此路径没有透明起色排除。
- 自由瓦片源渐变的独立分支没有记录调用，原生同样排除；取消或无变化提交不新增记录。

原生仅修改现有 `applyGradientGesture` 的成功分支，复用已有共享列表及原子保存，保留自由瓦片编辑事件和全部提交/取消语义。没有新增预览提交或另建绘图状态。

## 纠错与证据边界

本轮最初错误地把通用门控的 kind=shape 条件当成真实形状入口能力，曾加入只读像素变化查询和形状预览记录。追到实际 begin/end 与几何回调后确认该推断错误，已撤回查询、公开声明、门控访问器、形状调用和对应探索性测试。相关失败日志保留；这些探索性检查不作为最终迁移证据。

新增 `scripts/verify-recent-recording.cjs` 执行实际旧 loader/remember、pixelEditHasChanges、形状 begin 和渐变 end 函数。69组覆盖五类形状实际入口无edit，以及渐变 source/moved/locked/edit/commit/透明起色分支。栅格应用、历史接纳、几何回调是显式替身，只证明记录调度，不证明栅格算法或原生窗口路由。实际旧几何与提交函数源码同时核对，未修改 legacy。

该旧版检查通过，日志 `native/build/recent-recording-legacy-check.log`。最终原生 recent-colors CTest通过（0.12秒），包括透明起色端点及既有MRU/门控/持久化；日志 `native/build/recent-recording-alignment-ctest.log`。来源1269文件和编辑器751源码检查通过。没有重复旧库导入整套测试，因为其生产路径未改变。

## 正式构建接续

`native/build/recent-paint-timing-build.log` 已退出0，但不作为最终交付。随后从最终源码增量构建 `recent-colors-tests moonsprite-native` 成功（exec session 50932，退出0），日志 `native/build/recent-recording-alignment-build.log`。最终源码库上的 recent-colors CTest再次通过（0.10秒），日志 `recent-recording-alignment-final-ctest.log`。唯一正式exe SHA256：F33DB4B6FDC3FA1A5A8E91DCF81E8A3634419FAD627B93F0305BD9B1E96278C6。此前构建待完成状态由本结果取代。

桌面仍停止。未运行真实形状/渐变交互、保存重启或窗口验收；全软件迁移仍未完成。
