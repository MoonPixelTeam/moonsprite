# 运行时数字首选项输入迁移（2026-11-27）

实际来源为legacy/src/renderer/src/components/dialogs/PreferencesDialog.tsx的NumberInput及components/NumberInput.tsx的commit：文本是未接受草稿，Enter/blur/表单提交求值；空或非法表达式恢复已接受值，步进从已接受值计算。父级按Math.round取整。file-preferences.ts的存储默认回退不能替代控件提交规则。

本轮将六个现有运行时数字行接入共享PixelEntry的deferredNumeric、numericExpressionFilter、numericSteppers、numericValue和deferredCommit：笔刷轮廓1–8、对齐阈值1–32、直线阶梯1–16、撤销数量1–10000、备份版本1–10、备份期限1–365。Apply在复制runtimePreferenceDraft_之前提交表达式；现有RuntimeSettings.set继续负责取整和存储规范化。没有修改布局、图标素材、默认值或保存格式。

smokePreferences补充六行的未即时提交、表达式/小数取整、除零及空内容恢复、步进、Apply和Cancel检查。这些原生窗口诊断仅编译，按用户要求未启动桌面；不能将源码接线或后台设置模型测试视作真实控件操作验收。动态尺寸/导出比例预设和棋盘格是各自独立输入路径，本记录不宣称它们已通过同样的窗口验收。

正式Release及editor-preferences-tests构建退出0，日志build/runtime-numeric-preferences-build.log；定向CTest editor-preferences 1/1通过（0.03秒，CTest总0.10秒），只证明设置模型原有存储/规范化回归。来源覆盖1277及快照、编辑器边界756和定向diff检查通过。

正式exe SHA256：EBF660BDE0E0A0FA4261CBF612BA469A1064F944726A60F576AA1D37B9386D53。用户作品、设置与恢复目录未操作，整体迁移仍未完成。

## 棋盘格尺寸后续

按PreferencesDialog.tsx的NumberInput min1/max256及父级Math.round，将现有棋盘格尺寸行接入同一延迟表达式/步进/accepted-value回退。Apply显式commitExpression后才写canvas-checkerboard.txt；颜色字段继续走原有颜色路径。smokeCheckerboardPreferences补充未即时提交、表达式32、除零/空恢复、步进33、Cancel和Apply表达式300夹到256；窗口诊断仅编译，未启动桌面。

正式Release构建退出0，日志build/checker-number-input-build.log；来源覆盖1277及证据快照、编辑器边界756和定向diff通过。正式exe SHA256：785707E786A10F06E5A529807C4E7AB4F837371275A69354BD2AF118EE6F2E4B。没有重复无生产变化的设置模型测试。

本轮还核对尺寸/倍率预设：旧版onValueChange保留小数草稿，持久化parseDocumentSizePresets/parseExportScalePresets才取整去重；原生目前使用整数vector并在读输入时取整。该差异需完整承接草稿状态，尚未实现；不能把本轮六项整数设置及棋盘格修正扩称为所有首选项数字输入完成。桌面仍停止，整体迁移未完成。

## 尺寸与导出倍率预设草稿

按实际PreferencesDialog.updateDocumentSize/导出比例onValueChange及persist，新增编辑器所属double草稿，持久RuntimeSettings整数记录不变。NumberInput对应的共享PixelEntry接受表达式、夹值、步进和无效/空回退；小数及重复行在增删时保留，Apply才复用normalizeDocumentSizes/normalizeExportScales取整去重。打开、重置和成功Apply从持久设置重建草稿；布局/删除保护使用草稿行数，不再错误使用旧持久行数。

smokeCustomExportScales补充小数表达式、无效回退、按已接受小数步进、增删不提前取整，尺寸两轴小数及空回退；保留原Apply去重/夹值/持久化/导出接线检查。窗口诊断仅编译，没有运行桌面。后台editor-preferences 1/1通过（0.03秒，总0.11秒），证明原有规范化和持久模型回归，不证明实际控件交互。

正式Release及editor-preferences-tests构建退出0，日志build/preset-fractional-draft-build.log。来源覆盖1277及证据快照、编辑器边界756及定向diff通过。正式exe SHA256：BAAADAFA2AB0728D6784CAB8774CCE9EF8D2C5E4A8303EF603848E257251D6F1。此实现替代上一节的小数草稿源码待办；实际窗口/输入验收仍开放，整体迁移未完成。

## 栏目切换的数字提交顺序

原生动态预设在离开栏目时setEnabled(false)，而PixelEntry.commitExpression拒绝禁用控件；排队的focus-leave到达后可能无法提交先前聚焦的输入。首选项导航现在在改变栏目及布局之前提交当前聚焦的deferredNumeric控件，继续复用现有表达式和已接受值回退，不提交其它未聚焦草稿。来源为NumberInput.tsx的onBlur commit及PreferencesDialog.tsx的栏目导航。

