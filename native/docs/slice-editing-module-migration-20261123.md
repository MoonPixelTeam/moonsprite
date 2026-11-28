# 切片编辑与属性／自动切片（2026-11-23）

最终状态：本模块已登记编辑、属性／自动切片及工程读取差异完成接线和定向验收；唯一正式程序已构建成功，无在途构建／运行。以下过程记录及失败保留，最终结果见文末。整体迁移仍INCOMPLETE。

## 范围与来源

本模块核对切片工具的创建、选择、组移动、Alt复制、柄缩放、重复视图、取消／捕获、轮廓及属性／自动切片。沿用已有Document切片元数据、算法、历史、工程／恢复和导出代码；导出链路详见普通导出模块，不重写。

实际阅读来源：`legacy/src/renderer/src/components/canvas-input-slice.ts`、`components/app/EditorToolOptions.tsx`、`components/NumberInput.tsx`、`core/slices.ts`、`core/canvas-visuals.ts`、`store/workspace-commands-slice.ts`。既有`document-slices`检查继续承接算法、身份、历史、快照、工程／恢复与导出裁切证据。

## 上轮失败的实际原因

`slice-module-diagnostic-validation.json`和`slice-module-ownership-validation.json`确认：首次创建后后续点击`own=0`，快速移动修饰键`quick=0`；顶层命中属于栏目3。实际Display图`build/Release/slice-input-blocked.bmp`显示悬浮预览栏覆盖了这些测试坐标。生产程序正确阻止穿透点击，不能通过放宽canvasOwnsPointer修复验收。

原夹具目前在整个切片检查期间临时关闭并恢复`previewPanelOpen_`，通过既有refresh更新真实布局；不改变生产预览偏好、透明命中或工具状态机。原创建／空点／Escape／Alt复制／组移／UndoRedo断言保留，增加初始测试点必须属于画布的检查。诊断事件和截图保留在build，临时逐事件日志代码已从源码移除。

后续`slice-module-controls-validation.json`已越过Alt复制／组移动，失败于旧检查将创建光标写死为crosshair。实际默认`cursor.selectionCrosshair=false`，旧版`selectionCreationCursor`在creating时也返回none；检查现按实际指针偏好以及已有自定义光标素材函数核对，不改生产光标逻辑。

## 完整字段接线

属性和自动切片原生窗口原先使用即时stod解析。本轮所有字段复用PixelEntry的数值草稿、表达式、步进、无效草稿恢复、受控值及mounted状态，不增加另一套数字输入器。

- 属性X／Y为0..文档边长减1，不带px；宽高为1..文档边长、带px。
- 自动切片宽高为1..边长，间隔0..边长，起点0..边长减1，均带px；默认min(16,边长)、零间隔／起点、实时预览开启，与实际旧版一致。
- Enter提交表达式不会直接提交整个表单；真正确认先消费活动草稿。预览只消费已提交字段，关闭／取消不改变文档。
- 标签拖动以实际物理坐标命中上方标签，调用同一adjustNumber；鼠标释放／捕获丢失／Escape结束捕获。
- 现有autoSliceCount／autoSliceRects与10000上限直接复用；无有效切片禁用创建，实时预览开关保留。

新增实际popup检查通过原子控件树驱动字段，覆盖两个窗口的Cancel／Apply、草稿／算式Enter／步进／非法表达式／限值、预览开关和无有效结果、标签捕获／释放、聚焦表达式确认、单次元数据历史、UndoRedo及源画布像素隔离。没有另建测试目标或公开Editor测试字段。

## 过程验证证据

- `build/slice-module-legacy-tests.log`：实际旧canvas-box-drag四项通过。
- `build/slice-module-core-validation.log`：既有document-slices通过，0.87秒。
- `slice-module-diagnostic-build.log`、`slice-module-ownership-build.log`、`slice-module-controls-build.log`均为唯一正式程序构建并成功终止；过程失败报告保留。
- `build/slice-module-cursor-contract-build.log` 当时仍在构建；后续成功及双倍率结果见最终验收。

UI通过时尚未关闭工程JSON转换差异；本轮随后继续核对并完成下述读取适配。来源覆盖始终不代替行为验收。


## 工程切片读取差异收口

实际`project-format-decode.ts:627`将source.slices交给normalizeDocumentSlices；其finiteInteger调用Number(value)，非有限数或无合法尺寸的项跳过，ID先按JS trim后去重。

原生project_manifest之前遇到非Number坐标直接抛错。现直接复用已迁移并被其它读取器使用的legacyjson::number，不另写转换器；保留null、boolean、字符串、单元素／嵌套数组等有效转换，非有限／缺失坐标按旧版跳过，不再阻止整个有效工程打开；ID按相同JS空白集合修剪后交给原规范化去重。

可复现证据命令（仓库根目录生成，测试在native/build执行）：

```powershell
node native/scripts/make-slice-normalization-fixtures.cjs
# cwd: native/build
./Release/document-slices-tests.exe slice-reader-module-owned
```

脚本直接执行实际旧slices.ts并用既有fflate和有效工程容器生成144例，不手写期望值。涵盖四字段的JSON类型、数字语法／舍入／极值、缺字段、非法根值、Unicode ID和重复／非法项跳过。原生检查实际manifest、editable import、不新增历史、普通保存和恢复保存重开。144例及原document-slices模型／历史／工程／恢复／全部已登记格式裁切与去重检查全部通过。测试CLI还按既有Windows路径约定修正argv解码，中文绝对路径实际通过，未删除或搬动工程来绕过路径问题。

## 最终验收

| 范围 | 实际证据 |
| --- | --- |
| 创建／空点／Escape／Alt复制／组移动／UndoRedo／像素隔离 | 完整slice-check1×／2×通过；预览栏遮挡夹具已定位并修正，生产命中保持 |
| 重复视图创建／移动／复制／柄缩放／失去按钮取消 | 原完整循环断言保留并通过 |
| 旋转／镜像光标、捕获后视口外光标 | 原完整循环通过；创建光标按实际偏好核对 |
| 重复／夹紧样本不重绘、192项优化轮廓与原线性结果逐像素一致 | 原检查通过，未替换已有性能方案 |
| 属性／自动切片实际窗口全部字段、预览及Cancel／Apply | 四个真实popup流程及单次metadata历史、UndoRedo通过 |
| 工程JSON数字转换及ID trim／跳过／去重 | 实际旧代码生成144容器，manifest／editable／native-recovery往返全部通过 |
| 旧版与既有模型 | canvas-box-drag4项、document-slices通过；只检查实际相关范围 |
| 图像 | 已查看2×切片主画布、属性与自动切片实际Display图，控件无重叠 |

日志：`slice-module-cursor-validation.json`（1×5.66秒／2×5.97秒）、`slice-module-reader-final-ui-validation.json`（最后正式程序2×5.84秒）、`slice-module-reader-final-validation.log`。最后生产构建为`slice-module-reader-build.log`，后续仅测试CLI构建`slice-module-reader-cli-build.log`，均exit0且全部句柄终止。

来源1139文件／证据快照与diff检查通过；strict仍exit1保留其它模块缺口。旧记录所列JSON切片强制转换缺口由上述证据关闭；不推导全软件、所有输入硬件或所有资源预算极限已经验收。没有发布、版本修改或用户数据清理。
