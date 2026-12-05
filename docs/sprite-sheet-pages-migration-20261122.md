# 精灵表完整页面迁移（进行中）

来源：`legacy/src/renderer/src/components/dialogs/SpriteSheetExportDialog.tsx`、`platform/export-location.ts`、`core/document-files.ts`、`core/sprite-sheet.ts`、`store/document-file-service.ts`、`store/workspace-commands-session.ts` 和 `src-tauri/src/platform_paths.rs`。

## 当前实现

布局／精灵／输出三个页面；布局分段选择、约束输入、合并重复和忽略空帧；区域、图层、帧和独立拆分复选框；文件开关、导出后打开、160字符名称和共享位置选择菜单。名称／目录为独立草稿，输出切换不重算预览，默认不启用预览。PNG沿用原子写入，名称按旧版已知扩展名与禁用字符规则处理，Unicode空白复用javascriptTrim。

选择图层包含现有Document::selectedLayerIdsWithGroups展开的组内图层；可见范围用有效祖先可见性。按旧renderSpriteSheetFrame，隔离层时开启相关祖先组，部分隔离关闭层和组剪贴蒙版，全部选择保留剪贴蒙版。原生合成器、图层顺序和像素算法继续复用。

## 已执行证据

- `sprite-sheet-pages-final-build.log` 首次完整Release成功；先前首构建C2562是高度计算接入位置错误，已修正，未带入成功产物。
- `sprite-sheet-scope-build.log` 范围修正后正式程序与核心测试构建成功。
- `sprite-sheet-pages-validation.json` 五项退出0：新建1×/2×、实际导出并打开1×/2×、quick-command2×（含页面动画和输入归属）。保留原源文档像素／历史／身份隔离、取消、失败、自动编码检查。
- `sprite-sheet-tests` 退出0，包含新祖先可见性／有效可见范围／部分与完整隔离剪贴检查。首次新增底层剪贴夹具预期错误，改用有色上层／透明下层的明确夹具；生产实现未因夹具更改。
- 2× layout/output图已查看，无重叠；sprite图抓到交换后黑缓冲区，不能据此声称三页全部视觉通过。

## 当前构建与剩余

最终 `sprite-sheet-default-directory-build.log` 正式Release构建成功，session35848已终止。`sprite-sheet-default-directory-validation.json` 中新建／导出各1×/2×四项均exit0，未重跑未变化的核心与动画组合。2×最终合成帧 `build/sheet-pages-ui-owned/24236-122618234/layout.png`、`24236-122618500/sprite.png`、`24236-122618703/output.png` 已查看，三页无重叠、默认exports路径可见。旧黑帧截图保留为错误采集点证据，不算产品页面。所有本轮构建与运行句柄均已终止。

完整模块仍INCOMPLETE：旧版预览使用临时文档标签、80ms防抖、代际取消和关闭恢复；现有原生仍是内嵌预览和旧40ms轮询。后续可复用PreviewTask、DocumentSnapshot、RecoverySession::suppressed、现有addProject/restoreProject，必须先完成线程／生命周期隔离，不能以目前三页控件或内嵌图替代。单文件冲突的旧重命名选项及完整输出工作线程也仍需核对。


## 预览、生成与导出生命周期收拢（最新）

旧版 SpriteSheetExportDialog／workspace-commands-session 的临时文档逻辑已承接：80ms防抖，复用PreviewTask单运行／最新待办／代际取消和DocumentSnapshot分段快照，不复制撤销历史；worker不保留UI或live Document。生成清洁的临时文档，设置RecoverySession::suppressed；替换保留视图及像素／自定义网格，关闭／失败／迟到结果清除仅属于当前预览的文档，恢复源文档。输出字段和页面切换不重算预览。

生成新文档及PNG文件输出均从源文档快照后台执行，操作期禁用提交／关闭／编辑；错误保留对话框并恢复控件，输出仍为PNG自动编码和原子写入。复用已有冲突规划器与原生菜单，单文件仅覆盖／重命名／取消。导出后打开失败保留原对话框、已有文件和源文档；扩展完成事件及成功音只在整次操作成功后发出。

四个来源／范围控件改为共享PixelDropdown；数值复用PixelEntry deferredNumeric、表达式过滤、步进和标签拖动，输入草稿不实时提交，回车／失焦／表单确认提交，步进即时生效。按原参数保留1..16384与选区尺寸..262144及px后缀。原提示文本复用TooltipManager，导出图标复用已转换原素材，本轮只补运行时加载登记。

