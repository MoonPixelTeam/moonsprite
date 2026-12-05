# 标准工具栏拖动换边模块（2026-11-22）

范围：补齐标准工具栏位置迁移的旧版手柄拖动。四边菜单、滚动、持久化、视图中心保持和命名工作区继续复用现有实现。用户2026-11-16取消的是内容／分组编辑器，标准工具栏与四方向位置明确保留，本模块不恢复内容编辑器。

实际legacy来源：components/app/EditorToolRail.tsx的move手柄，useAppWorkspaceLayout.ts的beginToolRailDrag及pointermove/up，core/workspace-layout-preferences.ts的toolRailDockTargetAtPointer，styles.css的grip、停靠预览及cursor-swatch-edge，PixelUtilityIcon.tsx的move图案和cursor-theme.ts的14-Slice-11.png指针。复用已导入的utility-icons/move图案与swatch-edge指针，不重画素材／使用字符或外部图标。

保持左键开始、显示器相对物理像素4px欧氏距离阈值、最近边缘与left/right/top/bottom严格小于的等距顺序，越界先钳制到窗口。只点击不保存；拖动后松开使用最后预览目标，调用既有setToolRailSide，不另造持久化或布局模型。已有工具按钮、分组记忆、滚动条、命名工作区及居中画布变换复用。

原生必要适配：手柄采用既有15×16像素按钮材质，保留11px原move图案；共享外黑边，与原生工具行相邻。旧网页20px竖向／26px横向透明grip不能直接容纳新版像素材质，因此占一格原生工具位，工具滚动viewport扣除这一固定格，手柄不随工具滚动。停靠指示条复用accent，以一张无命中UILayer渲染，3×44逻辑像素、默认2×，不创建拦截输入的Widget或改动作品像素。

捕获沿用原生Widget／Manager；仅拖动期间启用现有UI Timer的16ms捕获检查，失捕获、失去窗口焦点、隐藏／停用或销毁取消预览并释放捕获，不提交残留操作。这是DOM指针捕获生命周期的必要原生适配，不改变普通pointerup提交；没有新增Escape等旧版未登记产品动作。写入失败复用现有原子保存失败保持旧方向与反馈，清除临时拖动。

现有--workspace-check --named-workspace-only中的smokeToolRailPlacement扩充真实手柄的命中／指针、3px／4px边界、四方向拖动／持久化、单UILayer缓存、点击不切换、失捕获／失焦／右键和失败写入；保留原菜单、命名工作区、四边滚动和作品／历史隔离检查。实际legacy边缘函数经Node stripTypeScriptTypes执行五组钳制／等距案例，证据build/tool-rail-drag-legacy-oracle.json；无新测试目标或全量回归。

状态：本模块实现、正式构建、实际运行及图像核对完成。整体迁移仍INCOMPLETE。

## 验收与修正

最终唯一正式Release构建退出0（tool-rail-drag-final-build.log），最新实际--workspace-check --named-workspace-only退出0，包含全部原有四边菜单／分组／工作区保存重置重载／失败与四边滚动检查，以及真实手柄命中、原指针、3px／4px边界、四方向捕获释放、单预览层复用、点击不换边、失捕获／失焦／右键、待确认渐变可用、失败保存清理和实际主题重绘。--preferences-catalog-check退出0。

初轮实际运行在已有画布中心断言失败，side1的文档中心从32,24变36.25,24、zoom保持4。隔离目录rail-transition-trace.txt证明refresh里的既有document-pane reflow已把画布x489移到455，随后手工补偿再移到421；修正为只补尚未应用位移，setToolRailSide及命名工作区换边共同使用，未放宽原中心断言。四边菜单和拖动均通过中心保持检查。

之后实际检查执行到隔离的rail-drag-blocked写入失败用例，Windows错误文本不是UTF8，原新回调unicodeText产生bad conversion。按既有workspaceFailureText行为保留可解码详情、不能解码则使用原工作区回退文案，捕获／预览清理及方向不变断言不变。旧失败日志和隔离trace保留。待确认渐变期间旧版手柄仍可用，原生不沿用工具组按钮的梯度禁用条件。

实际tool-rail-grip-drag.bmp在完整原生合成后、交换前采样，已核对原move图案、标准像素手柄和位于右边缘的停靠色条。重绘按当前accent和窗口几何同步已有预览层，不逐次重建相同颜色／位置。来源1104文件及快照、架构669源码／291目标、Editor边界及diff通过。物理笔／触屏、多DPI／驱动和持续使用验收保留，无全量回归、新测试目标、版本／发布或用户数据清理。
