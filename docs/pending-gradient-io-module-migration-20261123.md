# 待提交渐变与保存／导出／关闭（2026-11-23）

最终状态：本模块已登记入口顺序与取消／失败路径完成迁移复核和定向验收；唯一正式Release构建成功，无在途构建／运行。最终扩展检查双倍率每轮73次实际决策，整体软件迁移仍INCOMPLETE。

## 范围与实际来源

本模块承接有可见但尚未应用的渐变时，保存／另存、导出、工程／窗口关闭、键盘及指针快捷键和脚本入口的决策顺序。继续编辑保留预览且不执行IO；放弃后使用原像素；应用后使用已提交像素并保留普通Undo／Redo。旧版具体实现及native既有接口直接复用。

实际阅读：

- `legacy/src/renderer/src/store/pending-gradient-io.ts`和测试：先取得pending对象，再请求cancel／discard／apply；对象更换或应用失败不得继续。
- `store/workspace-commands-document-io.ts`的saveActive／exportActive：先决策，导出随后提交浮动粘贴，再校验目标／编码／写入。
- `store/workspace-close-coordinator.ts`及`components/app/useAppWindowLifecycle.ts`：干净文档也先解决pending，再进行dirty确认／保存／退出；重入和失败取消退出。
- `store/lua-script-operations.ts`的io.export：委托同一个workspace.exportActive。
- `store/workspace-commands-session.ts`及`document-transactions.ts`：换工程取消原会话事务；不把native清理pointer gesture误判成多个后台pending作品。
- `App.tsx`的确认框与Escape：取消／quiet选择保留编辑；确认窗无点击背景自动提交。

## 原生路径核对

现有resolveGradientForIo／PendingGradientDialog、gradientTick／applyGradientGesture、原Document事务、保存队列及导出任务继续复用。没有新增渐变算法、历史栈或IO协调架构。

原生以文档身份、预览revision及有效上下文代替浏览器pending对象身份；选区／内容／锁定／播放／mask变化不得授权旧预览。完整检查保留更换preview、变更选区、锁定、播放、重入、后台保存和无变化应用断言。

直接菜单／自定义键盘／鼠标快捷键／默认Ctrl快捷键／窗口关闭均已走同一决策。静止待确认预览可进入决策；真正的pointer capture或拖动仍按原队列延后。

补齐的实际差异是脚本导出：原来先解析／验证导出目标，之后才通过openStaticExport／openGifExport进入决策，也未在此入口提交浮动粘贴。现runScriptExport在选项／目标校验前先调用已有resolveGradientForIo，取消立即返回；随后复用commitFloatingPaste，再取得导出快照。非法目标的失败不会回滚已经明确应用的渐变，也不会写出文件。普通界面导出和脚本使用相同已有的原生边界。

## 检查失败的真实来源

上轮显示的`Shortcut silently discarded gradient`是旧错误文件。早期runner的cwd为native/build，而main里该综合检查写相对native/build路径，失败未覆盖那份历史文本。本轮使用仓库根cwd取得新错误，并为每个owned run添加failure.txt，结果JSON／passed.txt为权威。

新错误为`Gradient pointer shortcut not routed`。测试原本用canvasViewport中心，实际浮动预览栏覆盖该点；生产canvasOwnsPointer正确拒绝穿透。夹具现在确定性选择实际属于画布的可见点，保留原快捷键／预览／文档断言及生产命中规则，没有关闭或改写预览偏好。旧日志全部保留。

## 过程证据

- `build/pending-gradient-module-legacy-tests.log`：实际旧pending-gradient-io八项通过。
- `pending-gradient-module-pointer-build.log`：唯一正式构建成功。
- `pending-gradient-module-pointer-validation.json`／`pending-gradient-module-one-validation.json`：原完整2×／1×均退出0，分别6.33／6.53秒，每轮68次实际确认窗口。覆盖保存／另存三选择、键盘／指针／默认Ctrl及菜单焦点、十类导出、PNG回读、工程／窗口关闭及保存后关闭、失效／重入／后台队列／no-op／标题关闭／Escape。
- 两轮各自owned目录passed.txt明确记录prompts=68；2×实际确认窗口图已查看，文字和三操作按钮无重叠。
- 新增脚本取消／放弃／应用和实际PNG回读／UndoRedo，非法目标决策顺序、浮动粘贴输出／UndoRedo和嵌套脚本拒绝，仍复用此现有专项，不新建测试目标。

`build/pending-gradient-module-script-build.log` 当时构建中；最终结果见下表。前期68窗口结果保留，不用它替代最后脚本改动验收。


## 最终功能—证据矩阵

| 登记路径 | 实际验收 |
| --- | --- |
| 保存／另存的继续编辑／放弃／应用 | 原文件／dirty／历史／chooser计数及真实工程重开；应用Undo／Redo |
| 自定义键盘、指针、默认Ctrl及菜单焦点 | 各入口均请求同一决策；Cancel保留pending；鼠标选实际画布所属点，保留预览栏阻挡规则 |
| 十类导出入口 | Cancel不改对话框／preview；放弃／应用先决定再进入格式对话框；PNG实际回读选择的像素，不冒充十种格式重新编码验收 |
| 脚本导出正常三选择 | Cancel不写；放弃／应用真实PNG回读、源像素及历史正确；应用Undo／Redo |
| 脚本非法selection目标 | 渐变决定先于目标校验；Cancel保留编辑且不写，Apply后报目标失败但保留已明确应用的历史 |
| 脚本浮动粘贴 | 导出前既有commit一次，实际PNG含粘贴，Undo／Redo可恢复 |
| 干净／dirty工程和窗口关闭 | 干净pending也先决定；Apply后仍按dirty确认；保存后关闭实际重开像素正确；原dirty不被Discard渐变掩盖 |
| stale／失败／重入 | 替换预览、选区、锁定／播放失效、嵌套保存／脚本／关闭均不授权错误操作 |
| 后台保存／no-op／标题关闭／Escape | Cancel不落入等待pending消失的队列；no-op不制造历史；标题和Escape继续编辑 |
| 受影响共享脚本出口 | export-format-preference和animation-selection-export2×通过，含实际输出和旧断言 |
| 原生确认窗口 | 实际2×Display图已查看，正文和三操作按钮无重叠；本轮窗口实现未改动 |

唯一正式构建 `build/pending-gradient-module-script-build.log` 退出0。`build/pending-gradient-module-script-validation.json`：1×6.92秒、2×7.02秒，均exit0，各自owned目录的passed.txt记录prompts=73（确认窗口次数，不是73个不同格式）。最终两项消费者检查 `pending-gradient-module-export-consumers-validation.json` 均exit0；真实旧pending-gradient-io8项通过。

权威最后运行目录为 `build/Release/pending-gradient-io-owned/39320-139698265`（1×）和`32476-139705203`（2×）。旧错误文件仍保留，是否通过以具名validation JSON和本轮passed.txt为准，不再从未更新的旧文本推断当前失败。

来源1139文件／证据快照和diff检查通过；strict仍exit1保留其它迁移缺口。源码核对、运行及图像范围分别如上，不推导全软件／输入硬件／各格式极限均已完成。无版本发布、打包或用户数据清理。
