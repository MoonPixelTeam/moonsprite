# 修饰键尺寸本地预览与跨会话收尾（2026-11-27）

来源是实际 `canvas-brush-size-update.ts`、对应21项测试、`canvas-pointer-move.ts` 和 `useCanvasBrushOverlay.ts`。旧PendingSize绑定documentId/tool/gesture/canvas，捕获keyup/keydown/pointerdown/pointerup/blur及画布leave/cancel时先提交仍有效预览；目标工具、文档或画布失效时丢弃。无按键横向移动的铅笔/橡皮/line（含curve）固定使用本地预览；smooth/selection-brush/liquify按实际覆盖预览能力选择。airbrush与按下拖动的queue调用使用非本地路径，不能一起改成取消回滚。

原生此前为轻量预览直接修改运行时尺寸，仅普通尺寸把磁盘写入延后250ms；smooth/liquify分支直接保存。Editor持有的手势起点和待写标记没有在程序化切换会话前清理，新文档可能接到旧起点，延后保存也会读取新活动工具。工具切换时旧本地预览还会进入源工具配置缓存，与旧版的失效丢弃不同。

本轮保留既有原生轻量内存/局部重绘适配，不重建浏览器rAF或全局React状态。使用既有Widget Property机制记录本次本地预览的源身份、工具和弱会话回滚闭包；闭包仅恢复尺寸字段，文档被替换或销毁时不写入新对象。源工具失效在布局同步工具缓存之前恢复；程序化会话切换在活动owner改变前恢复并清理手势。普通滚轮/非本地尺寸已有待写先在源会话中保存，避免延后任务读取另一会话。

仍有效的本地预览在真实输入处理及修饰键释放过滤器之前提交，保持旧捕获监听器的顺序。离开画布也在canvasOwnsPointer早退前完成提交与清理。提交后下一次移动可记录新的未提交段；停止条件切到非本地模式时先提交已有本地段。smooth/liquify的本地预览不提前写偏好，提交时仍走原对应保存函数。airbrush和按下拖动保持原非本地更新，数值/反转/位移公式、像素算法及撤销历史不变。

现有实际快捷输入诊断增加六工具族本地预览→程序化换工具丢弃、key-up提交、画布leave提交和跨会话丢弃，核对原运行值/配置缓存、手势及待写标记。用户保持桌面停止，这些只编译，不能视作运行通过，也不据此关闭所有预览/滚轮组合、捕获或多DPI验收。

旧版完整canvas-brush-size-update测试21项通过，9.30秒（测试体200ms），日志 `build/modifier-size-preview-legacy-test.log`。来源1274、编辑器754、架构754源码/310目标和差异检查通过。首次构建仅新增诊断使用未定义kKeyF14失败，已改框架现有kKeyF12，失败日志 `build/modifier-size-preview-build.log` 保留。最终Release结果补记如下。整体迁移未完成。

最终正式Release构建退出0，日志 `build/modifier-size-preview-final-build.log`，包含新预览状态与实际编辑器诊断。唯一正式exe `build/Release/moonsprite-native.exe` SHA256：`37A4E7AEDA5AB0C28785AA62BA783F6B1ED593C4DBFF6B187F648E56AC45174D`。未启动程序、窗口或CUA，未访问真实用户设置/工程/恢复/剪贴板或删除数据。
