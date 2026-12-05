# 主窗口状态与命名工作区迁移（2026-11-22）

本模块完成主窗口位置、尺寸、最大化状态的持久化／恢复，以及命名工作区中的同一窗口状态。整体迁移仍 INCOMPLETE。

## 实际旧版契约

来源：platform/app-window.ts、components/app/app-window-state.ts、useAppWindowLifecycle.ts、useAppWorkspaceLayout.ts，以及 core/workspace-layout-preferences.ts／storage.ts；全部为 legacy/src/renderer/src 下实际源码。

- readAppWindowLayout 使用外窗口位置和客户区大小，单位均为物理像素。
- loadMainWindowState 要求四个有限数值；尺寸下限640×400、上限32768×32768，maximized仅接受布尔true。非法记录回退默认，不让窗口不可见。
- 普通窗口直接保存；最大化时沿用已有普通位置／尺寸，只改maximized=true；没有普通记录时不从最大化画面编造普通尺寸。
- 移动／缩放使用220ms去抖，退出准备再持久化。存储写入失败非致命，不阻止退出。
- 恢复以屏幕工作区至少80×48物理像素交叠判定可见；不在任何屏幕时居中。工作区加载时若目标与当前均最大化，跳过反复还原／调整／最大化。
- 命名工作区保存mainWindow；默认初始工作区为null。加载先保存该记录再应用；窗口恢复失败不回滚已加载的面板布局。

## 原生承接与必要适配

新增 native_window_state.h/.cpp，使用原有os::Window和Win32几何通知，不改变依赖源码或重建窗口框架。现有WindowSpec(1280,960,1)与720×600客户区最小值保持；实际无记录客户区尺寸沿既有后端／非客户区处理，不将WindowSpec数值直接当作GetClientRect的必然结果。

原生文件为LOCALAPPDATA/MoonSprite/Native/main-window-state-v2.json，保持同五个JSON字段。复用现有进程级原子写入；失败保留旧文件并记录错误。Native数据隔离继续适用，不读取／复制旧浏览器localStorage或用户恢复文件。此文件不加入恢复初始设置的删除／归档清单，沿旧版保留工作区布局的范围。

恢复在窗口显示前完成；初始最大化使用现有laf延迟显示机制，避免先展示空白最大化窗口。客户区大小转换到SetWindowPos外框时保留原非客户区边框。Win32最小化时的零客户区不会覆盖已有正常记录。坐标、显示器工作区和保存值不乘界面缩放倍率。

移动／缩放通过已有主窗口子类通知安排220ms计时器；WM_CLOSE及现有批准关闭回调均补最终保存。自动诊断和二次实例不创建真实主窗口状态服务。服务生命周期移除子类与计时器；Editor所持观察属性在销毁时解除工作区回调。

命名工作区原生布局增加v4的可选窗口记录；v1/v2/v3继续读取且不改变窗口。默认初始布局无窗口记录。既有工作区队列／失败回滚／面板布局／活动工作区身份不另造实现；窗口变化沿原队列触发自动保存。

## 实际验证与限制

最终唯一正式Release构建成功：build/window-state-compatibility-build.log。无新preview、应用版本或发布。

- 最新正式程序窗口专项 `--workspace-check --named-workspace-only --window-state-only` 退出0：实际窗口命名保存／加载、最大化保留普通尺寸、加载普通工作区退出最大化、三个旧格式不改变窗口，以及作品像素／历史／修订隔离。结果在build/Release/named-workspace-test-owned各次owned目录的window-state-passed.txt。
- 最新完整 `--workspace-check --named-workspace-only` 退出0，保留原命名工作区真实对话框、保存／取消、失败回滚、复位、隐藏时间轴和工具栏回归。首轮完整回归因原v1/v2夹具仍按v3字段行数截取失败；仅调整夹具移除新增窗口行的位置，原断言保留。
- 独立LOCALAPPDATA／APPDATA的真实主实例验证：原生默认、移动缩放去抖、最大化后仍保留普通尺寸、重启最大化／还原、未等220ms就关闭时的最终保存、离屏位置居中且尺寸不变、非法记录回退，以及真实文件锁写失败保留字节而仍正常退出。结果build/window-state-process-validation.json。
- 实际旧版 app-window.test.ts 与 workspace-layout-preferences.test.ts 共15项通过，日志build/window-state-legacy-tests.log。这些旧版平台测试使用其既有Tauri mock；上列正式程序检查提供真实Win32运行证据。

进程检查首次把WindowSpec直接等同客户区尺寸的期望已改为读取既有后端实际默认；另一轮离屏夹具被活动命名工作区的有效旧窗口记录覆盖，按旧版工作区恢复语义隔离成独立profile后验证，未改产品行为。

检查曾误用一个不存在的诊断参数，只启动了自建诊断进程；已结束该进程并改用现有workspace-check入口。该次启动不算验收通过。没有关闭用户实例、改变真实系统关联或删除用户数据。

无新增视觉组件，本轮没有新增图像验收。物理多显示器插拔、混合DPI及长期替换验收仍保留，不以当前单机运行或静态检查宣称已完成。

最终静态核对：来源1119文件及旧版快照通过；架构674源码／291目标、Editor边界及diff检查通过。strict因整体已知迁移缺口返回1，allLegacyAligned保持false。
