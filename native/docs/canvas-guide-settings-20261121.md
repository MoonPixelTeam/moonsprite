# 画布辅助标记显示设置（2026-11-21）

状态：功能接入、正式构建、canvas-guides 专项及受影响入口检查通过。整体迁移仍未完成。

## 来源与范围

依据 canvas-render-gradient.ts 的最终guide pass、canvas-render-guides.ts 的切片及画布调整线、useCanvasSelectionOverlay.ts 的文本框／实例联合外框、canvas-stage-helpers.ts 的物理像素边界，以及 PreferencesDialog.tsx、file-preferences.ts 的设置。接通渐变拖动线显隐和颜色、切片颜色、文本框辅助颜色、画布调整线颜色、自由瓦片实例边框颜色，共六项。颜色支持原有RGB与RGBA，保留默认蓝色和透明度，复用现有原生首选项控件与草稿／应用流程。

渐变复用现有GradientSpec和resolveGradientGeometry，不重写渐变计算或事务。线性端点在源像素中心＋0.5，绘制1px连接线及两个5×5标记；径向按现有中心、半径、角度绘制旋转椭圆，半径至少0.5px，拖动仅显示中心标记，待确认时增加终点。设置可隐藏拖动阶段的guide，待确认编辑阶段继续显示。每个重复画布独立裁切，沿用现有视图矩阵。

画布调整保留实际边界四条1物理像素填充边及原有扩展／裁切遮罩；拟调整边界使用旧版单次2px路径描边，沿圆整坐标＋0.5对齐，不再额外乘界面缩放。交叉和半透明覆盖遵循旧版一次stroke，而非四条厚矩形多次覆盖。

用户最新原生选中素材要求优先：文字工具中的选中／创建框继续复用Skin::drawSelectionBorder及原有selectionMaterialBounds／selectionContains，白黑像素和命中保持。文本框颜色用于其他工具下的非交互辅助轮廓，对应旧版selectedTextBoxForSession不限定当前工具的查询；不把颜色覆盖到用户指定的选中皮肤上。切片和自由实例继续使用原有覆盖层几何及入口，本模块接通其真实颜色参数，不增添图标或重设计交互。

## 验收方法

editor-preferences既有目标补充六项默认、RGBA、非法值拒绝与编码重载检查，已通过。正式canvas-guides阶段覆盖真实Editor渐变开启／隐藏／待确认、半透明端点、重复画布、径向中心／终点规则、切片颜色、文本上下文颜色与选中材质保持、2px画布调整线、实例联合外框，以及绘制／颜色设置不写作品历史。沿用已验证的渐变几何、文本素材逐像素命中和工程事务证据，不新增无关全仓测试。

构建日志与最终结果在完成后追加。源码／文档核对、正式程序自动检查与裁切图像检查分别报告；不以此替代真实鼠标、多显示器／DPI及长期使用验收。

## 最终实现与实际检查

重复画布的辅助覆盖层已有逐副本循环，移除渐变与喷枪内层重复枚举；文本框自身负责枚举，因此改为在外层循环后调用一次。避免半透明辅助标记在同一副本反复叠加。文本框与像素选区轮廓遵循旧版优先级，已选文本框优先。新增文本框查询先判定 text 类型并查找已有活动帧 Cel，不通过 cel() 创建稀疏动画槽。

首轮标记采样位于连线与端点的真实叠加区域，调整为同一端点内部远离连线的像素。随后发现开启平铺会调用 fit 改变缩放／位置，原夹具仍采样旧坐标；最终保留实际平铺入口，再明确恢复夹具预设的 4 物理像素缩放和画布位置，逐个检查可见副本，不改变生产 fit 行为或颜色容差。此前失败保留在原日志，本次成功 trace 为 native/build/canvas-guides-audit-fix-trace.tsv。

唯一正式 Release 构建退出 0（canvas-guides-audit-fix-build.log）。canvas-guides 实际进程退出 0，覆盖渐变／径向标记、切片、文本上下文与选中材质、画布调整线、实例边框、真实首选项依赖／RGBA 草稿／取消／应用及作品历史隔离。先前 editor-preferences 核心目标已通过，未重复运行。六张 192×144 裁切图已查看：gradient、radial、slice、text-context、resize、instances，保留在 native/build/Release/canvas-guides-test-owned/。这属于局部渲染核对，不代表整窗、物理鼠标、数位笔、多显示器／DPI或持续使用验收。

受影响正式入口 --gradient-shape-check、--text-tool-check、--canvas-resize-check 和 adaptive-airbrush 阶段的实际进程退出均为 0。文字入口复核了既有选中边框逐像素 alpha／命中一致性；本模块没有更改该命中实现。来源登记 1080 文件与证据快照、架构 650 源码／289 目标、编辑器边界及 diff 检查通过。来源覆盖不代表整体行为等价，allLegacyAligned 仍为 false；未运行全量测试、发布、改版本或清理用户数据。
