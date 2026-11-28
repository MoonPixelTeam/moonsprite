# 扩展工具与颜色控制模块（2026-11-25）

完成本轮 `tools.getActive`／`setActive`、`colors.get`／`setPrimary`／`setSecondary` 的请求边界及原生工作区接入核对。来源为实际 `legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx` 的处理器、colorParam和15个TOOL_IDS，以及 `core/extension-runtime.ts` 权限表；真实工作区行为继续来自 `store/workspace-commands-tool.ts`、`workspace-commands-color.ts`、`workspace-session.ts` 和canvas-tool-gesture-lock。

## 修正与保留行为

颜色通道原生此前用floor(n+0.5)，对0.5的相邻下界0.49999999999999994产生1，实际JS Math.round为0。现先验证finite number，夹到0..255，再调用std::round；非负数半值方向与Math.round一致，也避免加0.5的二次舍入。返回整数字节、负值／超限／透明度、缺少任意通道或错误类型的拒绝均保持。没有修改其它算法中的取整代码或增加新的通用数值框架。

工具宿主回调此前在同类别或不可用工具的分支先返回，漏掉旧setTool在这些分支之前的commitFloatingPaste。现保留手势／对话框／不同工具待确认渐变的阻断，在可处理请求中先用现有Document确认浮动，再做可用性和同类别判断；同类别保持原shape／selection子类型。已有工具命令、画笔配置、共享颜色／色板同步与历史事务继续复用，不新增工具ID或重写状态机。

权限先于参数与回调；两个查询在空工作区返回null，setter仍委托工作区决定行为；颜色setter保留无工程时的共享角色处理。颜色有效参数不改变其余通道，坏参数没有回调效果；回调失败按原错误返回。锁定色板的角色变化不进入文档历史，解锁同步仍按原事务更新各工程。

## 证据与检查

`make-extension-control-oracle.cjs` 执行真实旧版请求函数、colorParam和TOOL_IDS，未复制取整公式。1697组包括全部15工具、大小写／不支持ID、两种角色、每个0.5..255.5半值及相邻IEEE754双精度值、极大／极小／负数、各通道错误类型、NaN／Infinity经真实JSON传输变null、权限／空工程／回调失败。原生准确结果、错误和副作用逐项通过，原请求测试也通过（extension-controls-oracle-result.log）。

`make-extension-control-workspace-oracle.cjs` 用既有Vitest/jsdom执行真实Zustand setTool，观察同工具／不可用工具各先调用一次浮动确认，活动pointer手势不调用；一项真实旧版测试6.35秒通过，三种结果保存在extension-control-workspace-oracle.json。这里观察旧工作区提交调用顺序，不把替代回调当成旧像素事务验收。

真实QuickJS／bootstrap／认证会话验证工具查询和切换、两角色查询、相邻半值、巨大／subnormal通道、NaN转null及准确Promise拒绝，无效请求不追加写入。`extension-control-transport` CTest0.10秒通过，总0.18秒，见extension-controls-ctest.log。沿用原测试可执行文件，未新增构建目标。

唯一正式Release／公共头及相关测试目标最终构建成功（extension-controls-final-build.log）。同一正式程序 `--extension-workspace-check` 实际退出0，2.79056秒，见extension-controls-formal-result.json。包括两工程共享颜色、锁定／解锁同步和历史、全部15工具、子类型、绘画中阻断、主界面／焦点、失效会话；新增半值颜色在活动／非活动工程均为0xfffe0100且历史／内容修订不变，普通铅笔和椭圆选区同工具请求均确认实际浮动一次、像素正确且Undo恢复原像素与历史位置。

来源1212文件与快照、架构723源文件／302目标和差异检查通过；strict按其它缺口仍返回1。无新UI／图标／版本、外部工程、发布或用户数据清理；未扩展为全部任意工具组合、物理输入或所有扩展API替换验收。整体迁移仍INCOMPLETE。
