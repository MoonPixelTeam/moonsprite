# 参考资源保存提示决定（2026-11-26）

用户对“仅含参考图库或画布参考图，保存为PNG/ASE/PSD等格式时是否纳入现有资源损失确认”的明确答复：**保持旧版不提示**。

## 最终行为

参考图库及画布参考图单独存在时，不增加resources损失类别，不弹新增确认。与笔刷、切片、瓦片等组合时，继续按那些资源的既有规则提示；帧、效果、可编辑结构、录像等其它损失确认也不改。选择不提示并不表示目标格式会保存参考资源：原生工程/恢复容器承接资源，已有PNG/ASEPRITE/PSD保存重开证据显示其参考资源丢失而作品像素保持。

## 当前源码与证据

已复核当前 `image_save.cpp::imageSaveIssues` 和 `aseprite_save_policy.h::asepriteSaveIssues`：resources条件只有项目笔刷/tilesets/slices，没有referenceImages/canvasReferences，正好符合本决定。因此无需生产代码修改或重建正式程序，也不为无变化再跑一轮测试。

实际旧版函数330组分类、308组合法原生分类及38条真实持久化边界见[已有资源专项](resource-save-compatibility-audit-20261125.md)。已读取其原始最终CTest日志 `native/build/resource-save-compatibility-final-corrected-ctest.log`，当时2/2通过4.63秒；这是已有执行证据，不宣称本轮重跑或当前全部程序重新验收。当前源码条件复核证明无提示策略仍保留，历史测试输出中的“product decision pending”仅代表当时状态，由本决定取代。

本决定关闭GAP-017中“是否新增参考资源保存提示”的产品取舍，不关闭所有格式/任意资源拓扑/全部打开或保存需求。全软件整体迁移仍INCOMPLETE。没有启动桌面、写用户工程或操作旧数据，所有此前未答的独立问题仍各自保留。
