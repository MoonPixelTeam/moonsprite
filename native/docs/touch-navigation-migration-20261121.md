# 触控与多指手势迁移（2026-11-21）

状态：模块功能接入及定向验证收拢；物理设备替换验收未完成，整体迁移 INCOMPLETE。

## 旧版依据

- `legacy/src/renderer/src/components/canvas-touch-navigation.ts` 与其同名测试：触点顺序、导航／绘制所有权、固定双指对、取消与手势时间阈值。
- `canvas-touch-navigation-ports.ts`：既有画布平移、缩放／旋转预览、绘图取消、取色和历史命令接线。
- `useCanvasDeviceRouter.ts`：原生笔输入启用时的 penDown/penUp、防误触、失焦和工程切换。
- `legacy/src/renderer/src/core/view-geometry.ts`：旋转／镜像、画布／视图旋转支点、变换后的平移和锚点缩放。
- `file-preferences.ts` 与 `TabletInputSettings.tsx`：触控模式默认导航、双指缩放默认true、旋转false、手势撤销true、直角吸附true、长按取色false。旧原生占位的缩放false已纠正。

## 实现边界

`editor_touch.cpp` 在正式宿主窗口上安装 Windows 子类过程，仅在画布拥有触点时截取 PT_TOUCH；其他控件继续交给原LAF输入处理。LAF现有 Interaction Context 会合并触点为滚轮／放大事件，`MouseMessage` 没有触点ID，无法直接表示旧版多指语义，因此在合并前保留触点，再通过弱所有者 UI FIFO 回调处理；不修改上游缓存，不创建新的窗口或浏览器输入层。每触点保留按下顺序、实际ID和起点，系统提升出的兼容鼠标包不得产生第二笔绘制。取消／工程切换使陈旧队列代次失效。

单指导航，双指缩放／旋转／平移，双指与三指轻点分别进入原撤销／重做命令。300ms轻点、7显示器相对像素移动、160ms快速第二指接管、450ms长按和180ms笔释放防误触均依据实际旧版，不自行设计新阈值。绘制模式调用现有画布工具；快速第二指只取消未建立的首指笔画，已移动或超过160ms的笔画保持所有权。原生笔API关闭不影响触控导航。

长按调用真实前景吸管及临时工具恢复；导航不进入内容／历史事务。已有原生视图旋转、镜像、限制、滚动条、保存接口继续复用。坐标使用显示器相对物理像素，触点距离沿用窗口坐标单位，不随界面整体倍率放大；原生整数画布边界与浏览器双精度几何的舍入适配必须在运行验证中单独核对。

## 验证记录

- 实际旧版 `canvas-touch-navigation.test.ts`：15项全部通过（4.59秒）。
- 实现阶段架构覆盖659源码／290目标检查通过，来源1090文件覆盖及快照通过。
- 首轮正式Release构建成功（touch-navigation-module-build.log）。扩展后的editor-preferences核心默认值／编码往返／非法值检查实际退出0。
- 首次正式device-tools入口在双指缩放处失败，定位到捕获尚未被公共canvasOwnsPointer识别，修复控制器所有权与公共命中，不放宽缩放断言。复核原LAF输入队列后，将回调改为先OS事件FIFO、后UI FIFO，避免触控越过尚未转为UI消息的笔输入。
- 旧版反馈是数位板栏目内确认／取消行之前的独立output；原生沿用该位置、换行、450ms长按渐显及1600ms普通提示期限，未改为永久状态栏消息。
- 更新后的唯一正式Release构建及原生运行检查待完成；不可据此宣称模块已经验收通过。
- 物理触屏／笔、驱动、多显示器／DPI和长时间使用没有验收。

## 原生接线复核

公共画布捕获命中必须承认触控控制器拥有的捕获；否则第二根手指与长按转吸管会被已有画布处理器拒绝。原生队列使用LAF公开的Callback事件，再转为已有UI CallbackMessage，保持与笔／鼠标输入相同的FIFO。关闭Editor前注销窗口子类过程、清理触控／提示与延迟回调代次。

原生反馈输出复用TabletAssistPanel正文／底部操作区，文本使用10px Fusion、关联间距2px和主题accent左边条；不改用图标或Emoji。普通提示1600ms后消失，holding保持450ms渐显直至手势清理；空输出不占高度。

事件队列适配首轮构建在WindowRef显式引用类型处失败，按LAF base::AddRef保留窗口引用修复；不是通过更换程序路径或重试隐藏失败。接管取消使用现有画布／文本／旋转／选区取消入口，避免全局Escape终止无关脚本；触控绘制和长按取色保留实际修饰键状态。窗口外新触点和其他原生控件的触控继续使用原LAF路由，不因画布已有捕获而认领整个窗口。

后续运行定位并修正夹具文档替换仍保留旧视图几何的问题，明确按当前100×100作品／原生倍率居中，未改变生产坐标或绘制准入。队列用例隔离自动显示数位板栏目以固定视口。反馈离屏绘制通过临时替换现有backLayer、对真实控件发送PaintMessage，保留真实布局／裁切和还原，不访问私有Widget::paint；最初该私有调用与drawSurface漏参数的夹具编译错误已修正。

已查看holding／snap两张520×720真实控件树离屏图，反馈行位于底部按钮上方且不重叠；该图不是隐藏窗口的物理触屏截图。退出异常通过Windows调试事件捕获到invalid map<K,T> key与default指针查询；关闭时新增清理原先位于refreshCursor回调清除之前，调整回调清除后再注销触控，待复核。异常日志保留，不把旧错误文件当成新进程失败信息。

## 最终验证（2026-11-22）

唯一正式Release最终构建退出0：`native/build/touch-navigation-shutdown-fix-build.log`。正式`--device-tools-check`通过Start-Process -Wait -PassThru取得实际退出0；覆盖本模块全部定向场景以及原有右键／笔输入／试笔区，包含真实OS Callback→UI Callback队列、陈旧代次、触点ID顺序、模式／手势／取消／防误触／取色／设置、真实反馈到期和退出。此前退出异常按Editor原有析构约束修正：首先清空refreshCursor回调，再清理触控，不再在指针素材已销毁后请求default素材；修复后进程正常退出。

`--tablet-assist-check`、`--view-rotation-check`、`--key-display-check`三个受影响正式入口实际退出均0。editor-preferences核心默认、持久化和非法值检查退出0，实际legacy触控测试15项通过。来源1090文件／证据快照、架构659源码／290目标、Editor边界和diff检查通过。没有全量回归或新增测试目标。

已查看最终模块的holding／snap两张520×720离屏图；clear图已生成。反馈位置、文字和强调条正常，底部按钮不被覆盖。该证据仅为实际原生控件树离屏绘制，不证明物理触屏驱动投递。未执行物理PT_TOUCH硬件／笔、跨显示器DPI、长时间使用或整窗人工替换验收；保留这些边界，不把模块定向检查称作全软件已迁移完成。
