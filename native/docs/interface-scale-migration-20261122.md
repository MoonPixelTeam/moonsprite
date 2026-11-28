# 整数界面缩放迁移（2026-11-22）

本轮接通现有100%／200%整体界面倍率，默认200%，Fusion Pixel仍为10px逻辑字体。按用户确认的NX-002整数倍率约束，75%／125%／150%不可选择；已有配置中这三个索引回退200%。独立字体字号选项仍不可用，不以缩字体适配布局。此模块完成上述原生链路与定向验证，整体软件迁移仍INCOMPLETE。

## 来源与必要适配

实际依据：legacy/src/renderer/src/platform/ui-scale.ts的applyUiScale／nativeScaleTarget；core/canvas-interface-scale.ts的视口点、尺寸与canvasBackingRatioForInterfaceScale；components/useCanvasViewportGeometry.ts的物理画布坐标和视口保持；components/dialogs/PreferencesDialog.tsx及core/file-preferences.ts的草稿与持久化。旧实现使用浏览器缩放、CSS和设备倍率；原生直接复用共享UiPaintScale、物理坐标输入及原控件布局，不引入WebView／DOM。

界面uiScale改为运行时整数；既有画布100%对应的固定2个物理像素单位单独保留为canvasBackingScale，避免界面变化改动公开zoom、缩放快捷键、扩展视图事件、预览图缩放或view-v1文件语义。适配fit、锚点缩放、重复平铺适应、平板适应和预览的坐标边界。作品字体、像素、历史与工程格式不随之改变。

复用现有ThemeController的启动／草稿预览／Apply／Cancel／重置生命周期，显式--theme不阻断界面倍率。保留原有窗口布局，重新布局既有控件；关闭旧工具浮层和待显示提示。各工程先记录视口中心对应的文档锚点，复用现有pane重排后再求解物理画布原点；旋转支点位于画布中心或视口中心时分别沿既有旋转变换求解。最终原点取整，不二次累加面板位移。现存可移动／缩放原生子窗口沿自身resize布局适配。

## 验证

唯一正式产物native/build/Release/moonsprite-native.exe最终构建退出0，日志interface-scale-center-build.log。既有editor-preferences-tests退出0，验证默认值、100/200编码重载、分数索引规范化与非法值。

实际正式程序--interface-scale-check默认皮肤／显式--theme均退出0：实际设置控件、草稿预览、四边工具栏、分数选项拒绝、Apply、Cancel及Apply后再编辑取消、原存储编解码；画布物理zoom与尺寸、33度旋转／镜像、非活动工程zoom、预览zoom、奇数非零物理原点、公开锚点缩放／fit、两个倍率的真实鼠标落笔／Undo；作品与历史隔离。此smoke不写真实用户偏好，持久化使用原RuntimeSettings编码解码，未把它声称为真实用户目录的跨进程重启验收。

最新实际--preferences-catalog-check、--reset-preferences-check、--view-rotation-check均退出0。设置页检查沿用720×600／1280×960及首选项搜索，重置检查保留真实文件锁回滚等原断言。无新增测试目标或全量回归。

真实legacy的canvas-interface-scale.ts由Node stripTypeScriptTypes直接执行：同一指针在1×时viewport(106,206)×backing2，在2×时viewport(212,412)×backing1，物理点均为(212,412)。原生实际控件树的交换前合成图Release/interface-scale-owned/one.bmp与two.bmp均已查看：1×10px与2×20px呈现，原布局／图标保持，画布物理大小不随控件成倍变化。不是物理桌面截图。

过程证据：最初只按整数视口中心平移的实际检查失败；旋转画布中心误差为0.959物理像素，源于滚动条尺寸变化使真实旋转支点移动半像素。最终按原文档锚点重新求解原点，误差检查采用严格的双轴整数原点取整欧氏上界sqrt(0.5)物理像素，而非不可能普遍满足的连续坐标完全相等。保留具体失败位置与误差信息，未跳过画布检查。中间一次构建因Rect::offset模板不能推导花括号参数失败；最终直接求解原点实现不含该调用。

## 验收边界

上述记录证明本轮实现及限定运行检查；全组合多文档分栏／独立系统窗口、九语言、实机IME、多显示器与125/150%系统DPI、触控／笔硬件、持续使用仍归最终替换验收，不冒充已逐项完成。来源及架构检查另行记录，不代表行为等价。无新图标、发布、版本修改、外部工程或用户数据清理；复用MoonSprite内部许可及既有MIT UI／Skia依赖。
