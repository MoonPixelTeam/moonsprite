# 快捷键录入窗口模块（2026-11-23）

依据实际legacy/components/dialogs/ShortcutDialog.tsx的ShortcutRecorder、updateMouseModifier与core/shortcuts.ts的shortcutText、shortcutBindingSupported、assignShortcutBinding。原生此前在窗口空白处点击／滚轮直接录入，缺少旧版显式鼠标操作选择、修饰键勾选和清除入口；也未保留Space按住状态，编辑时不能提交空绑定。

本模块以原生只读PixelEntry承接键盘录入，五个修饰键复用PixelCheckbox，鼠标操作采用原有up/down素材折叠控制和八种动作单选。持续按住类命令按既有校验过滤左／右键、滚轮和双击。勾选修饰键修改键盘草稿或当前鼠标组合；取消鼠标选择恢复独立键盘草稿。普通窗口点击及滚轮不再替换绑定。按住Space后继续录入会保留Space，抬起或输入框失焦清除其按住状态。

清除只清空当前候选；新增时不能提交空值，编辑已有项时允许提交空值并仅删除当前索引。非空候选直接复用现有supportedBinding，与旧版一致允许单修饰键候选，不沿用原生此前额外的录入限制。应用仍只调用原有assign，所有冲突转移、共享、顺序与父窗口草稿保存保持原逻辑；取消和Esc不写入草稿。

新增小型RecorderState保留键盘草稿／鼠标选择／修饰键三个状态。核心检查覆盖已有鼠标初始化、修饰键顺序、鼠标取消恢复、键盘替换鼠标、持续按住限制、清除当前索引和新增空值禁止。正式窗口检查通过实际Checkbox点击及只读输入控件消息覆盖鼠标＋Space、Ctrl＋Space＋A、失焦清理，之后保留原Ctrl＋Alt＋F8应用及父窗口校验。

旧版shortcuts.test.ts的11项通过；原生shortcuts-tests通过，包含既有快捷工具匹配检查。首次正式--shortcuts-check通过4.320秒。实际录入窗口图像与最后静态检查结果随后补记。

本轮补齐录入功能，不声明快捷键父窗口的全部多语言文案已迁移；俄文字形问题仍等待用户裁定。没有更改键盘／鼠标路由的全局策略、用户绑定文件格式、图标形状或作品数据。整体迁移保持INCOMPLETE。

最终唯一正式shortcut-recorder-final-build成功，--shortcuts-check最终通过3.736秒，保留父窗口录入／应用／重置原断言。已查看实际Display截图build/Release/shortcut-recorder-controls-final.bmp：只读输入框、五修饰键、八动作、当前分配和清除／取消／添加完整，无控件重叠。测试图像捕获只在既有verify路径写入build，不影响普通用户流程。来源1153文件／快照通过，strict因整体缺口保持1，diff检查通过。