### 最终证据

- `sprite-sheet-number-contract-build.log` 正式Release成功；`sprite-sheet-lifecycle-final-validation.json` 五项全部exit0：新建1×/2×、导出并打开1×/2×、quick-command2×。真实菜单取消／重命名／覆盖、预览开启时按源选区导出、打开失败保留对话框和控件恢复均通过。
- 新建检查含默认关闭预览、80ms前不启动、快速重定向合并、替换仅保留一个临时页、视图／网格保留、取消防抖及正在运行worker不迟到发布、失败关闭并恢复、源像素／历史／revision／身份隔离、数值草稿与算式确认，以及原新建元数据／大图边界断言。
- 核心`sprite-sheet-tests`通过，包含祖先可见／隔离剪贴与丢失选区回退画布；其生产核心未被最后图标登记改动，未重复无关测试。
- `sprite-sheet-export-icon-build.log`正式Release成功；图标登记后受影响的新建1×/2×均exit0（`sprite-sheet-export-icon-validation.json`）。已查看最终2×输出页 `build/sheet-pages-ui-owned/45776-124497031/output.png`，原export图标可见，正文／操作区无重叠。原生下拉框三页图也已核对。
- 所有本批构建与运行句柄均已终止。没有发布、版本变更、提交生成物或数据清理。

## 尚未关闭的真实差异：共享画布准入

直接运行实际legacy `createSpriteSheetDocument`，保留源码SHA256的 `build/sprite-sheet-legacy-range-oracle.json` 证明32768×1、32770×1、262144×1均能生成，最后一例仅1MiB像素。原生精灵表栅格计算并未要求32768坐标上限，但`Document`构造／`fromSpriteSheetRaster`及导入准入仍拒绝更宽结果。因此本模块仍为INCOMPLETE，不能把旧smoke的32770失败断言当成legacy期望，也不能只绕开新建工厂而留下PNG自动打开／工程重开失败。下一步继续同模块，核对共享文档／图片／工程准入和渲染／存储边界，使这些小内存宽图能够生成、导出、打开并重开，再用实际legacy对照更新验收。既有总像素预算和未知跨功能限制须明确记录，不能据此宣布全量等价。


## 宽／长图准入修正（当前源码，待验收）

实际legacy对照已扩为两轴各32768、32770、262144共六例，首像素RGBA17/34/51/255及像素长度正确，源码SHA256保存在原oracle。共享准入增加独立editableRasterMaxSide262144；现有创建对话框的importedImageMaxSide32768保留，64Mi像素／256MiB预算保留。Document构造、图片来源、工程编码和工程导入统一调用同一谓词，PSD／ASE等格式自身上限不动。

替换旧32770拒绝断言为原生生成成功，另加固定宽262144生成／边缘绘制撤销重做／最大缩放最终合成帧像素；预算失败用262144×257在分配前失败并保持源状态。PNG自动打开的实际GUI流程也使用262144宽选区精灵表。large-image-import新增32770/262144宽／长条PNG和工程往返及末端编辑；既有格式／预算／溢出保护继续保留，仅把不再非法的32769边界换成262145。

当前唯一构建：`sprite-sheet-wide-admission-build.log`，session59893，仍在编译；没有在编译期间继续改源码。待构建结束后先执行准备好的核心及GUI用例，不能提前宣称通过。`build/add-sheet-range-core-owned.py`仅是尚未应用的核心两轴生成对照检查补丁，须等当前构建终止后应用并单独构建sprite-sheet-tests；不重跑旧UI分支。超过262144的自动排版结果、全局坐标能力与更大总面积仍需继续对照，未据本阶段缩小整体迁移目标或宣布所有范围等价。


## 2026-11-23 宽图验证完成与自动布局边界复核（最新权威状态）

此前“session59893仍在编译／核心补丁尚未应用”已过时。首次构建已产出正式程序，随后large-image-import-tests因原目标缺少zlib头依赖失败；现已在既有目标显式链接zlibstatic。核心两轴补丁已应用，不应重复执行。`sprite-sheet-wide-core-build.log`和`sprite-sheet-wide-display-fixture-build.log`均已成功终止，无本轮live构建。

