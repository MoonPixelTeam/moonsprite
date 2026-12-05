# 工程资源后台复核（2026-11-27）

需求静态检查build-inventory.mjs --check通过：57条需求、756入口候选、671原始证据、31来源。这只证明静态台账一致，不证明产品完成。

重建当前project-save-tests、tilemap-project-tests、free-tile-project-tests成功，日志build/project-resource-acceptance-build.log。初次CTest中project-save通过1.43秒、tilemap-project通过1.56秒；free-tile-project在offsetSharedResourceTransactions的mode3/action1/link0/offset0失败。

核对实际legacy/components/canvas-render-shape-preview.ts：形状拖动调用drawShapeContourPreview(unboundedShapePreview(...))，是独立轮廓反馈；提交共享瓦片资源会改变同资源其它实例，不能要求轮廓画面与最终资源呈现逐像素相等。实际旧canvas-unbounded-preview.test.ts 14/14通过（4.97秒）。原生document_shape.cpp已有同样的独立预览/权威候选处理，因此本轮不修改生产逻辑。

修正测试仅对gradient保留预览与提交完全相等断言；形状仍执行取消、再次开始、成功提交及后续完整资源缓存一致、无关自由图层隔离、共享拓扑、单条历史、Undo/Redo和普通/恢复工程重开检查。重建成功，日志build/free-tile-contour-contract-build.log；完整free-tile-project通过41.69秒，CTest总41.77秒。来源覆盖1277及快照、定向diff检查通过。

此轮只有测试与证据变更，不重建正式程序。用户桌面操作仍停止，未启动窗口或访问用户作品。上述分项测试不证明FS-005要求的共享cel/组蒙版/Tilemap/画布外内容单一组合样本已验收；该组合及整体迁移仍未完成。

## FS-005 单一组合样本

新增checkCombinedResourceArchive，使用同一Document同时包含组内网格瓦片图层、两帧canonical linked Cel、两帧共享组蒙版和负原点(-1,-1)的完整瓦片缓存。普通工程与恢复编码分别经readProjectManifest/prepareEditableImport/createEditableDocument打开，再编码重开第二次。逐项比较组归属、canonical Cel身份/链接、网格尺寸和引用、tileset身份/原像素、蒙版共享身份及像素、各帧扩展区域(-2,-2,9,7)合成画面；检查打开无历史/dirty，编码不改变源修订与历史。

首次编译发现CelData未定义整体相等运算，测试改为显式比较尺寸和cells；失败日志build/combined-resource-archive-build.log保留。重建build/combined-resource-archive-rebuild.log退出0；完整tilemap-project通过1.77秒，CTest总1.83秒。生产代码与正式程序未改，未启动桌面。

该结果补齐本记录此前尚缺的单一组合后台往返证据。它不验证原生文件选择器/实际桌面交互，也不穷尽FS-005全部旧版本/损坏输入/录像组合；完整需求和整体迁移仍未完成。

## FS-007 精灵表组合布局

现有切片/重复/空帧样本过滤后仅剩一项，不能证明行列布局。新增同一2×1动画含具名切片、链接重复帧、空帧及三个不同颜色帧，裁切后启用ignoreEmpty/mergeDuplicates，分别以两列Rows和两行Columns编码，逐像素比较三色排列和透明补位；检查源活动帧、revision、历史及dirty不变。来源为legacy/core/sprite-sheet.ts的resolveSpriteSheetArea/filterSpriteSheetItems及布局逻辑。

sprite-sheet-tests构建退出0，日志build/sheet-combined-layout-build.log；完整sprite-sheet后台CTest通过0.08秒（总0.15秒）。仅测试和证据变更，无生产改动或正式程序重建。此结果补齐AC-FS-007组合行列输出证据，实际取消预览、窗口/视图恢复仍未运行验收，整体迁移未完成。

## FS-002 文件打开后台路径

核对现有gif_open_test.cpp：两帧GIF像素/时长、真实文件签名优先于六类后缀、原生工程往返、损坏GIF拒绝、动画序列事务拒绝以及源文件保持。aseprite_io_test.cpp已有正负cel偏移、linked owner隔离、帧属性与截断输入拒绝等检查。这些为实际解码/编码后台路径，不是原生拖入手势。

重建gif-open-tests及aseprite-io-tests退出0，日志build/file-open-acceptance-build.log。定向CTest gif-open通过0.54秒、aseprite-io通过0.38秒，2/2通过，总0.98秒。本轮未改生产代码或测试，没有重建正式程序，也未启动桌面。AC-FS-002实际重复拖入和窗口错误提示仍未运行验收；上述通过不代表完整FS-002或整体迁移完成。

## FS-006 备份回溯后台路径

当前project_save_test.cpp已有真实保存两版→列出旧版备份→解码旧版→rollbackProject→Undo/Redo的完整后台路径；断言运行时身份、工程ID/名称、来源路径保留，单条历史及dirty正确，原磁盘新版本不被回档自动覆盖，活动编辑拒绝回档。另覆盖禁用备份和Unicode备份发现。document_recording_binding_test.cpp验证回档/Undo/Redo恢复录像设置的回调顺序，复制不继承绑定、移动保留绑定和显式解绑。

重建project-save-tests及document-recording-binding-tests退出0，日志build/rollback-background-acceptance-build.log。定向CTest project-save通过0.91秒、document-recording-binding通过0.03秒，2/2通过，总0.99秒。没有新生产或测试变更，不重建正式程序。实际回档选择器、错误重试与窗口操作未运行；双恢复/应用退出组合和真实满盘仍按既有边界开放，整体迁移未完成。

## DR-006 径向渐变几何

按实际legacy/core/gradient.test.ts的椭圆、旋转和退化轴断言，补齐原生GradientSampler的(0,0)/(8,4)中心(4,2)、两轴端点(8,2)/(4,4)，90度旋转半径中点/端点，以及零高度轴的中心/端点/离轴检查。现有Alt旋转与释放保持几何、抖动行采样检查保留。

project-save-tests构建退出0，日志build/radial-contract-build.log；完整project-save通过1.00秒（CTest总1.07秒）。仅测试/来源/文档变更，没有修改生产或重建正式程序。该结果证明指定采样几何，不代替工具指针操作、预览确认取消或完整DR-006验收；桌面保持停止，整体迁移未完成。


## FS-005 组合工程中的共享蒙版编辑

同一组合工程从普通/恢复两条编码打开后，选择第二帧共享组蒙版，执行笔画取消及提交、Undo/Redo，再编码重开。检查取消不增历史且完整基线恢复，提交只增一条历史，两帧解析至同一蒙版身份，重做恢复像素；编辑后保存重开保持共享关系、瓦片资源字节与负原点，各帧画布外区域合成与编辑后文档一致。

测试目标构建退出0（build/combined-mask-edit-build.log）；完整tilemap-project通过2.26秒、CTest总2.34秒（build/combined-mask-edit-ctest.log）。仅测试和证据变更，未改生产代码或重建正式程序。该结果补齐组合样本中共享蒙版编辑/取消/历史/保存维度，不等于完整FS-005损坏输入、旧版本、录像或桌面验收。桌面操作继续停止。