smokeCustomExportScales增加16+0.75尺寸草稿切换栏目后保留16.75的检查，仅编译未运行。正式Release构建退出0，日志build/preference-page-numeric-commit-build.log；来源覆盖1277及证据快照、编辑器边界756和定向diff通过。正式exe SHA256：4B11DDC481880572A8EBDAD58A12F7D975434EAA6110CDCAF10E43B27038C708。桌面仍停止，实际事件时序验收未运行，整体迁移未完成。

## 实际旧数字控件测试基线复核

在legacy目录执行node node_modules/vitest/vitest.mjs run src/renderer/src/components/NumberInput.test.tsx，实际旧版测试文件1/1、用例6/6通过，耗时4.75秒。此为旧组件基线验证，未修改legacy源码，没有启动桌面程序。它不执行原生PixelEntry或Editor，不能替代原生窗口诊断、栏目焦点时序、IME或视觉验收。本轮无生产变化，不重复构建或运行已通过的原生设置模型测试。

## Apply仅接纳已接受的数字状态

Apply先调用数字控件deferredCommit，再捕获runtimePreferenceDraft_。此前后续通用文本循环仍把数字原始文本重新送给RuntimeSettings.set；禁用控件拒绝commitExpression后，残留非法草稿会阻止保存，合法草稿可能绕过禁用状态落盘。现数字行跳过第二次原始文本读取，以已接受状态为准，符合旧PreferencesDialog.persist消费controlled preferences的方式。文字/颜色路径不变。

smokePreferences补充禁用撤销数量字段带2+草稿时Apply成功且保留原已接受数量的回归，窗口诊断仅编译。正式Release构建退出0，日志build/accepted-numeric-apply-build.log；来源覆盖1277/快照、编辑器边界756及定向diff通过。正式exe SHA256：4079532AE5E8564CA8D462822D4770304BDE39B3A9AB17B0E12728DFEBC94A1C。桌面仍停止，整体未完成。

## 保存失败前预设规范化候选核对

实际PreferencesDialog.tsx::persist先parseDocumentSizePresets/parseExportScalePresets并setPreferences，再调用saveEditorPreferences。file-preferences.ts逐项调用writeStoredString但不接纳返回值；storage.ts::writeStoredString捕获存储错误并返回false。因此“写入失败前预设草稿已取整去重”符合实际旧版顺序，不能仅凭失败保护直觉新增保留小数行为。本轮排除此候选，不改生产代码、不重复构建或绿色测试。原生既有错误提示与多文件写入边界不由此证明等价，窗口验收仍未运行。

## 首选项条件显示迁移

实际legacy PreferencesDialog.tsx按受控设置条件挂载相关字段。原生此前部分条件只禁用、部分始终显示。现共享conditionalRowVisible用于目录高度、文字绘制和实际控件显隐，统一承接：按键显示详情、非像素十字指针颜色/自定义色、full-edge笔刷详情、滚轮缩放模式、移动闪烁时长、对齐阈值、渐变线颜色、放大镜尺寸、撤销数量、固定保存/导出目录及启用备份后的参数。放大镜样式/畸变和恢复保留天数保持旧版独立显示规则。隐藏只影响入口呈现，已存设置不删除。

现有editor-preferences-tests增加依赖设置切换的纯模型检查。正式Release及测试构建退出0，日志build/conditional-preferences-build.log；editor-preferences 1/1通过0.04秒（总0.11秒）。来源覆盖1277及证据快照、编辑器边界756和定向diff通过。正式exe SHA256：5D5A95D3E6FEED8F04878B9DB6FC715BE0CC9409789BF7B5AAF50877C882C3D8。

实际窗口布局、切换焦点及视觉验收未运行，桌面操作仍停止；模型检查不能替代这些验收，整体迁移未完成。

## 条件隐藏数字字段的Apply接纳

条件隐藏的原生控件仍保留实例及文本，Apply此前会遍历全部运行时数字行；旧PreferencesDialog条件未挂载的NumberInput不会在persist时发布草稿。现Apply提交数字前检查同一conditionalRowVisible，仅保存该字段已接受的设置，不因保留的隐藏文本产生新值。

smokePreferences增加full模式下隐藏brushEdgeThickness仍含7文本时，Apply保留已接受轮廓值的检查。窗口诊断仅编译；没有运行桌面。正式Release构建退出0，日志build/conditional-numeric-apply-build.log；来源覆盖1277及快照、编辑器边界756、定向diff通过。正式exe SHA256：5C2FA2E0B1428F8F5CDB19B5B66737E17E2D780FC9502CB007062DA2576181A8。实际控件焦点/显隐/Apply交互仍待验收，整体迁移未完成。

## 条件隐藏后的延迟失焦

运行时数字字段现复用PixelEntry已有numericMounted检查：仅在首选项仍打开且conditionalRowVisible成立时接纳排队的失焦提交；条件取消后恢复已接受值。此前Apply门禁无法覆盖延迟FocusLeave，本修正补齐同一状态路径。来源仍为实际PreferencesDialog.tsx条件挂载与NumberInput.tsx受控草稿。

