# 最近文件卡片实际显示验收（2026-11-24）

上轮home-card语言专项的最近文件截图为黑帧，未计视觉通过。本轮保留完整recent-projects行为检查，补齐三种密度和隐私状态的正式画面验收。

## 原因和修正

截图前只有dispatchMessages不能保证系统初始显示/resize和延迟绘制已处理；单纯invalidate/flushRedraw仍被新增空白断言拦截。尝试直接入口也未解决，已恢复原入口。最终检查沿原主循环执行，在截图前使用现有Manager的dontWaitEvents、generateMessages、dispatchMessages和完整重绘处理实际UI消息。不使用睡眠或盲重试；每张图片检查缓冲区存在可见差异，否则失败。

仅修改专项采集，不修改产品卡片、文件、隐私、预览或持久化实现。小/中/大密度及隐藏状态一次完整流程采集，保留原几何/置顶/隐私/排序/真实打开和文件保护断言。

## 最终证据

唯一正式Release构建成功（build/recent-card-visual-pump-build.log）。完整--recent-projects-check 2.656秒exit0，报告build/recent-card-visual-pump-ui.json；此前两次黑帧断言失败不计通过。

已逐张查看Release/recent-projects-test-owned-1795476153390中的preview-small.bmp、preview-medium.bmp、preview-large.bmp、preview-hidden.bmp。三种密度文字与卡片区域匹配，长名称/路径按原裁切行为显示；隐藏状态显示项目已隐藏、说明和星号，未显示原文件名、路径或封面。夹具作品为空透明画布，预览为棋盘符合输入。

这关闭上一轮中文最近文件黑帧证据缺口；不扩称其它语言、所有DPI/设备或全软件视觉完成。来源与快照、diff通过，strict仍因整体缺口退出1。