- `build/sprite-sheet-wide-core-validation.json`四项全部exit0：大图导入64组合（含32770／262144两轴PNG／工程往返、末端编辑撤销重做）、resize、精灵表导入96例及80生成／40规划、核心精灵表生成。
- `build/sprite-sheet-wide-ui-final-validation.json`四项全部exit0：新建与导出后打开各1×／2×。保留262144宽图末端编辑及最大64倍缩放真实合成颜色0xffabcdef断言、超预算失败原子性。旧`sprite-sheet-wide-ui-validation.json`的2×失败仍保留；测试原先只隐藏previewPanel_控件，布局会根据previewPanelOpen_再次显示。夹具改为暂存／关闭实际flag并refresh，结束恢复；生产命中、绘制和颜色断言未放宽。实际像素／坐标和最终合成BMP位于`build/sheet-wide-ui-owned/`。

进一步直接运行真实legacy createSpriteSheetDocument：`build/sprite-sheet-legacy-automatic-range-oracle.json`记录源码SHA256、两帧首像素与第二帧起点，横排／竖排各262146和524288共四例成功，最大仅2MiB RGBA。262144因此只是固定尺寸输入框的上限，不能作为自动布局结果上限。原生buildSpriteSheetImage的整型／像素预算可容纳这四例，但Document::fromSpriteSheetRaster的共享editableRasterMaxSide仍会拒绝，PNG重开与工程重开同受限制，不能仅绕过生成工厂。

完整解决还须处理共用画布坐标：ProjectViewState::canvas为32位gfx::Rect；editor_panels.cpp::setCanvasZoom与初始布局把width×zoom×canvasBackingScale转为int，editor_canvas.cpp的旋转外包围与平铺偏移、滚动范围亦依赖该矩形，CanvasRenderer::draw目前直接把完整target交给绘制。现有64Mi像素预算允许64Mi×1，64倍缩放／2倍backing需要8589934592显示像素，超出int。只把准入常量改大不能证明全范围可编辑；下一改动须统一虚拟画布坐标和可见区域投影，保留缩放／旋转／滚动／命中语义，再扩大共用准入并沿用实际PNG／工程／最终合成检查。没有把极端样本测试替代整个范围证明，也没有将该技术差异视作用户批准的功能删减。

本模块及整体继续INCOMPLETE。覆盖表与早期scope有滞后，最新本节和实际验证结果优先；来源登记覆盖通过不表示功能等价。


## 2026-11-23 自动布局宽坐标、PNG与存储链路（最新）

本轮按真实旧版继续修复自动布局结果超过固定尺寸输入上限的差异，没有只放大准入常量。ProjectViewState与旋转／触控／主题／预览快照使用double虚拟画布边界；物理控件仍使用原整数矩形。平移取消起点、缩放锚点、旋转包围、主／分窗滚动条范围统一保留宽坐标，滚动条仅把过长区间映射到现有整数控件。网格由虚拟原点先计算可见源索引，再转本地屏幕坐标；受影响反馈绘制保留虚拟原点。

CanvasRenderer保留普通画布的原缓存／GPU绘制路径。超出精确坐标范围时，从同一个不可变缓存位图提取可见pixmap视图并归零源坐标，保留原nearest采样／透明合成；没有复制整幅像素或新建另一份上传缓存。棋盘格远原点按周期归约，原作品像素不改变。实际16908417×1、64倍zoom×2 backing的显示宽度2164277376已超过INT_MAX；双倍率末端颜色严格0xffabcdef、90度旋转后命中／最终合成颜色均通过。`build/sheet-wide-ui-owned/12908-131927906/last-pixel.png`已查看，来自最终Display合成。

共享准入去掉262144人为边长限制，侧边最大值由既有64Mi像素／256MiB单幅像素预算推出；创建对话框32768与PSD／ASE／WebP各自格式上限保留。旧版直接执行的自动横排／竖排两帧524288、固定列129×源131073→16908417×1以及PNG实际UPNG解码证据见四个oracle：sprite-sheet-legacy-automatic-range-oracle.json、sprite-sheet-legacy-padding-range-oracle.json、sprite-sheet-wide-png-legacy-oracle.json、sprite-sheet-16908417-png-legacy-oracle.json，均保留来源／文件哈希与首尾像素。