smokePreferences新增隐藏轮廓尺寸字段的FocusLeave消息检查，验证原已接受值及文本恢复。窗口诊断仅编译，未运行桌面。正式Release构建退出0，日志build/conditional-numeric-blur-build.log；来源覆盖1277及快照、编辑器边界756与定向diff检查通过。正式exe SHA256：178FAED2E823B6D6DA53B77AB85E7B22CDB3778AABD5A68690B3A9CEEFD04AEA。整体迁移未完成。

## 目录首选项入口

按实际legacy PreferencesDialog.tsx的三个目录FormField，保存/导出/备份路径框设为只读，路径草稿由已有选择目录和恢复默认入口更新。自定义路径为空时恢复默认按钮禁用。Apply跳过只读显示文本，接纳已有目录草稿，避免显示内容反写配置。保留现有布局和素材。

smokePreferences新增三路径只读、默认路径恢复禁用、自定义路径恢复可用及恢复清空草稿检查。窗口诊断仅编译，按用户要求未启动桌面或文件夹选择器。正式Release构建退出0，日志build/directory-preferences-build.log；来源覆盖1277及证据快照、编辑器边界756和定向diff通过。正式exe SHA256：FF7801177F9430146FFC3773119DB4E00D856A61837B0685516D1C77F93495CC。实际目录选择/取消、布局和提示仍待桌面验收；整体迁移未完成。

## 数字诊断父选项前置条件修正

条件显示接入后，smokePreferences原六项数字Apply诊断仅setEnabled(true)，不能满足实际旧版FormField条件。现测试先设置full-edge笔刷预览、智能对齐、历史限制和备份父选项，再同步控件并断言conditionalRowVisible，随后执行原表达式/回退/步进/Apply/Cancel检查。生产行为不变，不通过绕开条件显示让测试成功。

正式程序构建退出0，日志build/preferences-diagnostic-parents-build.log；来源覆盖1277及快照、编辑器边界756和定向diff通过。正式exe SHA256：2696B63F966848BA06E8D257B82983B61B108ED74840B5F9ED39B2D5935C1957。窗口诊断仅编译，按用户要求未运行桌面；不能将编译通过声称为控件验收通过。整体迁移未完成。

## 条件隐藏设置的持久化保留

按实际PreferencesDialog.tsx::update仅更新父字段、file-preferences.ts继续保存子字段的规则，新增七组模型回归：笔刷轮廓、历史数量、备份版本、Unicode备份目录、滚轮缩放模式、导出目录和按键停留时间。逐组开启→设置子值→关闭隐藏→encode/decode→重新开启，检查原值保留。不是对实现逐行复刻；覆盖了显隐与持久化之间的跨状态契约。

editor-preferences-tests构建退出0，日志build/conditional-value-persistence-build.log；完整editor-preferences通过0.03秒（CTest总0.10秒）。来源覆盖1277及证据快照、定向diff通过。仅测试及证据变更，无生产改动或正式程序重建；未启动桌面。控件实际显隐、焦点、IME验收仍开放，整体迁移未完成。

## 默认目录呈现与选择器初始位置

依据实际PreferencesDialog.tsx的defaultDirectories和choosePreferenceDirectory，以及platform_dialogs.rs::default_file_directories/choose_directory，原生只读路径框在自定义值为空时显示既有原生默认位置：gallery、exports、数据目录project-backups。使用placeholder保留空自定义值的存储与恢复按钮语义，Apply不反写显示路径。

文件夹选择器复用editor_home_sections.cpp已有BFFM_INITIALIZED/SETSELECTION接线；从自定义目录或保存/导出默认目录定位，目录不存在时仅回退到存在的直接父目录，与旧choose_directory一致。默认备份未自定义时不强设初始位置。没有创建目录或执行用户文件操作。

正式Release构建退出0，日志build/directory-default-presentation-build.log；来源覆盖1277及证据快照、编辑器边界756和定向diff通过。正式exe SHA256：E08BD20401FB2E1E0C8E4A096CC3A63E83BBF698310A5A442ED863B2C05DC2DB。未启动桌面，默认路径视觉和选择器定位/取消仍待实机验收；整体迁移未完成。

## 默认目录可选择文本修正

前节placeholder方案只能画出默认路径，无法按实际旧TextInput value选中复制。现默认目录作为只读实际文本呈现，自定义配置仍为空；移除只读字段Change/blur写回，Apply继续跳过只读字段。因此选中、复制和失焦不把默认显示值误存成自定义目录。

smokePreferences增加默认目录非空、完整选中、无blur写回以及Apply后自定义记录仍为空的检查，窗口诊断仅编译。正式Release构建退出0，日志build/selectable-default-directory-build.log；来源覆盖1277及证据快照、编辑器边界756和定向diff通过。正式exe SHA256：3ADA6887985378D413D002F328899159D774226FBCC4D14F1625A9900A046365。没有启动桌面或访问系统剪贴板；实际复制/窗口验收仍开放，整体迁移未完成。本节替代前节使用placeholder的实现说明。

## 条件隐藏颜色字段的提交保护

