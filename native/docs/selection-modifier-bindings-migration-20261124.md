# 选区修饰键绑定（2026-11-24）

实际旧版canvas-input-selection-begin.ts使用copySelectionContent，canvas-pointer-down.ts使用addToSelection，useCanvasToolSession.ts将比例/整数缩放转换为工具修饰状态，canvas-input-transform.ts使用snapSelectionRotation。原生目录虽保留这些绑定，支持判断却标记未迁移，部分实际入口仍读取固定Ctrl/Shift。

现将五项标为已接入，复用moveModifierHeld与既有冲突/按住键解析，不另建状态机。选区复制、加选、比例缩放、整数缩放和旋转吸附改为读取各自绑定；移动的三个分支读取既有constrainAxis绑定，平板修饰仍由共用解析器承接。旧版选区开始处物理Shift对变换命中的优先级保留；直线连接等其它修饰键未在本轮迁移。

唯一正式Release构建成功，完整 --modifiers-check5.200109秒exit0。五项自定义F9绑定识别通过；实际选区拖动验证F9复制、旧Ctrl改为移动、结果像素及撤销恢复。原有默认修饰/对称瓦片移动等检查通过。自定义比例/整数/旋转目前有源码接线及绑定识别证据，未新增逐项实际手势或人工图像验收。来源1178/快照及diff通过，整体迁移INCOMPLETE。


## 直线连接与方向约束绑定（2026-11-24）

实际旧版useCanvasToolSession.ts的lineConnectionActive读取lineConnectionMode，canvas-input-line-connection.ts及canvas-render-shape-preview.ts读取constrainLineDirections。原生虽有目录与临时移动优先级处理，但实际连接笔画及预览仍使用固定Shift/Ctrl。

本轮接通两项设置支持，落笔及预览统一复用moveModifierHeld。预览的方向约束结果存入现有widget property，保留其它逻辑需要的物理Ctrl状态；失焦清理。既有临时移动优先级、重复画布最近等价点、等距线算法、锚点与历史合并保持原流程。

唯一正式Release构建成功；完整 --modifiers-check5.197501秒exit0。实际落笔比较默认Shift/CtrlShift与自定义F9/F10，在有/无约束两分支像素完全一致，预览连接及约束状态正确，重绑定后旧Shift不再触发。原选区复制自定义及默认修饰检查继续通过。来源1178文件/快照及diff通过，无新增人工图像验收；其它工具组合及整体迁移仍INCOMPLETE。

## 2026-11-24 选区修饰键完整手势验收

正式 Release 构建成功，--modifiers-check 5.7289627秒 exit0。实际指针路径覆盖加选、SE比例缩放、整数缩放和旋转吸附，逐项比较默认键与自定义F9的预览像素、选区及浮动几何，并验证释放、单次提交、撤销恢复和重做。该结果补充此前仅绑定识别的边界；无新增人工图像验收，整体迁移仍INCOMPLETE。

## 2026-11-24 直接临时工具完整映射

来源：legacy/src/renderer/src/core/quick-tools.ts 的 QUICK_TOOL_TARGETS、applyQuickToolTarget，以及 components/useCanvasToolSession.ts 的 directQuickToolTarget。旧版只临时覆盖目标工具及明确指定的子类型，不执行永久选工具的提交／保存副作用。

原生 syncShortcutTools 漏掉喷枪、柔化、液化、魔术橡皮、曲线、多边形和自由形状目标；同时遗漏相关布尔状态的保存与清理，导致从喷枪等工具出发时残留原工具优先级。本轮补齐这些映射，统一保存、清理及恢复喷枪／柔化／液化／魔术橡皮／切片状态。继续使用已有冲突解析、手势期间延后恢复与临时工具所有权；上下文移动、取色和手形沿用现有独立路径。

唯一正式 Release 构建成功；完整 --shortcuts-input-check 10.4615435秒 exit0。现有检查实际发送F9按下／释放与失焦事件，覆盖26种直接目标×画笔／喷枪两种基础工具，确认目标工具、释放恢复、失焦恢复和像素／历史不变；原有快捷键输入流程同时通过。来源1178文件／快照和diff检查通过。未新增各工具逐种落笔或人工图像验收，不据此宣布全部临时工具组合及整体迁移完成。

