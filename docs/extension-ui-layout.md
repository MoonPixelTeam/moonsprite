# 扩展管理布局调整（2026-12-08）

用户要求：扩展相关弹窗紧凑、整洁、简约；首选项右侧参考 Aseprite，采用逐行项目和底部启用/禁用按钮。

参考：`.cache/aseprite/data/widgets/options.xml` 的 `section_extensions`；`.cache/aseprite/src/app/commands/cmd_options.cpp` 的分类加载、`onExtensionChange` 和底部按钮状态。只使用已有原生 PixelDialog、PixelButton、PixelScrollBar 和主题颜色。

实现范围：

- 安装确认窗口按内容计算高度，长说明保留滚动，不显示面向开发者的 Runtime 说明。
- 首选项扩展页统一列表：扩展、本地脚本分组，每项一行；不用每项独立卡片及开关。
- 底部提供添加、刷新、启用/禁用、卸载/删除、打开文件夹；无选中项或操作执行中禁用不适用按钮。
- 选中状态按稳定项目 ID 在刷新后保留，卸载后清除；禁用扩展仍留在列表中，可再次选中启用。
- 本地脚本沿用删除确认；扩展附带的脚本不重复作为本地脚本列出。
- 异步安装、文件操作、取消及失败语义继续使用现有队列和存储接口。

校验结果在实际构建与界面检查后补充；来源登记通过不代表图像验收完成。

## 实际检查

- 正式 Release 产物更新成功；源码对应的 extension_preferences.obj、extension_install_dialog.obj 均已更新。
- `--extension-preferences-check` 退出码 0：单行列表、固定底部操作、选中项保持、启用/禁用、取消卸载、本地脚本删除及卸载后清空选择通过。后台列表失败后的已提交状态与销毁不等待任务的检查保留并通过。
- `--extension-install-check` 退出码 0：九种语言、长说明滚动、安装取消、替换保留状态、失败回滚、正常内容高度检查通过。
- 安装窗口的实际截图已核对，明显收紧且不再显示 Runtime 实现说明。列表自动截图捕获到首帧黑屏，不能作为列表图像验收证据；列表本轮已完成几何与交互检查。
- 来源登记和差异空白检查通过。未改变其他首选项类别的布局。

## 后续修正：安装和遮罩

用户最新要求覆盖旧的按钮顺序：安装/替换确认在右下角，取消在左侧；失败状态只保留右侧关闭。每次进入失败状态重算宽高。

正式启动目录的 extensions 是受宿主控制的目录联接。此前直接用 symlink_status 拒绝此路径，导致正常包无法安装。只在宿主安装入口解析真实根目录，包内路径和链接限制不变。

将新建精灵已使用的 115/255 黑色遮罩提取为共享 ModalShade，扩展安装、卸载、设置及原生扩展窗复用。

本次验证：正式 Release 编译通过；--extension-install-check 与 --extension-preferences-check 均退出 0。安装器检查含右侧确认、失败隐藏安装、普通错误/长说明、替换回滚及正式目录联接解析；compact.bmp 已核对确认按钮顺序与背景遮罩。未替用户点击安装/卸载真实扩展。


## 2026-12-08：扩展弹窗的异步模态宿主

社区扩展已正确声明presentation:dialog，背景仍能操作的原因在宿主：NativeJsForm打开FormWindow使用普通openWindow，仅有ModalShade视觉遮罩。修复为FormWindow统一使用Aseprite原生foreground状态。构建期既有UI Window适配器增加async-modal属性：openWindowInForeground先设置foreground并打开，但该属性下不进入同步_runModalWindow；保留原生Manager的hit/capture/focus/z-order和键盘遍历规则，直到实际关闭才清除foreground。未直接改动缓存中的上游UI源码，MIT许可头和原实现保留在生成源。

主编辑器的全局输入过滤器在此模态窗口持有焦点时跳过背景工具、调色盘、快捷吸色等副作用，再由原生Manager分派给前景表单/子菜单。网络、授权轮询、表单回调按原宿主pump继续。普通悬浮栏目/工具浮层不使用该属性，交互不变。

--extension-form-check新增真实Manager输入回归：弹窗外点击、滚轮、Ctrl+Z不进入背景控件；弹窗内文本、按钮及异步回调正常；关闭后背景恢复。


## 2026-12-08：社区简介与短提示布局

简介使用input节点multiline:true/height:48，底层直接复用PixelTextArea和原TextToolDialog的TextAreaResizeGrip。Grip原实现原样移至pixel_text_area.h供两处调用，保持捕获和增量物理坐标规则、32..180逻辑高度及ns-resize指针。宿主拖拽实时移动后续行并调整窗口，不在拖拽中销毁控件；宽度调整/模型刷新复用同一textarea以保持本地撤销、选区与文本。maxLength按Unicode码点限制，原文本工具不设置上限。

短提示/发布结果通过autoContentWidth按字体实际测量正文和按钮组，不用固定256px宽；layoutKey切页时重新按内容收宽收高。发布错误进入独立error页，不再叠加“加载中”；仅实际准备作品期间保留短状态。未打开工程先检查summary。默认作品标题移除最终.moonsprite（不区分大小写），标签分隔支持英文逗号、中文逗号、顿号并保留首次出现的唯一值。

本轮验证：正式Release构建、--extension-form-check退出0，包含真实OS队列鼠标点击/滚轮、Ctrl+Z背景隔离与关闭恢复，多行简介换行、ns-resize、24px底部拖动、宽度重排后控件与本地Undo保留、短提示自然尺寸；既有下拉框/嵌套弹窗及表单回归同时通过。Node社区回归通过。未自动执行真实发布。
