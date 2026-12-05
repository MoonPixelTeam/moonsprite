# 画布缩放与图层属性交互性能（2026-12-01）

## 范围和来源

用户报告画布缩放及图层属性弹窗交互卡顿。本轮沿用现有视图缩放、512×512 文档、图层属性事务及原生组件；不改变缩放档位、低于100%的采样、属性预览/提交语义和界面排版。

核对 legacy `components/app/QuickCommandBar.tsx` 的整组透明度、`components/panels/LayerPropertyEditor.tsx` 的 RAF/40ms 预览以及对应 `LayerPropertyEditor.preview.test.tsx`。原生适配核对 `.cache/aseprite/src/ui/widget.cpp` 与 MIT 许可。

## 已定位的问题

快捷指令栏在 `paintComposite` 中已经绘制所有按钮，但透明子按钮仍独立进入 UI 背景回放。相邻按钮共边使回放重复进入父组件及画布。修复将这些按钮登记为由父组件绘制：保留完整输入、焦点、提示和动画状态，损伤转交父组件；生成的 MIT UI 适配跳过它们的独立回放和子控件挖空。依赖缓存源码不修改。

## 验证状态

新增 `--interaction-latency-check` 在同一进程路径测量输入、绘制和呈现，检查局部/全帧像素、缩放缓存不变及属性单次历史/Undo。`MOONSPRITE_QUICK_REPLAY_REFERENCE=1` 恢复修复前的透明子按钮路径，供同一程序前后比较。

文档/来源检查与运行及图像验收分开记录；来源覆盖不代表全部旧版功能等价。

第二轮进一步收紧属性预览的失效范围：

- 不透明度等内容变化只让弹窗外露出的画布失效；入场透明动画期间仍保留完整重绘。
- 名称变化仅更新名称行、弹窗标题及时间轴缓存的失效标记；显示色及祖先色变化继续重绘时间轴格子。
- 遮挡检查使用已经布局的 `modalSurface` 物理边界，完全被覆盖的区域提前退出。
- 图像检查发现已有 `LayerOpacity` 快速分支跳过了 `TimelineButton` 的父级绘制，导致名称行残留旧文字。它的 `onPaint` 本身为空，现恢复到已有时间轴缓存绘制路径。

首轮同机512×512、默认2×、16次操作、含输入/绘制/呈现的比较：旧回放路径缩放31.9ms、不透明度141.5ms、名称40.9ms；仅修复快捷指令栏后分别11.1ms、31.3ms、32.2ms。单独控件悬停不足1ms，未单独复现高耗时；改属性造成的同步重绘会阻塞后续鼠标反馈。以上是限定夹具数据，不代表所有工程的实测帧率。第二轮数据：缩放10.75ms、不透明度16.11ms、名称12.88ms；2048×2048分别11.98ms、147.98ms、11.08ms。大画布不透明度仍有明显整图合成成本，因此继续优化。


## 普通 RGBA 合成优化

核对 legacy `core/document-composite-raster.ts::compositeNormalLayers` 和 `core/raster.ts::blendWithModeInto`、`blendOver` 的 source-over 公式。透明目标像素混合后保留源 RGB，只计算透明度；原生正常 RGBA 行缓存256个 Alpha 的结果，保持原公式的浮点运算与取整顺序。目标非透明、蒙版、索引色、效果和其他混合模式继续走原路径，不扩大颜色语义变化范围。

`layer-compositor-tests` 新增原标量公式对照：所有256个源 Alpha、256个通道值、0至100的透明度百分比及极小透明度，分别覆盖透明底和混合不透明/半透明底。运行结果与最终端到端数据记录在下方。


## 最终验证（正式 Release）

正式程序和 layer-compositor-tests 构建通过。以下为同机默认2×、每组16次输入/绘制/呈现总耗时的均值，单位毫秒：

| 夹具 | 缩放 | 不透明度 | 名称 |
| --- | ---: | ---: | ---: |
| 512×512 修复前路径 | 31.89 | 141.46 | 40.89 |
| 512×512 最终 | 12.04 | 7.63 | 11.63 |
| 2048×2048 第二轮（合成优化前） | 11.98 | 147.98 | 11.08 |
| 2048×2048 最终 | 9.18 | 31.28 | 11.24 |

原始报告：`build/test-tmp/interaction-optimized.txt`、`interaction-large-optimized.txt`。大画布早期 reference 测试与编译并行，不能用作严格前后比较，所以上表仅列编译结束后的第二轮与最终数据。单独悬停约0.10ms，开启动画悬停约0.17–0.32ms；未单独复现高悬停延迟。实际用户体验也会受连续重绘阻塞影响。这是普通单层 RGBA 夹具，不代表复杂多层/效果工程都达到同一耗时；大画布透明度仍约31ms，不能宣称稳定60fps。

- 自动检查：layer-compositor-tests 通过（含约1337万像素标量对照）；两个尺寸 interaction-latency-check 均退出0，局部/完整画面、缩放不新增上传/历史、属性一次提交及Undo通过；quick-command-check 退出0。
- 未通过的检查：本轮 dialog-geometry-check 退出1，`Dialog translation reflowed content or lost child coordinates`，发生在独立 MovePopup 平移夹具，尚未确认原因，不宣称所有弹窗回归通过。早期 wheel-performance-check 也未通过（本轮改动前已出现无关区域重绘/首帧像素断言），新确定性夹具不能代替对该失败的修复。
- 图像验收：实际查看 `build/test-tmp/interaction-final.png`（2048）及 `interaction-optimized.png`（512）；弹窗、画布和快捷栏正常呈现，名称行及弹窗标题均为Layer15，不再残留旧名称。没有进行人工鼠标体感验收，不宣称覆盖所有弹窗交互。
- 文档/来源：provenance覆盖1279文件及证据快照通过，相关文件diff whitespace通过。未运行整个测试集，未声明全量迁移完成；strict已知迁移缺口仍保留。