按实际 PreferencesDialog.tsx 对指针自定义色、选区自定义色和渐变线颜色的条件挂载，以及 ColorValueControl.tsx 的受控颜色更新，原生保留实例在条件隐藏后不再通过 Change、延迟 blur 或 Apply 发布残留文本。延迟回调恢复已接受颜色；隐藏前已接受的 RGBA 仍保留。没有改变颜色解析范围或新增界面入口。

smokePreferences 补充三组显示接受 RGBA → 隐藏 → 无效文本失焦恢复 → 合法残留文本 Apply 不覆盖的诊断。窗口诊断仅编译，未运行。正式 Release 构建退出0，日志 build/conditional-color-submission-build.log；来源覆盖1277及快照、编辑器边界756和定向 diff 检查通过。正式 exe SHA256：8048DB29FF3AB44B2E62856A17B7E56104C45735BAD6258A0066D0D48B37D920。未启动桌面或访问剪贴板；实际交互和视觉验收仍开放，整体迁移未完成。

## 无效颜色草稿的接受边界

对照实际 ColorValueControl.tsx::commitHex，无效 HEX 失焦恢复已接受颜色，不把无效草稿传给持久化。原生 runtime 颜色字段现于 blur/Enter 验证并恢复；Apply 在捕获设置前提交可挂载颜色字段，随后跳过颜色原始文本二次读取。隐藏字段沿用上一节保护。已有三组窗口诊断新增可见无效草稿失焦恢复及 Apply 不阻断断言；仅编译，未执行窗口诊断。本轮未声称完成完整颜色选择器入口迁移。

正式 Release 构建退出0，日志 build/color-invalid-draft-build.log；来源覆盖1277及证据快照、编辑器边界756与定向 diff 通过。正式 exe SHA256：6AD90F1526896064D0E7EFBB40C08BD22487C472B1DA930B11767144D30EC739。没有启动桌面；完整首选项交互/视觉验收及全软件迁移仍未完成。

## HEX 文本接受时机与透明度

实际 ColorValueControl 的 HEX onChange 仅更新文本；blur/Enter 调用 commitHex，parseRgbaHex 使用 workingColor.a 作为六位输入的透明度。原生 runtime 首选项 HEX 现同样不在 Change 发布，blur/Enter/Apply 复用现有 pickerParseRgbaHex/colorValueHex，承接前后空白、可选井号、大小写规范化和透明度回退。无效/隐藏草稿继续恢复已接受值。此节替代先前“Change 接受合法颜色”的临时接线；未声称完整颜色选择器入口已迁移。

现有三字段 smoke 序列新增输入不发布、失焦接受RGBA、无井号带空白六位输入保留alpha和Enter提交断言。窗口诊断仅编译，未运行。正式 Release 构建退出0，日志 build/preference-hex-acceptance-build.log；来源覆盖1277及快照、编辑器边界756和定向diff通过。正式exe SHA256：2DD4216D777B23C27D2BEA70C6B86EA6FB095C34CBE6FFDB662B3625D514A558。桌面仍停止，实际交互验收及整体迁移未完成。

## 棋盘格 HEX 草稿接纳

实际 PreferencesDialog.tsx 的 checkerLight/checkerDark 设置强制 a=255；ColorValueControl.tsx 的 HEX 输入只在 blur/Enter 接纳。原生两字段现保留文本草稿，blur/Enter/Apply 复用 pickerParseRgbaHex，接受可选井号和空白，颜色强制不透明；无效或首选项关闭后的延迟失焦恢复已接受值。数字尺寸路径不变。

现有 smokeCheckerboardPreferences 增加浅/深两字段输入不发布、八位 HEX 接受后 alpha255、无效输入 Enter 恢复断言。窗口诊断仅编译，未执行。正式 Release 构建退出0，日志 build/checker-hex-acceptance-build.log；来源覆盖1277及快照、编辑器边界756和定向diff通过。正式exe SHA256：C37ABE6CF3797F9454DE713A9135BCE41EEB37A83C7C44A527C1735073C1DD3D。桌面仍停止；首选项完整颜色选择器入口、实际交互/视觉验收及整体迁移未完成。

## 首选项原生颜色编辑入口

实际 PreferencesDialog.tsx 的颜色字段使用 ColorValueControl，原生此前仅 HEX 文本框。现目录中的颜色行（独立图层颜色预设除外）增加既有 PixelButton 色块，打开既有 ColorEditorPopup；复用颜色模式、颜色通道、HEX 和已有全局色板提供器。保留现有 HEX 字段和已接受值回调，棋盘格继续强制不透明。按钮间距2px，随内容视口裁切、搜索淡化、启用状态同步，modalControl 接纳该入口。不新增图标或重画素材。

栏目切换、条件隐藏及首选项取消关闭弹窗并抑制失效回调；Apply 在捕获设置前关闭并接纳弹窗已提交变化。回调以 weak_ptr 避免 popup 与状态的循环持有。正式 Release 两次构建均退出0，最终日志 build/preference-color-entry-final-build.log；来源覆盖1277及证据快照、编辑器边界756和定向diff通过。正式exe SHA256：64C94E94C079732E19408E3EF20E56980D538B6244F736A9122510EB1B2D87B7。

