# UI 移动与尺寸调整优化（2026-11-28）

## 实现与来源核对

- 读取统一 UI 规范；保留现有布局、尺寸、输入合帧与释放保存语义。
- `PixelPopupWindow` 纯平移复用 MIT UI `Window::moveWindow` 的 `offsetWidgets` 路径，避免重复最小尺寸测量和 ResizeEvent；尺寸变化继续完整布局。仍擦除旧位置并重绘新位置。
- 内嵌弹窗平移现有 `modalControl` 控件和背景；尺寸变化继续 `layoutModal`，共享层级与动画边界仍同步。
- 停靠栏目缩放比较前后帧的实际 Geometry，仅重排发生变化的可见分组，并将损伤限制在变化的栏目和画布／文档栏的旧、新区域。悬浮栏目已有移动优化保留。
- legacy 依据：`legacy/src/renderer/src/components/floating-panel.tsx` 的位置／尺寸独立更新；原生必要适配依据为 MIT UI 的 `window.cpp`、`widget.cpp`，许可已核对 `src/ui/LICENSE.txt`。具体登记在 legacy-provenance.json。

## 自动检查

正式 `build/Release/moonsprite-native.exe` 定向 Release 构建通过。最终产物于本次并行修改后的重新构建完成后验证，以下均退出 0：

- `--dialog-geometry-check`：增加连续 200 次纯移动，断言零布局／测量、子控件坐标准确；既有八方向缩放检查保留。
- `--docking-check`：既有合帧、焦点、停靠、悬浮和缩放检查。
- `--workspace-check --named-workspace-only --workspace-modal-layout-only`：实际输入拖动弹窗往返，逐个可见控件与完整 `layoutModal` 结果对照；保留内容最小尺寸和缩放回归。
- `--ui-geometry-performance-check`：几何等价、12 次窗口尺寸调整，以及悬浮栏目移动／缩放局部重绘与完整帧缓冲逐像素一致。
- 来源覆盖／证据快照检查通过（1277 文件）；差异空白检查通过。覆盖检查不代表全部 legacy 行为等价。

本次未完成全量测试：全量构建曾遇到 `tests/canvas_performance_test.cpp:194` 数值窄化错误；完整 `--workspace-check` 在本次拖动检查前的“New tab creation failed”断言失败，单独命名工作区路径另有“Workspace actual manager row switches layout and visibility”失败。本次使用上述现有独立入口完成相关几何验收，不将这些失败称为通过。

## 图像检查范围

查看默认 2× 的 `panel-docking-floating-smoke.bmp`、`panel-docking-dialog-focus-smoke.bmp` 转换 PNG，核对悬浮外框、叠放和标题。该手动渲染夹具不完整绘制所有表单输入；不据此声明所有弹窗控件的实机图像验收。实际帧缓冲一致性由上述自动检查验证。没有进行 1× 实机检查，也没有进行拖动帧率的前后对比。

只更新唯一正式产物；保留既有工程、恢复数据、其它并行修改和旧检查报告。

## 第二轮：中键平移与新建画布错位

用户报告新建画布弹窗移动后尺寸预设只露出一部分。根因是第一轮 `offsetWidgets` 只移动控件边界，`NewDocumentDialog::sizeViewport_` 仍保存旧绝对裁切坐标。现改存弹窗本地物理矩形，绘制、输入、滚动统一从当前弹窗原点导出显示矩形。此前普通子控件坐标检查不能覆盖此缓存，本轮增加实际 Segment 渲染像素对照。

中键平移与共享弹窗移动使用 NativePointerFrame 保存批次最后位置，在既有 Manager 最后 SetCursor、绘制前更新一次；8ms Timer 仅作没有 SetCursor 的输入后备。松开使用最终点立即提交，失去捕获和取消清理待处理动作；绘画笔划仍保留逐点处理。来源为 legacy `canvas-input-navigation.ts`、`useCanvasViewPreview.ts` 的 schedulePanPreview 和本机已有 PreviewPanel 合帧路径。

共享弹窗纯平移进一步复用 MIT UI move_region 软件滚动，源像素排除控件／显示损伤，GPU 和入口合成层继续重绘，遮挡及旧位置曝光按实际可绘区域处理。

最终正式 Release 构建成功，退出 0：

