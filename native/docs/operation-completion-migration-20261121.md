# 原生操作完成通知核对与补齐（2026-11-21）

状态：现有通知核对、自由瓦片遗漏修复及正式JS定向验证通过；整体迁移仍未完成。

## 已有实现与实际来源

本轮首先核对 current native_extension_bridge.h 与所有调用方。绘制、填充、取色及导出完成通知已经有生产接线，早期迁移记录中的“尚待接线”不能代表当前状态。沿用已有事件发布／授权／QuickJS订阅与缓存，不另造分发器。

旧版 workspace-recording.ts 仅在 activity.stroke 且 kind=edit 时发布 drawing.completed 或 fill.completed，detail.tool 为session.tool。canvas-input-stroke 的普通笔画、柔化、喷枪、液化传入stroke activity；canvas-input-fill 的桶填充和菜单填充另有显式 fill.completed。普通形状、渐变和魔术橡皮擦的对应 commitPixelEdit 未传stroke activity，不能根据“画面发生变化”擅自新增这些完成通知。原生既有分支与该范围核对，不改变旧版通知范围。

自由瓦片 workspace-commands-free-tile.ts 的 commitFreeTilePlacement 在placementChanged时调用recordDocumentOperation({stroke:true})；canvas-input-free-tile.ts 的实例放置／擦除／移动都使用该提交。原生 processFreeTileInput 的鼠标松开此前只提交事务而没有通知。本轮在真实commit返回true后调用既有publishNativeStroke，保留当前工具类别及工程身份。取消、未改变实例和错误分支不发送。原始资源像素不变并不代表没有完成操作，实例放置同样属于旧版stroke activity。

导出沿用成功写盘后发送export-complete的既有路径，格式与发起工程身份由现有代码保存；批量任务取消／失败不发送成功通知。取色沿用原有完成边界，色板／画布／预览／参考图入口和取消已有实际JS检查，未把每次拖动预览改成完成通知。

## 定向验证

扩展既有 --script-entry-check --operation-events-only 的实际QuickJS/storage用例：实例放置成功只发一次并保留实例／历史；Escape取消不发；擦除成功发送eraser类别；再次空白擦除不发。使用文件作为父路径制造真实导出写盘失败，确认没有完成事件或作品历史改动。既有笔画、填充、取色、历史保存、导出成功／取消和扩展拖入／窗口生命周期用例保留。复用现有入口，不新增同义测试目标或全量回归。

完成后记录正式构建、真实进程结果与来源检查；这不是整个扩展领域或物理桌面验收完成声明。


## 自由瓦片源编辑的区别

进一步对照 useCanvasTileTarget.ts 的 commitFreeTileSourceDrag 和 useCanvasShapeCommit.ts：自由瓦片源的形状、直线、多边形、曲线与渐变均走专用源事务，该事务携带stroke activity。这与普通像素图层的同名工具不同。原生现有源提交路径未发送该事件，本轮在形状松开、多边形完成、曲线完成和渐变应用的成功提交处补齐；仅限free-tile图层且没有活动蒙版，不扩大普通形状／渐变通知。现有publishNativeStroke继续按旧版工具类别将fill渐变发送为fill.completed。原有源画笔／Shift连线等通知不重复添加。

真实JS夹具增加源渐变实际applyGradientGesture和矩形真实鼠标松开，接收相应fill／drawing完成事件；原有绘制内容与事务算法没有更改。实例放置／擦除检查也继续通过。此前“普通形状不发送”的说明仅适用于普通图层，不能用于排除自由源事务。

## 最终结果

唯一正式Release最终构建退出0（operation-source-completion-build.log）。--script-entry-check --operation-events-only 实际进程退出0，覆盖新增实例／源编辑通知、成功／取消／空操作／文件系统导出失败，以及原有实际QuickJS事件、历史保存、取色面板、导出成功／取消、扩展拖入与表单生命周期。第一阶段operation-completion-module-build及正式入口也曾退出0，随后补齐源形状／渐变分支，没有将第一阶段通过冒充最后结果。

受影响 --gradient-shape-check 与 free-source-preview 实际入口退出均0。来源1084文件及快照、架构653源码／290目标、编辑器边界及diff通过。无新测试目标、全量回归、图形修改、版本修改、发布或用户数据清理。本轮未做新增截图、物理鼠标／数位笔、多显示器／DPI或长期替换验收；未逐一人工操作所有格式的导出窗口，不以代表性导出事件链宣称全格式验收完成。