本轮没有运行窗口诊断或桌面操作；新入口的实际点击、驻留窗口、焦点、布局以及条件隐藏时序尚未验收。新入口未接画布吸色回调，旧 ColorValueControl 的完整入口呈现及吸色能力仍为明确缺口，不能称颜色控件或首选项整模块已完成。整体迁移未完成。

## 颜色弹窗关闭重入保护

将 PreferenceColorEditor 的关闭重入门禁与变更抑制分开。Apply 允许关闭回调接纳颜色时仍保持 closing=true；取消或条件卸载通过 suppressChanges 拒绝回写。关闭抛出异常时恢复两项状态，避免之后无法关闭。依据仍为实际 ColorValueControl::commitHex 及 PreferencesDialog 受控持久化，未新增产品语义。

正式 Release 构建退出0，日志 build/preference-color-close-guard-build.log；来源覆盖1277及快照、编辑器边界756、定向diff通过。正式exe SHA256：9687B8CEB1614D68D09D8306083E8EA619C76A0A170E1FE52DEF0FC015459A6B。没有运行桌面；本轮未接入画布吸色，前述吸色和实际窗口验收缺口继续开放，整体迁移未完成。

## 首选项颜色弹窗画布吸色接线

按实际 ColorValueControl.tsx::beginSampling/finishSampling 与 sampledColorHandlerRef，首选项颜色弹窗接入已有 setColorEditorSampling/processColorEditorCanvasSampling 链，复用替色弹窗的模态区域排除、已捕获拖动、跨画布路由、放大镜及工具恢复。无文档、首页或首选项已关闭时拒绝开始；弱状态回调避免失效所有者。关闭沿用 finishSampling 清理。不新增采样算法。

正式 Release 构建退出0，日志 build/preference-color-sampling-build.log；来源覆盖1277及快照、编辑器边界756和定向diff通过。正式exe SHA256：0D3B5A9E156A2992EE35AF6902E1C1EBE0FFF6BF1598E22AD3C8F268FCE89B7B。此为源码接线与构建证据，没有运行桌面或新增运行测试；首选项内真实点击/捕获/采样/工具恢复、关闭与多DPI仍待验收。前节“未接入画布吸色回调”的源码缺口由此替代，不据此声明完整颜色控件或整体迁移完成。

## 颜色控件受控值同步

实际 ColorValueControl.tsx 的颜色通道依赖 effect 在外部颜色变化时更新 HEX、workingColor 和 confirmedColor。首选项目录同步现同时更新色块及可见 ColorEditorPopup，复用 receiveColor，不发出颜色回调、不改变弹窗几何。主题选择、棋盘格/网格恢复已有 syncPreferenceCatalog 调用，故其新值也进入打开的弹窗，避免弹窗继续保留旧工作颜色。

正式 Release 构建退出0，日志 build/preference-color-controlled-sync-build.log；来源覆盖1277及快照、编辑器边界756、定向diff通过。正式exe SHA256：DECCE2B9EC66899D5A9ADEA10A0C7949DE23DC4D0A8D115B2796B520E139108D。本轮没有执行窗口或交互测试，恢复默认/主题切换/重新打开的实际窗口验收仍开放；整体迁移未完成。

## 已接受颜色统一回传

手动 HEX 接受及棋盘格 alpha255 归一化后，现通过同一 syncPreferenceColorEntry 更新色块和打开的颜色弹窗。目录外部更新也复用该入口；弹窗关闭期间不再同步其内部控件。依据实际 ColorValueControl.tsx 的受控颜色 effect、commitHex 及 PreferencesDialog.tsx 的棋盘格透明度约束。不改变颜色解析或持久化格式。

正式 Release 构建退出0，日志 build/preference-color-accepted-sync-build.log；来源覆盖1277及快照、编辑器边界756和定向diff通过。正式exe SHA256：B24C7FD055DC963E3CBCE66FB5C44305B1E2BD30F2832C81D2E3233C0703B383。本轮未执行桌面或窗口诊断；颜色输入/弹窗同步的真实交互、视觉与整体迁移仍未验收完成。


## 颜色与采样后台契约验证

执行现有 color-value-ui、color-editor-live-contract、canvas-color-sampling、canvas-color-sampling-contract 及其两个旧版 oracle 夹具，6/6 通过，CTest 总耗时0.76秒，日志 build/preference-color-background-contracts.log。已读取测试和生成脚本：颜色检查覆盖显示HEX/对比度、实际旧色板顺序/重复及相等判断、parseRgbaHex；采样检查执行实际旧路由对照，包括透明颜色、指针身份、源/目标移除及游标清理。

这些后台测试不实例化 Editor 或 ColorEditorPopup，不能证明本轮新增首选项按钮、受控颜色同步、模态排除、焦点及关闭回调的实际接线正确。无生产源码变更，不重复正式构建；桌面保持停止，窗口交互验收及整体迁移未完成。

