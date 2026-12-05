# 精灵表导入模块迁移（2026-11-23）

## 范围与实际来源

承接文件、当前文档和当前选区的精灵表导入。当前文档／选区入口原本已存在；首页没有文档时禁用不构成功能缺失。

- `legacy/src/renderer/src/components/dialogs/SpriteSheetImportDialog.tsx`：字段、四种布局、自动行列数、参数记忆、选择源与提交。
- `legacy/src/renderer/src/components/dialogs/SpriteSheetImportPreview.tsx`：冻结选区、异步合成、缩放锚点、平移、切片拖动、取消和关闭。
- `legacy/src/renderer/src/core/sprite-sheet-import.ts`、`store/workspace-sprite-sheet-import.ts`：计划、合成、资源及结构事务。
- `legacy/src/renderer/src/components/NumberInput.tsx`：数值草稿、表达式、步进与值未改变时不触发提交回调。

原生复用 `editor_sheet_import.cpp`、`sprite_sheet_import.cpp`、`sheet_import_preview.h`、`sheet_import_preview_model.h`、`sheet_import_task.*`。不引入浏览器兼容层。

## 本模块接线及发现的差异

八个字段接入共享 PixelEntry 数值草稿、表达式、步进与单位；布局复用 PixelDropdown。提交前结束活动数值草稿；关闭时释放标签数值拖动捕获。

源文档的浮动粘贴允许打开／取消导入，实际提交才复用既有浮动事务；选区以打开时的快照为准。文件选择取消不改变源、参数或视图；失败恢复原源和草稿；成功换源按文档身份重置。

共享数值组件原来无条件调用 deferredCommit，会把未改动的派生列数反算为新宽度，例如拖动宽19后打开并取消文件选择会变成21。现按旧 NumberInput 仅在规范化后的值改变或混合状态时调用；原宽19断言保留。

预览不再使用过时的32768边长拒绝，沿用共享画布准入和既有256MiB预览工作预算。超宽像素绘制从 CanvasRenderer 既有可见源重定位算法提取为 `drawVirtualRgbaSurface`；普通缓存／GPU路径保留，不上传第二份图片。

真实2×画面发现主预览栏四个子按钮独立重绘时覆盖导入模态窗口。修复复用现有 DialogBackground 合成及模态输入策略，保留四个按钮的素材和行为；不能靠隐藏预览偏好规避。

## 当前验证证据

- `build/sheet-import-legacy-module-tests.log`：旧版核心／Dialog／Preview，17项通过。
- `build/sheet-import-module-core-validation.json`：216个实际旧拖动／取消样本及缩放锚点；96个瓦片／自由瓦片导入；80个实际旧构建、40个计划和大图撤销／保存重开，均退出0。
- `build/sheet-import-equality-ui-validation.json`：导入1×／2×及受共享宽图绘制影响的新建精灵表2×，均退出0。
- `build/sheet-import-numeric-consumers-validation.json`：共享数值与动态面板2×，均退出0。

遮挡修复的唯一正式构建 `build/sheet-import-modal-occlusion-build.log` 已成功；`build/sheet-import-occlusion-validation.json` 导入1×／2×及普通预览栏2×均退出0，包含子按钮独立重绘的真实Display像素对照。已查看实际2×画面 `build/Release/sheet-import-preview-occlusion-fixed.png`，四个遮挡按钮已消失。

超宽预览装饰已移除位置和尺寸的独立100000000截断：保留double世界坐标，将实际边框条带／手柄与视口求交后再转绘制坐标，普通1px边框及手柄位置不变。现有524288×1用例提高到256×，增加末端黑框／白框／源像素连续三个位置的实际渲染检查。`build/sheet-import-visible-border-build.log` 最终正式构建退出0；`build/sheet-import-visible-border-validation.json` 的导入1×／2×及宽图新建精灵表2×全部退出0。最终模态画面 `build/Release/sheet-import-preview-final.png` 和256×末端画面 `build/Release/sheet-import-wide-owned/last-pixel-2-final.png` 已查看，源像素与黑白边框正确，未见主预览操作遮挡。所有本轮构建／运行句柄已终止。

## 验收边界

来源覆盖不是行为等价证明，自动检查不是全软件人工验收。原生资源预算、硬件／系统差异和全软件替换验收继续单独登记；整体迁移保持 INCOMPLETE。


## 功能—证据收口

| 登记路径 | 验收依据 |
| --- | --- |
| 文件／当前文档／当前选区入口及可用条件 | 正式导入流程与既有入口断言；不把首页无文档禁用当成全局禁用 |
| 四种布局、原点、宽高、间距、行列、包含不完整单元格 | 旧版17项；原生40计划／80构建；正式字段、布局与派生行列断言 |
| 数值草稿、算式、步进、派生值不变、提交焦点 | 正式双倍率导入及共享数值／动态消费者检查，保留19px取消选择断言 |
| 参数记忆、换源成功／取消／失败与同源身份 | 正式导入源替换及失败恢复检查；原参数／视图／标签数断言保留 |
| 拖动切片／边缘／间距、平移、锚点缩放、适合、取消／失焦 | 216个实际旧版模型样本与正式指针／捕获／界面字段同步检查 |
| 异步合成、关闭／换代取消、冻结选区、局部重绘 | 正式导入检查，包含source revision／composites／uploads／panelFullRefreshes断言 |
| 浮动粘贴打开／取消／提交时机 | 正式文档及选区真实菜单路径；取消保留，提交采用粘贴和结构两事务；像素与Undo／Redo检查 |
| 索引色、瓦片／自由瓦片资源与结构安装 | 96个旧版导入对照及正式特殊资源／索引预览／撤销重做检查 |
| 超宽准入、预览、实际导入／撤销重做、末端边框 | 524288×1两帧，256×末端源像素与黑白边框逐位置检查，双倍率通过 |
| 模态遮挡与受影响共享消费者 | 独立重绘底层四按钮的Display像素比较；普通预览栏2×；宽图新建精灵表2× |

本模块以上已登记功能路径完成迁移及定向验收；不把固定原生资源预算、所有设备／格式极限或全软件组合替换宣称为已等价。旧失败日志作为问题证据保留，最终结果以具名validation JSON为准。
