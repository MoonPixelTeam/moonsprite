# 缩时导出设置与参数链路（2026-11-23）

## 范围与来源

按实际旧`components/dialogs/TimelapseExportDialog.tsx`及测试，核对MP4／WebM／PNG／JPEG、文件名／目录、视频画质、按时长／倍速、图片倍率和预设、输出摘要、提交去重、冲突／失败恢复及源录制设置隔离。录制采集、清空和普通预览已有单独实现；本模块复用既有导出编码器，不重写。

实际来源还包括`components/NumberInput.tsx`、`core/timelapse.ts::timelapseVideoFramePlan`及现有原生视频／图片模块记录。原生MP4使用系统Media Foundation、WebM复用既有libvpx／libwebm；与浏览器实时编码器的技术差异和有损边界继续见原专项。

## 复用与本轮适配

继续使用RecordingExportDialog的格式／画质／模式下拉、命名、路径选择、倍率按钮、捕获刷新、预检查冲突、后台唯一任务、取消令牌、部分完成与原子发布。图像序列／视频的原编码、缓存及资源预算不变，导出副本不写入工程quality／speed或作品历史。

原字段只从PixelEntry文本stod，缺少完整NumberInput草稿／算式／步进及live语义。三个字段现直接复用ScriptNumberEntry和ScriptNumberLabel，图片倍率live=false，视频时长及倍速live=true；范围分别1..6400%、1..3600s、1..64x。显式确认消费已接受值／聚焦草稿，非法草稿恢复旧值，表达式Enter只提交字段；普通Enter沿旧form提交。现有共享数值组件只新增可选submitted回调和commitValue入口，未设置回调的旧消费者保持原行为。

完整调用链复核发现旧版界面与实际提交存在明确边界：TimelapseExportDialog的摘要使用小数scale／speed，但document-file-service.ts::exportTimelapseFile对图片倍率Math.round，且先经project-metadata.ts::normalizeTimelapseSettings对视频倍速Math.round。保留此可观察行为，不把小数界面值直接送入编码器。原生原有整数提交仍复用，摘要底层imageOutputDimensions和videoFrameCount的原始参数改为double；VideoOptions不增加速度覆盖。补齐图片摘要倍率行与小数时不选中整数预设。最初仅核对core计划而添加小数编码覆盖的中间改动已纠正，不能据此宣称旧版输出支持小数倍速。

底部导出按钮沿用legacy已有export素材，未自行设计图标。标签命中用显示器相对物理坐标和原ScriptNumberLabel，关闭／忙碌释放或禁用捕获。

## 具体验收

现有timeline-gif-drop综合检查已有真实PNG／JPEG／MP4／WebM导出、源隔离、内嵌录像本地持久化失败仍可导出、捕获等待、文件选择取消、失败后重试和文件头／读取证据。本轮在同一个真实表单流程增加图片草稿／算式／步进／非法恢复及视频live时长／小数倍速／算式Enter／标签拖动，不新建测试目标。

现有timelapse-video专项增加2.5倍时40帧的直接计划检查及默认整数回退，原实际MP4／WebM独立解码、首尾／时间、读取缓存、失败／取消／旧目标保护继续保留。

最终唯一正式构建 `build/timelapse-export-module-final-build.log` 成功exit0，主程序、timelapse-video-tests及timelapse-tests均为最终源码；构建／运行句柄全部成功终止。原生核心两项通过（1.20秒），保留独立MP4／WebM解码、帧数／时间／颜色／缓存／取消／旧文件保护及真实PNG／JPEG保护与源隔离；原始2.5倍摘要40帧、归一化3倍实际33帧，以及1000px／100.25%摘要1003px已检查。旧Dialog3项及document-file-service缩时相关2项通过（其余20项未跑，不计通过）。

最终完整timeline-gif-drop 1×／2×均exit0（6.42／6.44秒），报告 `build/timelapse-export-module-final-ui-validation.json`；复用并保留所有原真实文件输出／捕获刷新／选择器取消／失败后重试／源隔离断言。已查看最终实际2× `Release/timelapse-export-image-module.bmp` 与 `Release/timelapse-export-video-module.bmp`：图片100.25%字段与摘要一致、整数预设不误选，摘要和底部按钮完整可见，无文字控件重叠。最初修正前构建与通过报告保留，但最终验收仅引用final报告。

来源1139项及快照、diff检查通过；严格检查exit1、allLegacyAligned=false继续保留。本模块已登记功能路径完成本轮迁移及定向验收，整体迁移保持INCOMPLETE；不能从源码覆盖推导全部完成。


## 功能与证据矩阵

| 旧版功能 | 原生承接与证据 |
| --- | --- |
| MP4／WebM／PNG／JPEG及格式切换 | 复用原下拉、recordingFormatName、序列writer／两视频writer；原完整GUI保留格式切换、实际文件头与回读断言 |
| 文件名／目录／取消选择／失败重试 | 原生系统选择器，选择后保持当前格式；完整GUI保留取消时草稿不丢、错误目录后重选重试与源文档隔离 |
| 图片倍率、预设与摘要 | 共享非live数值输入／算式／步进／非法恢复；小数摘要不预先取整，不错误激活整数预设；实际图片输出按旧service四舍五入 |
| 视频画质、时长／倍速模式与摘要 | 原三档尺寸、模式切换保留隐藏草稿；live数值／算式只提交字段、标签拖动；小数预览与提交时设置归一化分开 |
| 提交与后台任务 | 已有prepare刷新捕获、全目标冲突预检查、唯一worker、取消与失败恢复，未另造编码器；整数倍速进入实际writer |
| PNG／JPEG保护与视频采样 | 原timelapse核心保留实际保护输出逐像素／编码对照；视频核心保留独立解码、帧数／时序／颜色／缓存与取消旧文件保护 |
| 原生布局与素材 | 原PixelDialog、共享数值、原folderOpen／export图标；实际2×图片和视频合成帧检查，最终修正后的两张实际2×截图已验收 |

## 保留边界

本模块为缩时**导出设置与参数链路**，不把已完成表单等同于整个FS-008或全软件替换验收。沿用既有录制采集／清空／便携／预览实现及其验收边界；长时间录制、硬件编码环境、任意媒体／格式变体和资源上限的完整替换验收继续保留。64Mi输出像素预算、录制PNG读取预算及原视频适配边界不擅自扩大。截图中的本地录像库写入错误来自刻意构造不可写路径的失败夹具，后续仍成功导出内嵌录像；不是正常用户目录的运行结论。未删除旧日志、工程、恢复、录像或缓存，未修改版本／发布／提交生成物。