## 色块点击关闭与拖动取色

对照实际 ColorValueControl.tsx::toggleEditor，重复点击首选项色块关闭弹窗时改为发布有效 HEX；取消首选项或条件卸载仍抑制回调。对照 beginTriggerDrag/continueTriggerDrag/endTriggerDrag，为目录中的实际颜色入口绑定既有 bindGlobalColorDrag；采样结果通过现有接受回调，保留棋盘格不透明约束及弹窗同步。弱状态及首选项/条件检查拒绝迟到采样，无新采样算法或图标。

正式 Release 构建退出0，日志 build/preference-color-trigger-gestures-build.log；来源覆盖1277及快照、编辑器边界756、定向diff通过。global-color-sampling、旧版oracle及contract 3/3通过，CTest总0.49秒（build/preference-color-trigger-gestures-contract.log）；该测试验证共享采样状态机，不实例化新增首选项入口。正式exe SHA256：C77A9E349957283EFE8113B339F2D10DF4A7BD0E73BDDC8B88CE3E7BB16168CA。未启动桌面，真实点击/拖动/取消/焦点/视觉仍待验收，整体迁移未完成。

## 图层颜色预设弹窗归属与收尾

对照实际 PreferencesDialog.tsx 索引颜色行、updateLayerColorPreset 和 ColorValueControl 的受控颜色/采样/卸载处理，为原生共享图层预设弹窗登记活动行索引。删除前使旧回调失效；离开预设栏目、取消首选项时关闭并抑制回写；Apply 前关闭接纳有效输入，同一色块再次点击关闭。预设颜色归一化为不透明后同步打开的弹窗，复用现有画布采样与模态区域排除。

正式 Release 构建退出0，日志 build/layer-preset-editor-ownership-build.log；来源覆盖1277及快照、编辑器边界756和定向diff通过。正式exe SHA256：03FDA6B814C0CDB1AAF8540740A0AFA7069F59D2BD40275CEE8ED984EEE1AFB1。本轮未执行窗口诊断或桌面操作，删除/切换/采样/Apply/Cancel 的实际交互仍未验收；编译通过不代表上述运行序列通过，整体迁移未完成。

## 预设弹窗自然关闭清理

共享颜色弹窗现以弱预设状态观察 Close，既有内部 HEX 提交及采样清理后清除活动预设索引。每个弹窗实例只连接一次，补齐标题关闭/Escape/外部失焦关闭的归属退役，不改变此前显式Apply/Cancel路径。依据实际 ColorValueControl 的关闭setOpen(false)/finishSampling语义。

正式 Release 构建退出0，日志 build/layer-preset-natural-close-build.log；来源覆盖1277及快照、编辑器边界756和定向diff通过。正式exe SHA256：51A1CA16E94F8D0961AA3053D46BE8F1B1412D4094542CE859A95A993F61CCBF。未执行窗口诊断或桌面验收，整体迁移未完成。


## 预设弹窗生命周期回归诊断补齐

现有 smokeLayerColorPresets 增加实际编辑器序列：透明输入后预设及弹窗同步为不透明色、打开第二行时删除第一行、关闭后的迟到采样不修改移动后的行、重复点击关闭、离开/返回栏目及取消首选项保留已接受配置。依据实际旧版索引颜色行、受控颜色和卸载行为。

正式 Release 构建退出0，日志 build/preset-popup-lifecycle-diagnostic-build.log；来源覆盖1277及快照、编辑器边界756和定向diff通过。正式exe SHA256：DAF2C3E3A0BD6ABAD12286761ADC00C2705DD242183B7C55E22CECDF0B73E149。新增窗口诊断仅编译，未执行；桌面操作保持停止，不能声称上述交互序列通过，整体迁移未完成。


## 颜色弹窗退役先于取消预览恢复（2026-11-27）

首选项结束时先以既有抑制回写方式关闭所有行颜色弹窗、结束采样，再执行endRuntimeThemeDraft恢复已接受预览。源码确认finishSampling会同步调用Editor::setColorEditorSampling并refresh/layout，因此该顺序让关闭期的刷新发生在完整草稿状态内，避免已恢复基线后仍存在活动颜色弹窗。Apply失败仍提前返回；成功Apply继续使用重设后的已接受基线。未改变布局或增加新控件。

正式Release构建退出0（build/preferences-popup-close-order-build.log），正式exe SHA256：689476422F6ED0DD73CE4F963E6AF4850EACEFC794E9DCA26F75406D807BD533。新增关闭顺序尚未执行窗口诊断，桌面保持停止；本修正不构成真实取消/采样交互验收，也不关闭整体迁移。


## 棋盘格与网格编辑实时预览（2026-11-27）

对照旧PreferencesDialog的preferences预览effect，补齐单独编辑棋盘格尺寸/颜色和网格颜色后的实时发布。棋盘格接受值同步现有checkerboard_与预览面板；网格接受值同步画布现有运行时颜色读取路径，并使画面失效。沿用ThemeController已有取消回滚和Apply重设基线，不修改作品或新增磁盘写入。

