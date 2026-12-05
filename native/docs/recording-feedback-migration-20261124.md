# 缩时保存等待与导出反馈（2026-11-24）

## 来源与范围

依据旧版document-file-service.ts的timelapse.exported／exportedImages结果，以及TimelapseExportDialog.tsx和locale中的既有导出入口。原生独立保存等待窗是异步落盘适配，补充九语言标题、正文和错误前缀；保留身份检查、等待完成、异常退出及不能中断写入的既有规则。

系统选择器四种格式的筛选名称和标题本地化，扩展名集合、默认扩展名、取消和目录保护不变。导出完成时冻结实际格式和帧数，分别使用旧版视频／图片成功模板；不再把所有结果笼统写成“缩时录像已导出”。

## 验证

唯一正式Release成功。完整--timeline-gif-drop-check18.7496485秒、exit0（native/build/recording-feedback-validation.json），包括九语言真实等待窗的成功／失败、四格式结果和过滤参数检查，以及原录制预览、设置、清空、导出取消／输出和恢复流程。等待窗采用实际timer完成及失败，不以文字检查代替生命周期。

来源1178及快照、diff通过。没有新增人工截图或真实系统选择器操作，不扩大视觉验收；整体迁移仍INCOMPLETE。
