# 缩时图片导出失败与重试验收（2026-11-24）

依据旧版TimelapseExportDialog.tsx的失败保留表单与再次提交，以及document-file-service.ts图片序列输出。本轮未发现需改动的产品流程；补齐现有真实导出窗口的文件占用验收。

创建专属PNG目标并写入标记内容，用Windows句柄允许读取但拒绝替换。实际异步导出失败后检查原字节、文件名草稿、失败状态和再次提交按钮；释放句柄后在同一窗口重试，确认完成路径、PNG格式、帧数，并解码验证1×1实际像素。句柄用RAII保护，未删除用户文件。

最终唯一正式Release构建成功。完整--timeline-gif-drop-check16.650215秒exit0，记录为native/build/recording-image-retry-validation.json；原MP4／WebM失败重试、录制预览、清空、捕获等待、输出和恢复检查保留。首次测试编译漏message_loop头及误用ExportProtection枚举，修正测试后通过；没有改变生产导出策略。

来源1178文件及快照、diff检查通过。没有新增截图。整体迁移仍INCOMPLETE。


## 取消路径补充验收

2026-11-24：实际读取回调增加测试专用等待门，点击取消后才放行，排除目标占用错误先发生导致取消断言误通过。确认取消状态、空完成路径、原文件字节、草稿和窗口保持，再验证占用失败及解锁成功重试。正式 Release 重编译成功；完整 --timeline-gif-drop-check 16.316707 秒 exit0，记录 native/build/recording-cancel-deterministic-validation.json。生产行为本轮未改，无新增截图。


## 写入完成后的取消竞争

旧版 document-file-service.ts 在原子写入完成后、记忆路径和返回成功前再次执行 throwIfExportCanceled。原生 tick 现在同样在接收 worker 成功结果时检查取消标记，防止最后一帧完成后、UI 处理结果前点击取消仍误报成功。已经写出的文件保留；不发布成功路径，不关闭表单。现有窗口夹具增加已完成成功 future 后点击取消的确定性检查，并保留实际读取门控、占用失败和成功重试。正式 Release 成功；完整 timeline-gif-drop 17.243342 秒 exit0，报告 native/build/recording-late-cancel-validation.json。无新增人工截图，整体迁移仍 INCOMPLETE。