正式Release构建退出0（build/preference-visual-live-preview-build.log），正式exe SHA256：6EF5C4DBC140D061114E3A87DDB7447104846EE8728643FBF1315F1FC834F3E8。编辑器边界756及定向diff通过；来源检查记录于build/preference-visual-live-preview-provenance.log。未运行窗口诊断或桌面，实际预览/Cancel/Apply交互仍未验收，整体迁移未完成。


## 棋盘格关闭后回调保护与预览诊断同步（2026-11-27）

棋盘格接受回调在非首选项状态直接返回；数字尺寸接入现有numericMounted生命周期守卫，避免关闭后的排队失焦或迟到回调修改草稿。已有smokeCheckerboardPreferences原“应用前不得预览”断言与旧版实时预览要求冲突，现修正为接受值同步画布/预览面板，保留Cancel恢复检查，并增加关闭后直接deferredCommit/Change不改草稿和画面的断言。

正式Release构建退出0（build/checker-preview-retirement-build.log），正式exe SHA256：D305ADBECB59E1DA247A67BBBD03EEE7FE939E6338BC95C759F9C24AF0DACBA2。窗口诊断仅编译，未运行；桌面保持停止。来源与边界检查记录于build/checker-preview-retirement-provenance.log及本轮输出，定向diff通过。整体迁移未完成。


## 非法HEX诊断与旧版恢复语义同步（2026-11-27）

首选项目录诊断原要求非法颜色阻止Apply，与旧ColorValueControl::commitHex恢复当前有效色的行为冲突；原输入bad本身也是有效三位HEX。现用明确非法的#invalid，检查Apply接受恢复后的原色，输入与已接受设置一致。仅修改诊断，不改生产行为。

正式Release构建退出0（build/preferences-invalid-hex-diagnostic-build.log），正式exe SHA256：FF0B564CF716AAB8926100AFE584C0ECD4D10362D6734698517911F3ACD7C57A。编辑器边界756及定向diff通过；来源检查见build/preferences-invalid-hex-diagnostic-provenance.log。窗口诊断仅编译未执行，桌面仍停止，整体迁移未完成。

## 全目录运行时颜色预览与取消恢复（2026-11-27）

对照实际旧 PreferencesDialog.tsx:242-248 的首选项预览 effect，目录中的运行时 Color 字段接受有效输入后统一发布到既有画布消费者，不再仅发布两项网格颜色。颜色弹窗与拖动取色复用同一 entry blur 接受路径。ThemeController::begin 对这些颜色键保存可选原始记录，Cancel 精确恢复原值或原先缺省状态；沿用 Apply 重设基线，棋盘格、洋葱皮和对称颜色原快照继续保留。不新增控件、布局、文件格式或磁盘写入。

正式 Release 构建退出0（build/preference-all-color-preview-build.log），正式exe SHA256：85D279B3124BAEE0C05EA1E57BB853198B30CD6A347A03C0E3616777AFC52032。来源覆盖1277及证据快照、编辑器边界756、定向diff检查通过。源码核对弹窗和拖动路径均调用同一接受入口；未新增镜像实现测试，未运行桌面或窗口诊断。依赖颜色模式的下拉选择尚不能据此声称完整实时预览；实际窗口中的预览/Apply/Cancel仍未验收，整体迁移未完成。

## 颜色模式与渐变线开关预览（2026-11-27）

对照实际旧PreferencesDialog.tsx:571-582及635-636和既有preferences预览effect，光标颜色模式、选区预览颜色模式及渐变线显示开关现接受草稿后同步既有运行时画布读取路径。取消快照包含这三项的可选原始记录，Apply继续重设基线，条件颜色行沿用原布局与显示判断。本节补齐上一节明确保留的这三项依赖，不能外推为所有首选项均已实时预览。

正式Release构建退出0（build/preference-color-modes-preview-build.log），正式exe SHA256：7109DC773D48BE4C1FDB2CF0183CF926A208E74116C38713091F3846366E133C。来源覆盖1277及证据快照、编辑器边界756、定向diff检查通过。未运行桌面、窗口诊断或新增镜像实现测试；真实模式切换、Apply/Cancel交互仍未验收，整体迁移未完成。

## 颜色模式切换后的画布刷新（2026-11-27）

源码复核发现，三项颜色模式/渐变线开关虽已同步运行时值，但公共change尾部仅使对话框矩形失效。现发布这三项后沿用Editor::invalidate刷新包含画布的编辑器，承接旧preferences-changed后的即时重绘；不改变原有取消快照、Apply基线、布局或持久化。对应来源继续为本文件上节及legacy-provenance.json中的colorModePreview20261127。

正式Release构建退出0（build/preference-color-modes-repaint-build.log），正式exe SHA256：6E3868B0DA5ADFE5E6D0FBE32A88D5F7887D1B9AD0F96C809CAB2B564EF1C67B。来源覆盖1277及证据快照、编辑器边界756、定向diff通过。未运行桌面或窗口诊断，不能将源码刷新接线视为真实呈现验收；整体迁移未完成。

