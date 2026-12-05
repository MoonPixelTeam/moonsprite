# 文字选区删除与剪切（2026-11-23）

状态：本轮已登记文字选区删除／剪切事务核对与修复完成；整体INCOMPLETE。

直接证据：workspace-commands-selection-effects.ts::deleteSelection、workspace-commands-clipboard.ts::cutSelection、workspace-commands-history.ts::commitPixelEdit、core/history.ts及text-raster.ts。初读clearSelection没有特殊类型拒绝，但真实Store提交会拒绝文字层，因此没有浮动时Delete最终无变化；Cut复制像素并结束选区，文字保持可编辑。不得根据底层函数局部读数移除现有文字拒绝。

已有选择浮动时，Delete先确认文字变换，再尝试删除，最终保留确认的文字内容；Cut先复制浮动内容、取消浮动，再尝试删除，结束选区。原生顺序已有对应实现。

本轮实际旧版24组：小／满表面×根／链接Cel×无浮动／移动浮动／复制浮动×Delete／Cut，观察操作前／后／结束／Undo／Redo，记录像素、选区、历史、文字transform、链接及表面。无新增历史时不撤销无关的创建文字记录。首夹具漏writeClipboardImage桥接模拟导致失败，补齐只返回成功的剪贴板桥，不改变业务逻辑。文件保存在native/build/text-delete-owned。

实际比较发现4项小表面直接浮动确认Undo差异：未执行尺寸命令时，旧文字源仍是未扩容的原始Cel，而原生恢复了扩展预览。沿用既有独立文字源字段保存初始源；文档命令成功后更新源同步状态，图像任务保留独立重采样源。确认时几何相同用当前还原表面，几何不同用独立源。中间无条件采用命令后未还原源导致24项前轮回归失败，已修正并保留输出；不是通过删除断言接受差异。

最终24组120状态、前轮128组文字640状态及32组自由瓦片160状态全部通过，文字路径包含真实保存重开。未修改文字删除／剪切既有拒绝语义，没有新界面、素材、版本或用户数据清理。


最终唯一正式Release构建 `text-selection-delete-final-build.log` 成功。标准CTest真实旧fixture11.34秒、24组120状态0.32秒，总11.73秒通过。128组文字／32组自由源回归通过；文字路径结束／Undo／Redo含实际工程重开比较。来源1142文件／证据快照与diff检查通过，strict仍按整体缺口失败。

本轮未改UI，不重复前轮完整173秒文字窗口回归；无新增窗口或人工图像验收。没有选区的编辑菜单Delete由旧workspace-delete转到整层或显式时间轴删除，仍由对应领域入口承接，本轮没有把像素命令改成层删除。多目标特殊层跳过规则保持原样。无版本发布／外部工程／用户数据清理或live构建。