- `--dialog-geometry-check`。
- `--new-document-check`：每次移动发送 200 个事件；断言批次前不改变窗口，松开后预设真实绘制像素与移动前一致；六阶段移动／缩放的局部、全帧重绘一致，另包含既有剪贴板、语言和尺寸检查。
- `--drawing-pan-performance-check`：200 个中键移动合为一次更新且保留最终坐标，旋转之外的既有小位移、分数倍率和大跳变逐帧全量重绘对照、作品像素、缓存上传与历史不变检查通过。
- 来源覆盖 1278 文件和证据快照通过，修改文件的空白差异检查通过。

新增画面诊断显示早期“新建画布重绘不一致”仅位于取消按钮焦点颜色：夹具相隔80ms取样，比较了不同过渡时刻。几何夹具在取样前结束样式过渡并刷新（应用运行时动画不变），保留完整像素比较，不跳过差异区域。失败时的双帧仍保留在 `build/Release/build/test-tmp/new-document-move-{partial,full}.bmp` 便于审计。

同一程序的突发事件测量：合帧200个样本约6.87ms；`MOONSPRITE_POINTER_FRAME_REFERENCE=1` 逐次更新参考约9.18ms。该参考保留本轮捕获移动的快速分发，不能当成完全旧版耗时或实机帧率。逐帧绘制耗时没有明显下降，主要改善批次重复工作。`MOONSPRITE_POPUP_MOVE_REFERENCE=1` 保留纯重绘参考路径。没有声称高刷新率体感或1×实机验收通过。

图像核对查看了新建画布移动后的局部／完整帧，尺寸预设均完整显示。随后尝试 computer-use 实机操作时检测到用户正在使用窗口，停止插入操作；该部分不作为人工拖动验收。唯一正式程序已更新并从 `start-native.bat` 打开。

## 第三轮：选区变换拖动

普通浮动选区内容与选区边框拖动复用 NativePointerFrame：保留批次最后的完整鼠标事件（坐标、按钮、修饰键），在既有绘制前刷新点运行原变换处理器一次。旋转、缩放、斜切、四点自由变换和移动继续使用原有几何、采样、透明度与历史逻辑。按键边界先刷新；松开使用最终坐标；取消清除未发布事件。套索、选区画笔及新建框选继续逐点；free-tile 保留 legacy 明确的即时路径。工具栏值仍由原处理器同步，未删除动态数值反馈。

legacy 核对：`canvas-input-transform.ts`、`canvas-input-selection.ts`、`useCanvasSelectionTransform.ts::scheduleSelectionPreview/flushSelectionPreview`；后者已使用单 RAF 预览与即时例外。本轮仅适配到已有原生批次刷新点，未替换底层光栅化算法。

最终唯一正式 Release 产物构建通过（20:22）。运行检查：

- `--selection-transform-performance-check` 退出0。通过实际命中点和鼠标按下／松开，比较原逐事件处理与200事件合帧：内容移动、边框移动、缩放、旋转、斜切、四点变换。最终完整画布RGBA、选区边界／mask一致；每次只提交一次历史，Undo恢复源像素，Redo恢复结果；松开点包含未先发送Move的最终位移。
- `--modifiers-check` 退出0。旧模拟指针helper补充与生产相同的批次刷新点；不降低断言。
- `--drawing-pan-performance-check` 退出0，保留画布逐帧像素与历史回归。
- 来源覆盖1278文件、证据快照及修改文件空白检查通过。
- `--workspace-check --selection-transform-drafts-only` 退出1，错误为既有 `Workspace actual manager row switches layout and visibility`；不声明草稿路径或全量工作区通过。

本机128×128夹具、默认2×、每批200次移动（毫秒）：

| 操作 | 逐事件 | 合帧 |
| --- | ---: | ---: |
| 内容移动 | 502.0 | 13.1 |
| 边框移动 | 306.2 | 13.5 |
| 缩放 | 650.0 | 13.5 |
| 旋转 | 643.9 | 11.8 |
| 斜切 | 468.5 | 14.1 |
| 四点变换 | 488.8 | 5.8 |

原始记录：`build/test-tmp/selection-transform-performance.txt`。这些数据包含突发事件处理与一次刷新，不是交互FPS，也不是单个大型选区光栅化加速倍数。本轮未进行1×或实际鼠标连续拖动图像验收；验证范围为实际输入处理器与最终像素／选区／历史自动对照。没有运行全量测试。