## 预览期间独立保存入口源码核对（2026-11-27）

本次只读核对实际写入editor-preferences.txt的入口：ThemeController::persistIndependentColors在Preferences期间直接返回；网格/智能对齐和辅助线菜单绑定要求Pending::None；首选项打开禁用菜单并在普通快捷键分派前拦截pending状态；首页语言链接按usable（Pending::None）禁用；快捷栏sync也在pending期间禁用交互，非活动工程栏changed回调额外检查Pending::None。editor_home_sections.cpp中直接encode写入位于smokeHomeSections诊断，不是独立生产写入入口。

保留边界：活动快捷栏changed回调和saveQuickCommands本身没有pending守卫，Control在失去捕获/焦点时可发changed；本次源码不足以证明首选项打开与旧拖动收尾的实际排队顺序安全。此项作为具体待核对路径，不能据此声称预览绝不意外持久化，也不凭潜在风险改写既有拖动提交语义。未修改生产代码、未重建、未运行窗口，当前正式exe哈希仍为上一节6E3868B0DA5ADFE5E6D0FBE32A88D5F7887D1B9AD0F96C809CAB2B564EF1C67B。整体迁移未完成。

## 快捷栏迟到保存的旧版语义确认（2026-11-27）

继续读取实际旧QuickCommandBar.tsx:187-199、290-295与file-preferences.ts:1333-1335：失去捕获调用finishMoving并提交位置；onBarChange调用无storage参数的loadEditorPreferences，再调用saveEditorPreferences；loadEditorPreferences在previewPreferences存在时返回该预览的深拷贝。因此旧版此路径确实可能使用首选项预览值保存，不能仅因原生活动栏回调没有pending守卫就判为迁移缺陷，也不能直接添加守卫丢弃拖动位置。此前提出添加模态守卫的方案未实施，本节明确撤回该修复判断。

原生实际回调排队顺序仍需窗口验收；本次只确认旧版源码语义，不声明已复现或验证原生事件交错。没有生产代码变更、新构建或窗口运行；桌面保持停止。该路径不再作为已有证据支持的后台修复待办，若后续实际序列暴露差异，再按具体结果处理。整体迁移仍未完成。

## 取消后的排队失焦提交核对（2026-11-27）

读取实际构建使用的generated/moonsprite_widget.cpp::setVisible、.cache/aseprite/src/ui/manager.cpp::freeWidget/setFocus及native_widgets.cpp::PixelEntry::onProcessMessage：隐藏聚焦控件调用freeWidget/freeFocus，setFocus把FocusLeave加入队列而非同步执行回调。Editor::resolve在隐藏首选项字段后、返回消息循环前设pending_=None；目录颜色blur先检查Pending::Preferences，棋盘格changed同样检查，数字numericMounted亦以该状态为条件。因此正常resolve关闭触发的排队失焦不会在取消恢复之后再次发布颜色。这消除了本次源码核对提出的正常关闭顺序疑点，无需更改生产逻辑。

本结论仅覆盖当前单线程resolve调用与随后队列派发的源码路径，不证明关闭后立即重新打开等实际窗口交错，也不替代真实Cancel/Apply验收。未修改生产代码、未新增测试或重建、未启动桌面。整体迁移仍未完成。

## 目录刷新保留未接受数字草稿（2026-11-27）

对照实际NumberInput.tsx的useLayoutEffect依赖[value]，目录数字行及恢复保留天数现记录上次同步的受控值：普通目录刷新在受控值未变化时保留正在输入的表达式；受控值变化时才同步文本。重新打开首选项清除该记录，按旧组件重新挂载初始化，避免上次取消的草稿残留。不改变表达式解析、布局或持久格式。

正式Release构建退出0（build/preference-number-controlled-sync-build.log），正式exe SHA256：3291F54E5A456BEC675E1C4119AB91C9EAF94EBCF44C80E7090BF6ED3D874C5D。来源覆盖1277及证据快照通过（build/preference-number-controlled-sync-provenance.log），编辑器边界756及定向diff通过。未运行桌面或窗口诊断；控件实际刷新/重新打开交互仍待验收，整体迁移未完成。

## 数字提交后同步受控值基线（2026-11-28）

数字提交成功时同步更新PreferenceNumberValue记录，包含运行时数字行与恢复保留天数。否则提交后的受控值虽已改变，记录仍停留旧值，下一次普通目录刷新会误判外部变化并覆盖新输入表达式。继续沿用NumberInput.tsx的[value]受控同步语义，不改变解析、布局或持久格式。

正式Release构建退出0（build/preference-number-sync-rebase-build.log），正式exe SHA256：6E3ADD743CB9CEBCDB460F60DB05157D8F24C018CC322C3FB99BC1199936A3B3。来源覆盖1277及证据快照通过（build/preference-number-sync-rebase-provenance.log），编辑器边界756和定向diff通过。未运行窗口诊断或桌面；实际提交后继续输入及刷新交互仍未验收，整体迁移未完成。
