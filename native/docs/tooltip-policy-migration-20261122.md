# 全局悬浮描述设置迁移（2026-11-22）

状态：全局开关与既有原生提示呈现接线已收拢并通过定向验证；完整文案／冗余规则与实机替换验收保留，整体INCOMPLETE。

依据实际`legacy/src/renderer/src/components/Tooltip.tsx`、`tooltip-content.ts`、`file-preferences.ts`和`PreferencesDialog.tsx`。实际旧版全局开关默认true，保存后通知现有提示关闭；title桥采用600ms延迟，pointer离开／焦点离开取消待显示提示。React显式Tooltip与title桥的延迟不同，当前原生已登记提示采用title语义，不声称所有旧版提示文案／冗余判定已逐项迁移。

原生继续使用固定MIT Aseprite TooltipManager的注册、输入过滤、Timer、TipWindow、TextBox生命周期，只在build/generated中生成适配，不修改缓存。共享策略由每个manager登记清理函数；全局关闭会立即停止其计时器、关闭真实提示窗并清除目标，之后新建的下拉菜单／弹窗／扩展manager仍受相同开关约束。停用不删除文案，不影响菜单命令、焦点、作品或历史。恢复启用不复活旧计时器。

首选项开启真实控件与持久化，取消仅放弃草稿，应用在写盘成功后更新策略；启动读取后同步策略。现有PixelTheme此前没有提示背景／TextBox绘制，需补实际原生像素绘制后才可验收。布局采用旧title的280px上限、上下5px锚点间距、8px视口边距；原生10px Fusion和默认2×，6px／2px共享内边距优先于旧网页样式。

现有preferences-catalog正式入口扩展多个真实TooltipManager、600ms计时、关闭已有提示、取消其他待显示提示、后建manager、焦点／离开、快速关开、文案保留、设置取消／应用和作品历史隔离；离屏绘制真实TipWindow/TextBox供图像检查。不创建新测试目标或全量回归。

初步架构662源码／290目标通过；旧版tooltip-content的3项测试通过仅用于确认冗余语义，不能当作原生实现该判定的证据。正式Release与图像检查待完成。

许可核对：实际复用的是`native/.cache/aseprite/src/ui/LICENSE.txt`的MIT UI子模块，生成适配文件保留版权和许可头；不将Aseprite整个仓库源码公开误当作全部模块可复制。

首轮正式Release构建退出0（tooltip-policy-module-build.log）；原生计时用例首次未观察到提示，仍待核对焦点消息清理。字体复核确认上游TextBox默认使用fusion-ascii图集，改由主程序现有PixelFont供给完整中英文字形，尺寸回调与原生绘制使用同一测量规则，按文本／宽度缓存，不重新加载字库或缩小字号。第二次构建被“源码首先编译自己的声明”门禁拒绝，恢复pixel_theme.h首包含后继续构建；没有绕过边界检查。

## 最终验证

唯一正式Release最终构建退出0（tooltip-policy-font-build.log）。实际`--preferences-catalog-check`通过Start-Process -Wait -PassThru取得退出0，包含原有720×600／1280×960全设置目录、真实悬浮描述开关Cancel／Apply、多manager共享开关、600ms真实Timer／TipWindow、显示中立即关闭、其他manager待显示计时取消、停用期间新建manager、恢复启用不复活陈旧悬停、焦点进入／离开、指针离开、快速关开和文案保留，以及作品／历史隔离。首次计时失败源于设置关闭后尚未分派的焦点消息，先分派清空既有消息再开始当前悬停，不改变生产延迟或放宽断言。

editor-preferences核心实际退出0，覆盖默认true、持久化往返与非法值拒绝。受影响的`--key-display-check`和`--device-tools-check`正式进程退出均0。来源1093文件及证据快照、架构662源码／290目标、Editor边界和diff检查通过。

已查看`native/build/Release/tooltip-policy-owned/tooltip.bmp`，实际TipWindow／TextBox中“原生悬浮描述 Native hint”使用完整Fusion字库可读，边框／背景正常，短提示按内容收缩。此图是实际控件离屏绘制，不是物理鼠标或多显示器截图。原生换行使用完整字形前进宽度和12px像素行高，显式原生换行保留；没有宣称浏览器文字排版逐像素一致。

未新增全量回归或独立测试目标，无版本变更／打包／发布／用户数据清理。实际旧版tooltip-content三项测试通过仅确认其重复标签、图标解释和裁切文案的原始规则；全部legacy文案登记、冗余判定、显式React Tooltip与title桥差异仍需后续覆盖，不能把本轮全局开关称作全部提示语义完成。物理鼠标／多DPI／跨显示器与持续使用验收仍保留。
