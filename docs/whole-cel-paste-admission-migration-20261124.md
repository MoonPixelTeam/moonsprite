# 整 Cel 粘贴的选区与独立网格（2026-11-24）

## 实际旧版证据

workspace-commands-animation-cel-clipboard.ts 的 pasteAnimationCels 按来源selectionOnly分流，整Cel路径不因目标已有像素选区而拒绝，也不清除该选区。workspace-animation-cel-target.ts 克隆来源的tilemap数据；tilemap-document.ts的目标解析检查Cel自身网格与表面，不要求它等于图层默认瓦片集尺寸。

使用原有store执行三个实际旧版场景：同工程/跨工程目标已有选区、跨工程目标默认瓦片尺寸不同。三个场景全部通过（14.65秒），验证一次历史、保留选区、无pendingPaste及Undo/Redo。临时测试在逐字节核对后移除，原始测试文本和证据保存在native/build/cel-selection-admission-legacy*；未改写任何旧版源码或固定哈希。

## 原生修复

原生已允许目标存在选区时粘贴整Cel，因此两处旧测试的拒绝断言过时；替换为正向准入、选区/资源/历史/结构及工程往返检查。来源selectionOnly载荷与整Cel保持区分，未放开网格目标的像素选区载荷。

进一步检查发现实际缺口：Timeline和工程读取校验强制Cel网格等于图层默认瓦片集尺寸。现只移除这项不属于旧版的限制。继续校验正数/面积预算/格数，且每个非空格引用的真实瓦片集尺寸、ID和旋转仍须匹配；专门的损坏引用负例仍拒绝。保留来源Cel网格和目标图层默认资源，无缩放、无改写资源身份。

## 验证

最终唯一正式Release与tilemap-project-tests构建通过；完整tilemap-project CTest通过（1.93秒），完整正式--tileset-management-check通过（15.4541817秒）。覆盖选区下整Cel粘贴、不同默认网格、保存重开、撤销重做及原有管理/绘制/选择/剪贴板检查。上一轮登记的两个准入失败现已关闭，2MiB测试栈溢出已由前轮调整8MiB解决。

来源1161文件及快照、diff通过；strict仍因其它领域缺口退出1。无新增人工截图，不以该检查宣布所有瓦片编辑组合或全软件迁移完成。
