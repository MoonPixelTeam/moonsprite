# 图层样式渐变色标子窗交互迁移（2026-11-23）

依据实际 GradientStopsEditor.tsx、GradientMapControls.tsx、NumberInput.tsx、gradient-map.ts 和 gradient-color.ts。本轮补齐图层样式内色标编辑子窗的已知交互缺口。

位置输入改为共享 ScriptNumberEntry：0..100、步长1、非live，算式Enter只提交数值，普通Enter也不把无form子窗当作父级应用；非法表达式恢复已接受值，步进按所选色标更新。位置变更继续复用原有排序、端点交换、选中色标跟随及父级合并预览。关闭子窗保留父级草稿，最终是否应用由父级决定；原生现有完成按钮提交焦点输入后关闭。

接通色标双击打开现有颜色编辑器，复用既有颜色更新和渐变映射不透明颜色约束。共享轨道的拖动阈值由固定5物理像素修正为旧版5逻辑像素乘uiScale；丢失焦点、禁用和销毁时释放捕获。新增位置、增删、反转、重置与颜色子窗回归，保留原色标算法及皮肤资产。

## 验证

首轮测试变量small与Windows宏冲突，已改名。唯一正式 gradient-stops-child-final-build 成功。在仓库内独立偏好目录 native/build/gradient-stops-test-profile 执行：完整 --color-overlay-check 7.0709406秒、--gradient-map-check 0.9983285秒、--gradient-shape-check 7.4463683秒，均退出0。

新增实际子窗检查覆盖非live算式、Enter保持窗口、非法恢复、步进、端点交换、添加/删除/反转选中身份/重置、倍率阈值、捕获释放、双击颜色更新；保留父窗取消/单次提交和共享渐变工具检查。实际子窗截图已查看，数值步进器及现有操作完整。测试生成物保留在仓库构建目录，未清理用户数据。

本轮不宣称任意指针事件组合或整个软件替换验收完成；图层样式主窗与色标子窗的九语言接入仍待处理。整体迁移INCOMPLETE，无发布或版本变化。
