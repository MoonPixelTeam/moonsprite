# 大画布局部缓存更新优化（2026-11-28）

## 问题与来源

同一绘制周期内，`CanvasRenderer::noteChange` 把全部改动合并为一个包围矩形；分离的小笔触可能触发近乎整画布的合成与上传。重复报告同一 contentRevision 还会清空此前累积损伤，使下一次同步回退到整画布。

核对来源：

- legacy `src/renderer/src/components/canvas-composite-cache.ts::invalidateRect` 保留 bounded dirtyRects，普通32区域、活动笔划256区域，并按上限收敛。
- Aseprite `.cache/aseprite/src/render/render.cpp` 使用 gfx::Clip 裁切实际源／目标区域；该 render 模块的 MIT 许可已核对 `.cache/aseprite/src/render/LICENSE.txt`。没有复制其非 MIT 模块。
- 复用原生已经使用的 MIT gfx::Region、区域合成器、颜色与洋葱皮逻辑和 Skia RGBA 上传接口。

## 本轮修改范围

- 同一版本重复通知只去重，保留已记录的损伤。
- 连续、完整观察到的内容更新保留精确分离区域；超过32个矩形时收敛到原包围矩形，控制存储与遍历成本。
- 无显示状态／渐变／浮动预览变化、无可见图层／组样式时，按区域合成和上传；空间效果、未知版本、新文档及其它原有回退仍走原安全范围。
- 同步结束清除区域记录；主画布和预览栏目共用此缓存组件。

不改变作品、历史、采样方式、倍率、像素质量或布局。本轮没有将初次加载、整体滤镜、全部多层变换改为分块异步渲染；不声称所有大画布路径已经无卡顿。

## 自动检查与性能证据

`canvas-performance-tests --large-canvas`：2048／4096、单／双图层，在四个相距很远的位置做5×5半透明小笔触，在同一显示周期同步。逐行比较完整实际帧缓冲与新建完整合成缓存，并检查 Undo／Redo 显示一致。

本机 CPU 离屏缓存更新数据（毫秒，不包含笔触执行、首次缓存建立、输入、呈现或磁盘IO）：

| 画布／图层 | 修改前 | 修改后 | 修改前上传像素 | 修改后上传像素 |
| --- | ---: | ---: | ---: | ---: |
| 2048²／1 | 2.34 | 0.011 | 4,194,304 | 100 |
| 2048²／2 | 105.06 | 0.032 | 4,194,304 | 100 |
| 4096²／1 | 8.02 | 0.012 | 16,777,216 | 100 |
| 4096²／2 | 365.57 | 0.051 | 16,777,216 | 100 |

原始记录：`build/test-tmp/large-canvas-before.txt`、`large-canvas-after.txt`。这是一类已定位问题的测试数据，不能换算为实机整体FPS或所有操作的加速倍数。

同一测试进程使用 `MOONSPRITE_DIRTY_UNION_REFERENCE=1` 可保留旧包围矩形上传路径（仍包括重复通知修复）；4096²双图层约295ms、上传16,232,841像素，见 `large-canvas-union-reference.txt`。

边界 oracle 通过：RGBA／索引色／灰度，各自带／不带洋葱皮；重复报告、重叠区域、取消、80个区域超过上限、漏报版本后的完整修复、图层透明度失效。

现有 canvas-performance 主测试、checkerboard、palette-preview 均退出0。tilemap-preview 在“Tile preview forced full canvas/frame upload”断言退出1；用 `git show HEAD:native/src/canvas_renderer.cpp` 的未修改渲染器、同一测试对象和依赖单独编译基线，得到同一失败。基线文件仅位于 `build/test-tmp/`，没有替换正式程序或用户源码；该既有失败未计为通过。

来源覆盖检查通过1278文件，修改文件空白检查通过。

正式 `build/Release/moonsprite-native.exe` Release 构建成功（20:44）。最终产物的 `--drawing-pan-performance-check`、`--selection-transform-performance-check` 均退出0：绘画像素与Undo/Redo、平移逐帧完整画面对照、六类选区变换的RGBA／mask／历史对照均通过。随后从唯一 `start-native.bat` 打开正式程序。未运行全量仓库测试，未将既有瓦片失败称为通过。

## 验收边界

本轮不改变UI几何；已验证的是区域合成、上传与完整像素对照，没有进行1×／2×实机截图或连续鼠标拖动FPS测量。保留既有未提交修改、用户工程、恢复与构建缓存。