普通图片保留原WIC路径。实际WIC拒绝524288PNG，实际SkCodec拒绝16908417PNG，两次失败证据均保留。超出已验证WIC范围时复用已链接Skia PNG codec；若codec不接受该长边，则调用同一依赖已有libpng1.6逐行解码并显式设置软件准入边界。PNG调色板／灰度／tRNS／16bit转换／Adam7使用libpng自身接口，输出straightRGBA，不另写解码算法。低层opaque ABI声明逐项来自现有png.h；其配置头未随预编译包提供，因此没有假设内部结构。核对现有PNG Reference Library License2与Skia BSD许可，未引入新依赖。共享预算在解码分配前核对，读取前后头部一致性核对，错误路径保留堆所有权并释放部分解码状态。

固定尺寸字段在源宽超过262144时沿用旧NumberInput的Math.min(max,Math.max(min,next))优先顺序；共享PixelEntry提交／步进与表单一致，避免std::clamp在min>max时的前置条件违背。生成算法继续Math.max(source,requested)，不会裁掉宽源。实际524288源的草稿／步进与输出尺寸断言通过。

### 本轮真实验证与失败处理

- 正式程序sprite-sheet-virtual-canvas-cache-build、sampling-start-build、unbounded-side-build、wide-png-decode-build、wide-final-lifecycle-build、wide-png-limits-build均exit0。最后ownership-build正在构建，尚未按前一个程序的结果宣布最终代码验收。
- sprite-sheet-virtual-canvas-core-validation.json：原核心和网格2项exit0，新增超过int边界的平移／取消／缩放锚点与可见网格检查。
- sprite-sheet-unbounded-other-core-validation.json：resize、精灵表导入96实际旧例／80生成／40规划、核心524288两轴生成均exit0。
- sprite-sheet-unbounded-ui-validation.json：10项全部exit0，含新建／导出1×2×、设备／触控1×2×、旋转／预览／缩放／取色2×。
- sprite-sheet-wide-final-lifecycle-validation.json：4项全部exit0，新增16908417宽图最大zoom及90度最终合成、预览开启时按源选区输出524288PNG并真实自动打开。
- sprite-sheet-wide-png-limits-validation.json：68实际组合全部exit0，含32770／262144／524288／16908417两轴PNG与工程往返、末端编辑Undo／Redo、既有非法头／格式／总预算保护。64Mi×1仅准入／坐标算术检查，未做其完整作品运行压力验收。

初轮编译类型遗漏日志保留；已失败且受控终止的构建没有同时写源码。旋转初失败的真实hit记录证明测试点被DialogBackground<PreviewPanel>覆盖，测试暂关previewPanelOpen_／refresh并恢复后原捕获／取消断言通过；取色夹具同样要求无遮挡画布。快速取色文本门禁先滚动真实entry进已注册viewport再要求focus；缩放双向夹具从实际阶梯值开始，避免fit7不在旧阶梯表导致8→6。所有颜色／像素／历史／捕获断言保留，未改变生产门禁。

这关闭了已复现的262144边长人为限制及两层PNG解码阻断；没有据此认定全部legacy资源范围、全部PNG变体、全软件组合与长期桌面替换验收已完成。精灵表模块仍需最后完整性核对，整体INCOMPLETE；保持既有总预算的原生适配不等于无限资源等价。


2026-11-23本轮最终状态：sprite-sheet-wide-png-ownership-build.log唯一正式Release成功且所有构建／运行句柄已结束；最后ownership-core-validation68组合及ownership-ui-validation导出自动打开1×／2×全部exit0。更早final-lifecycle四项（新建最大zoom／90度与524288预览导出）以及10项受影响GUI、核心／网格与导入／resize检查均通过；最后仅所有权／文件头一致性变动，未重复无关检查。来源1137文件／快照与diff检查通过，strict继续因已登记整体缺口失败。本轮关闭已复现的自动布局262144准入、32位完整画布、WIC和SkCodec超长PNG阻断；保留64Mi像素预算与尚未证明的全范围／全PNG变体／整体替换边界，精灵表完整性核对与全软件迁移继续INCOMPLETE。无新模块、无发布／版本变更／提交生成物或用户数据清理。


## 2026-11-23 精灵表功能路径收口核对（最新）

本轮按实际SpriteSheetExportDialog、NumberInput、workspace-commands-session、sprite-sheet与文件服务核对。修正此前遗留的两个真实差异：

