# 组件库原生迁移（2026-11-22）

## 旧版依据与承接范围

以 `legacy/src/renderer/src/components/ComponentLibrary.tsx` 的实际40条目录、六分类、previewRenderers和各预览回调为依据；入口来自AppMenuBar/useAppInformationDialogs/app-view-shortcuts。菜单与可配置快捷键沿现有原生命令接通。默认选中buttons，搜索按原始及本地化名称、描述、来源和空格连接标签做完整子串匹配，保留JS trim和当前中文Unicode小写语义；筛掉当前选中条目不清空预览，关闭后查询和预览状态不持久化。

构建生成器执行实际目录、本地化函数、笔刷/瓦片/色板夹具及压力回调；执行实际工具定义/本地化拷贝表及cursorLibraryItems，保留35组普通/大号工具、30组指针目录。分组混合模式直接提取原selectGroups的17项，不以三个常用项代替。原素材按SVG字节对应既有原生PNG；缺少的export、roadmapPlanned、roadmapCompleted、tilePaint、timelapse由既有转换脚本转换，原SVG和禁用态一并保留。

40个预览使用软件共享原生按钮、输入、滑块、开关、复选框、下拉菜单、文本区、滚动条、TabletPressButton、NativeColorPicker及ColorEditorPopup。DynamicsChart从既有生产实现提取为BrushDynamicsChart，生产与示例共用。五种取色器共享前景/背景，区分Moon HSV方形与HSL三角；颜色值按钮共享前景并保留独立透明背景色，支持实际弹窗/取色/全局颜色拖动。预览不修改作品、历史或修订。原工具属性示例大小值4保持只读回调语义。

色板空槽与透明颜色分开；32px色卡按31px步长共用黑线。相邻选中范围使用既有paletteSelectionContour，仅画外轮廓；selectionMaterialBounds/drawSelectionBorder/selectionContains保持物理像素绘制和命中一致。扩展控件边界包含外伸素材，透明背景恢复沿原生UI机制；缩略图直接渲染原RGBA夹具，禁用态保留图像。

## 必要原生适配和生命周期

复用PixelDialog/HelpSearchEntry/HelpPane/View，Fusion10px及整数整体缩放。原CSS不同density使用统一原生控件高度；分类用原生下拉框显示原六类及计数，窄窗口上下布局，预览和详情独立滚动。没有HTML/DOM/WebView。图标沿旧素材，未自行绘制替代。

组件库几何复用原生对话框拖动/缩放，保存在Native独立目录component-library-layout-v1.txt，原子写入，非法记录不覆盖、存储失败非致命；加入原有恢复初始设置清单（66项）。Done/标题关闭/Escape/前景窗口外点击均接现有关闭机制；嵌套颜色菜单保留自己的输入处理。Scene析构解除消息过滤、颜色拖动及采样，显式关闭销毁其独立ColorEditorPopup。弹窗必须无普通Widget父节点后由原生Manager打开，不能addChild后调用openWindow。

## 实际验证

唯一正式Release最终构建退出0：`build/component-library-parity-final-build.log`。没有新preview、应用版本、打包或发布。

- 正式程序 `--help-check --component-library-only`：使用独立LOCALAPPDATA/APPDATA分别加载100%和200%偏好，两轮均退出0。40预览构造/交互、六分类、搜索无结果/Unicode trim/大小写、隐藏选中条目保留、实际压力回调四步oracle、数值双向联动、文字含禁用字段联动、实际颜色弹窗前景/背景隔离及作品身份/像素/历史/修订不变通过。每种倍率对色板与缩略图选择范围逐像素比较渲染alpha和命中，覆盖单项、相邻、凹角和分离选择。结果：`build/component-library-scale-validation.json`。
- 正式程序 `--help-check`、`--tool-dynamics-only`、`--preferences-catalog-check`、`--reset-preferences-check` 均退出0；现有editor-preferences-tests通过。结果：`build/component-library-regressions.json`。未运行无关全量测试。
- 查看最终真正交换前合成图：色板、缩略图的1×/2×，以及按钮、工具、压力、取色器、最小窗口。图像位于Release/component-library-test-owned，分别保留profiles/1和profiles/2。
- 首次视觉检查发现外扩子控件未恢复背景而留下彩色残片，已复用透明Widget恢复修正并重拍。新增颜色联动检查发现addChild阻止openWindow，已修正独立窗口所有权。混合模式分组适配曾因vector/map类型不匹配编译失败，已使用原生map接口修正。
- 首轮倍率夹具由Python默认写CRLF而被二进制偏好读取拒绝，实际两次使用默认倍率；该轮不算双倍率通过。改为写原编码器相同LF后重跑，两次退出0并查看实际倍率不同的截图。

来源1125文件及快照、架构678源码/291目标、Editor边界和diff最终核对见迁移总记录。源码核对关闭/几何/过滤生命周期，不声称逐一完成物理鼠标关闭操作。实机输入/IME、多语言、多显示器DPI及持续使用仍属于整体替换验收；allLegacyAligned保持false，strict必须因其余已知缺口失败。


## 实际菜单可达性补核（2026-11-22）

后续菜单模块发现初轮专项直接Commands::invoke绕过了菜单available，因此“入口已接通”不应理解为首页菜单可用已验收。已修正首页组件库状态及信息窗口非取消路径，专项改为validateItem/Click实际菜单；最新正式构建和实际组件库检查退出0，首页打开及工程可用检查、原40预览和作品历史隔离均通过，详见top-menu-integration-migration-20261122.md。此补核取代早期入口证据的过宽解释。
