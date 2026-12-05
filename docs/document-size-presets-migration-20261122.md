# 新建工程尺寸预设模块（2026-11-22）

依据实际 `legacy/src/renderer/src/core/file-preferences.ts` 的默认尺寸／boundedInteger／parseDocumentSizePresets，`components/dialogs/PreferencesDialog.tsx` 的 updateDocumentSize／新增64×64／删除保护／persist，以及 `components/NewDocumentDialog.tsx` 的尺寸按钮与晚到剪贴板保护迁移。

设置页支持动态新增、宽高编辑与删除，至少保留一项；应用时按旧版1..16384边界和四舍五入、顺序去重规则规范化，空／非法存储回退六个实际默认尺寸。输入控件沿用原生表达式提交和边界钳制，存储解析先检查原范围再舍入。复用editor-preferences既有序列化／原子写入，保留旧配置兼容和未来记录。取消不改变已接受值，应用后关闭保留。

新建窗口读取已接受的尺寸列表，替换原固定六按钮；命名工程预设、模式、录制和剪贴板仍使用既有逻辑。任意数量列表采用原生分段按钮和滚动条，默认六项原布局不变；超过三行时约束尺寸选择区高度，可滚动到末项，绘制和命中共用显示器相对物理像素viewport。此为原生窗口必要溢出适配，未引入浏览器或改动尺寸语义。

实际旧版parser通过Node stripTypeScriptTypes执行三组边界／默认／重复输入，证据位于build/document-size-legacy-evidence.json。预期与现有偏好核心测试和正式UI诊断共用案例一致。旧版解析器执行中的Node实验提示不是失败。

现有editor-preferences-tests扩充规范化／坏存储／旧配置／重载；唯一正式程序新增--document-size-presets-check，检查真实设置按钮、动态输入模态路由、删除末项保护、CancelApply、原子存储重载、30项列表滚动、实际新建按钮与晚到剪贴板隔离。状态：本模块实现、正式构建、定向运行及图像核对完成；整体迁移仍INCOMPLETE。

构建修正记录：首轮诊断入口声明位于private区，等待构建终止后移至既有public诊断区；第二轮尺寸viewport局部total与旧颜色模式布局total重名，等待终止后改sizeTotal。保留document-size-presets-build.log与document-size-presets-final-build.log；未并发编辑构建中的源码，也未放宽运行断言。

首次实际模块检查退出1于“Size presets overflow missing scrollbar”。核对既有ui/widget.cpp可见性契约后确认诊断只setDisplay、未将窗口openWindow挂入Manager，isVisible因此对所有子控件返回false。夹具改为打开真实原生窗口后检查，再正常关闭；生产滚动布局及末项可达断言保留。偏好核心检查已退出0，失败证据保留，不以旧error文件代表新运行状态。

图像核对发现新增按钮设置icon后默认只绘制图标；改用已有iconWithCaption及text_button模式承接legacy的加号＋新增尺寸文案，不修改公共按钮绘制器。新建窗口30项列表末页和设置宽高编辑实际控件树离屏图已生成；不将离屏图称为物理桌面／多DPI验收。

## 最终验收

唯一正式Release最终构建退出0（document-size-presets-caption-build.log）。最新实际--document-size-presets-check及--preferences-catalog-check退出均0；动态按钮改动后的原有--new-document-check退出0，模型改动后的editor-preferences-tests退出0。三组实际legacy解析结果与原生核心／正式入口中的边界、默认与去重顺序一致。实际设置和新建窗口离屏图已核对，新增按钮保留加号及文字。

来源1102文件及证据快照、架构667源码／291目标、Editor边界和diff检查通过。物理键鼠、全显示器／DPI和长期替换验收仍保留。无新增测试目标、全量回归、发布、版本或用户数据清理。