1. 固定宽高值须完整承接两阶段规范化：NumberInput的max优先之后，实际精灵表onValueChange再Math.max(selectedArea.width/height,round(value))。此前已保证生成不裁切，但524288源的字段会回显262144；现提交／步进及回显均恢复524288，输出也保持524288。对应输入/回显断言通过；不把先前错误字段当成旧版行为。
2. 旧App允许pendingPaste打开精灵表，Cancel原样保留；previewSpriteSheet只在80ms到期真正调用时提交当前源粘贴，exportSpriteSheet在选路径／重名／生成前提交。原生不再直接拒绝floating，通过原Document提交事务承接相同时机；其他活动操作仍遵守原门禁。真实菜单validateItem／Click可用，四条实际流程为直接取消、80ms前开关预览后取消、实际预览后取消、直接生成；源提交仅一次、源Undo／Redo、像素／页数／身份均通过。

| 已登记功能／契约 | 实现核对及运行证据 |
| --- | --- |
| 入口、默认值与重开重置 | 实际App/Menu/Dialog；原生真实菜单与默认Rows/None/4、visible/all/canvas、预览与文件／自动打开默认关闭检查 |
| 四布局、五约束、数值草稿／算式／步进／标签拖动 | 实际sprite-sheet metrics与NumberInput／对话框回调；既有核心、双倍率真实页面／宽源回显检查 |
| 画布／选区／切片、透明alpha、空帧／重复帧 | 源算法与同一原生compositor；AC-FS-007补真实named slice+重复+空帧组合，1×2尺寸／像素／history／revision一致 |
| 图层／组／可见／已选／剪贴及帧／循环段范围 | 源resolve/render/targets；既有祖先隔离／完整选中剪贴、selected fallback、reverse及split排列检查 |
| 拆图层／拆循环段及独立过滤 | 实际targets层优先／循环次序与stack纵向追加；既有核心单图透明补边／无多文件与无新框架 |
| 预览临时文档、80ms、异步快照／取消／迟到结果 | 真实source/session语义；原生双倍率生命周期含重定向、防抖取消、源隔离、替换保留view/grid、恢复抑制、失败关闭与源恢复 |
| 新文档结构／默认元数据／撤销隔离 | 实际createDocument('rgba')与sheet names；原生新文档单图层／单帧100ms、默认两色、无源文件／archive、dirty且无历史，原源保持 |
| 名称／目录／重名／PNG原子输出与异步工作 | 实际file-service/location/sanitize；真实native cancel/rename/overwrite菜单、成功路径记忆／usage、失败控件恢复与文件保留 |
| 自动打开、失败保留、完成音／扩展事件 | 实际workspace导出次序；已有完成服务专项与真实524288PNG预览源导出自动打开双倍率检查；打开失败不发完成事件／声音 |
| 自动布局长边、显示／编辑／PNG／工程链路 | 实际旧样本／UPNG与native68组合、16908417末端最大zoom>INT_MAX及90度最终合成／命中；详见前节 |
| 动画及原生组件／素材 | 原共享PixelDropdown／PixelEntry／Tooltip／原export素材及页面motion；既有quick-command与三页最终Display图证据 |

本轮唯一正式Release `sprite-sheet-module-contract-build.log`成功，所有构建句柄已终止。`sprite-sheet-module-contract-validation.json`新建1×／2×及输出2×三项全部exit0，包含上述四条floating路径及原来的宽图／90度／预览取消／失败断言；`sprite-sheet-module-core-validation.json`核心exit0。未重复未变的68组合与其它软件回归。实际未改的legacy核心／页面两文件10tests通过；文件服务／完成声音两文件只筛选sprite-sheet相关14tests通过，23项无关跳过，日志分别为`sprite-sheet-legacy-module-tests.log`和`sprite-sheet-legacy-services-tests.log`。

结论按证据范围区分：精灵表以上已登记功能路径的本轮迁移与定向验收已收口，没有继续保留“内嵌预览／未接worker／floating入口拒绝”等过时待办。仍不声明全软件等价或无限资源兼容；既有64Mi像素预算、编解码格式上限、全PNG变体／最大预算压力、多设备及全软件长期组合验收仍明确保留。整体allLegacyAligned=false／strict失败不改，也不把文件计数当功能百分比。
