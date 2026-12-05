# 替色历史按目标命名（2026-11-24）

旧版 `workspace-commands-color.ts` 按layer／document／selection／layers／frames／cells／palette选取对应历史名称，loop-section目标使用frames名称。原生替色窗口此前在确认时统一覆盖为“替换颜色”，丢失了目标信息。

新增独立目标到旧版键的映射，实际确认使用当前语言名称交给原有HistoryLabelScope；色板路径继续使用其已有正确标签。普通颜色调整路径明确保留自身调整名称，不再共用替色判断。没有改变替色目标、算法、预览、提交和历史载荷。

正式Release成功；完整 `--color-replacement-check` 3.8524475秒、exit0，九语言×8种目标／循环节映射通过，实际全局替色和不相邻／链接单元格替色记录正确目标名称，原取消、预览、UndoRedo、蒙版及浮动选区流程继续通过。来源1178与快照、diff通过，没有新增人工截图。

本轮完成替色窗口入口的历史命名；独立Document调用以及蒙版笔画／自由瓦片笔画的工具名传播仍须继续核对，不宣称全部历史标签完成。整体INCOMPLETE。
