# 输入法整段提交与撤销分组（2026-11-25）

## 真实缺口及旧版入口

在正式程序SHA256 `6b585e5913407c676e00cbee3648c52cee97b829a53da0b7dc4a06887a4a32cb` 的新建名称框中，逐键输入nihao，候选窗第一项“你好”，空格一次确认。第一次Ctrl+Z仅删除“好”，留下“你”。这是实际候选交互观察，未使用type_text、剪贴板或直接WM_IME_CHAR注入。

旧入口是 `legacy/src/renderer/src/components/TextInput.tsx` 的DOM input，以及 `TextAreaInput.tsx` 的textarea；组合结果和本地历史由浏览器承担。原生Windows laf默认经DefWindowProc把GCS_RESULTSTR拆为WM_IME_CHAR；PixelEntry对每个非ASCII字符使用kind0单独记录，丢失了一次组合的事务边界。PixelTextArea即使合并普通连续输入，也没有独立组合边界，不能靠相邻字符/时钟推测替代。

## 必要平台适配

复用已锁定MIT laf/UI源码及现有事件队列。CMake在生成的Windows window.cpp副本中处理WM_IME_COMPOSITION的GCS_RESULTSTR，读取并释放原IMM上下文，将完整UTF16结果转为Unicode标量，通过现有os::Event::Callback排队。成功接纳后不再调用默认处理生成同一结果的逐字符事件；结果获取失败或未安装sink时保留原依赖回退。原始缓存及许可不变，原handler标记变化时配置失败要求复核。

`native_ime_result.h`只提供无UI依赖的完整结果和RAII sink；既有main/UI owner注册sink，退出恢复。初版 `native_ime_message.h` 曾通过CallbackMessage延后查询焦点；后续核对Manager发现鼠标事件在OS事件收集阶段即更新焦点，这样可能被后续点击改变接收者。当前源码已改为像原KeyMessage一样，在结果进入Manager队列时绑定当前接收者并检查来源窗口；Widget析构复用Manager::removeMessagesFor清空其排队接收者。见下节当前验证状态，不能以初版成功回查证明新路由已运行。

PixelEntry用一个已有EntryEditHistory::Record执行整段InsertChar，保留现有长度／光标机制；仅在批次结束触发一次Change，防止业务观察半段组合。不同组合各用kind0，不与普通输入或相邻组合合并。PixelTextArea一次调用已有replace，仍由原UTF16文本／样式协调器处理，没有新增文字模型或文档历史。接收者在生成时必须是原窗口的焦点；之后发生失焦不应把更早提交丢弃或转交新控件，但隐藏／关闭、禁用、只读时拒绝。组合不是工具快捷键或对话框确认。

## 定向检查

既有text-tool正式诊断新增单行／多行场景：选中旧文本，一次提交“你好”及U+20000，再独立提交“世界”；两步撤销分别恢复第一段及原选区文本，重做恢复完整段；核对文本／UTF16样式模型及代理对转换。既有合成WM_IME_CHAR标量／候选位置检查继续保留，与真实输入法候选验收分开报告。

唯一正式Release构建成功（`build/ime-composition-build.log`）。完整正式 `--text-tool-check` 退出0，214.4701344秒，包括上述新增检查及原字体／换行／文本交互场景；结果 `build/ime-composition-test-owned-20261125/result.json`。这是一次受影响模块检查，没有额外跑全软件矩阵。过程中已观察到真实阶段进展，未因窗口激活工具超时而重启诊断。

正式程序SHA256 `ce4ed4d04ff12fdb4b0c9aa3c3d8e40164d72a1df321c7939255b7e6dca7c634`。正常启动同一程序后逐键nihao、真实候选空格确认“你好”；一次Ctrl+Z恢复“未命名作品”及原选择，一次Ctrl+Y完整恢复“你好”，没有逐字拆开。随后h出现候选，Return提交原始h为“你好h”且对话框不关闭、不创建画布；Ctrl+Z恢复“你好”，再Ctrl+A的可见选区明确确认保留两个汉字。最后取消草稿，返回零文档首页。此回查不使用Unicode注入、剪贴板或合成IMM结果。

来源1227文件及证据快照通过，编辑器边界726源码通过，diff检查通过。跨输入法、多行控件的真实候选、关闭／失焦政策、死键及多DPI仍未由本轮证明；整体迁移保持INCOMPLETE。当前输入法Enter的原始拼音提交行为是观察结果，不冒充所有输入法都以Enter选中文候选。

## 后续接收者顺序修正：当前尚未运行验收

当前源码新增 `--ime-routing-check`，复用正式程序和真实Manager队列／控件，专门检查排队提交后焦点改变、两种文本控件原目标与本地历史、一次Change、控件销毁、外来窗口、只读／禁用与关窗。该入口不重跑214秒的完整文字工具场景。输入为合成的完整结果，不能替代真实候选验收。

用户用物理Escape停止电脑操作后，不再恢复桌面控制或关闭正在使用的程序。后续只执行MSBuild ClCompile，不链接覆盖正式EXE。五个受影响编译单元及新诊断夹具编译成功，0警告／0错误，1分42.38秒，日志 `build/ime-routing-compile-only.log`；来源1228文件及快照、diff检查通过。正式EXE哈希仍为上述初版CE4ED4...，运行中进程27428未关闭。此状态明确不同于初版SHA的已通过记录，路由修正仍待正式链接及上述检查。

后续只读进程检查确认MoonSprite已退出，随后完成唯一正式产物链接（`build/ime-routing-formal-link.log`，exit0）；未启动程序或恢复电脑控制。当前正式SHA256 `30554590ec5185132e84c2343f98cd1f452c26f57ead471a5bac008a118778f2`，记录 `build/ime-routing-formal-link-result.json`。当前路由修正已构建，运行验收仍未执行；初版真实候选通过记录不替代此项。

## 整段结果与表单限制衔接：后台源码工作

用户随后明确选择“继续保持停止，仅做后台源码工作”。未恢复电脑控制，也未启动任何测试窗口。

核对原 `ExtensionDialogForm.tsx` 的maxLength=64、现有TextEntry的UTF16前缀截断及PixelEntry数字过滤。发现整段插入期间，TextEntry派生onChange先于基类的批次抑制执行：63个ASCII后一次结果含Emoji和b，Emoji会先被截掉，后面的b却能继续插入。现让派生规范化同样等待批次结束，一次按原64-unit前缀规则截断，不改长度、字段协议、存储或数字算法。

现有ime-routing诊断增加Entry长度限制、混合中文数字表达式过滤／单次Change／一次Undo，以及真实FormWindow输入控件的62／63-unit边界。63-unit结果完全被拒绝且文本／选区不变时不产生历史；62-unit时保留完整Emoji，丢弃后续b并支持一次Undo。

在评估后台控件检查时，源码确认MIT Entry::caretPosOnScreen直接依赖nativeWindow。没有修改该契约、创建替代原生窗口或执行无效的无窗口诊断；临时拟定的无窗口入口未编译／运行，并已从本轮新增代码撤回。当前只检查源码及编译；这不证明真实IME或窗口运行通过。构建结果待补记。

本批唯一正式Release构建成功（`build/ime-input-constraints-build.log`），SHA256 `ab88c332d7096a2aa5fd7be7cd0acae007708d0be49640cd1cf2745f7bc7149b`。来源1228文件／快照及diff检查通过。未启动程序，运行检查仍未执行，结果 `build/ime-input-constraints-result.json`。此前仅扩充Entry约束夹具的ClCompile也0警告／0错误通过（1分32.45秒），最终以本批构建为准。