## 2026-11-24 临时工具会话所有权与实际绘制

实际来源仍为legacy core/quick-tools.ts的applyQuickToolTarget与components/useCanvasToolSession.ts：临时目标覆盖当前活动会话，不改变各工程原工具。原生恢复回调此前通过currentTools写入执行时的活动工程，切换标签后会污染目标工程并让来源保留临时标志。现保存原ProjectSession弱引用及Document身份，仅对原会话恢复工具标志和子类型；已销毁或文档已替换时不写入。

实际addProject/activateProject流程验证喷枪工程按住F9临时橡皮，切换柔化工程后临时覆盖新目标、原工程恢复喷枪，释放恢复柔化，再返回仍为喷枪。另用正式onProcessMessage比较永久选中与F9临时橡皮／柔化／液化／魔术橡皮／固定随机种子喷枪／填充／直线／矩形的实际像素，验证笔画中途释放按键保留捕获工具，结束后恢复画笔、只提交一次、Undo恢复源图和Redo恢复输出。

唯一正式Release构建成功；完整--shortcuts-input-check8.5144209秒exit0，包含前轮52组切换／失焦及原有滚轮鼠标输入检查。过程中修正回调捕获编译问题、测试锚点类型、柔化实心区域空操作夹具和后续滚轮测试历史隔离；这些失败不计通过。未新增全部工具落笔组合或人工图像验收，整体迁移仍INCOMPLETE。

## 2026-11-24 图层可见性与锁定快捷键

来源：legacy/src/renderer/src/components/app/app-layers-shortcuts.ts的toggleSelectedLayerVisibility和toggleSelectedLayerLock，及store/workspace-commands-layer-properties.ts的对应可见性／属性事务。原生目录保留命令但支持判断和执行缺失。现按直接选择图层顺序分别反转自身状态，没有直接图层时使用活动图层，随后分别处理所选组；不展开成所有后代，也不把混合状态统一设置成一个值。沿用旧版每个目标一次历史记录。

可见性复用现有begin/preview/commitVisibilityGesture，显示隐藏子项时显示隐藏祖先组。锁定复用现有锁定事务，并在提交前保留原先锁定祖先的值，以承接属性快捷键只修改自身锁定的行为；行拖动解锁祖先的现有语义不变。不修改活动图层或当前选择。

唯一正式Release成功，完整--shortcuts-input-check7.8035234秒exit0。实际F8重绑定验证混合图层可见性／锁定、逐项历史和UndoRedo、重复按键抑制、活动／选择保留、显示隐藏祖先及Undo、解锁子项保留祖先锁，以及组单选时活动图层fallback。首次隐藏祖先夹具继承了此前Redo后的可见图层，改为显式隐藏后通过；不算产品错误。来源1178文件／快照及diff通过，无新增人工图像验收，整体INCOMPLETE。

## 2026-11-24 全局主页／角色颜色／颜色模式快捷键

来源：legacy/src/renderer/src/components/app/app-document-shortcuts.ts的openHome、swapForegroundBackground与convertColorMode。原生已登记这些ID，但支持判断及执行缺失，不能在设置中重绑定。现接入主页既有showHome(true)、角色颜色既有swapSharedColors，并同步当前绘制颜色／刷新；循环模式严格按RGBA→Indexed→Grayscale→RGBA调用现有三种菜单转换命令，不另建转换或历史路径。角色交换沿旧版允许在主页执行，模式循环在无活动工作画布时不执行；重复按键由现有统一路由抑制。

唯一正式Release成功；完整--shortcuts-input-check10.1859442秒exit0。实际F8重绑定验证主页保留Document身份、颜色交换和重复抑制／画布像素历史dirty不变、主页交换及模式不执行、三步循环和每步UndoRedo、三种显式模式快捷键。保留此前临时工具和图层状态完整检查。来源1178文件／快照及diff通过，无新增人工图像验收，整体INCOMPLETE。
