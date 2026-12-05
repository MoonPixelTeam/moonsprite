# GIF 时间轴拖入入口核对（2026-11-25）

本模块核对 GIF 时间轴拖入的入口和已迁移事务，并修正前导句点文件名识别。整体迁移仍 INCOMPLETE；不据此宣布所有拖放／时间轴功能完成。

实际来源为 `useAppDocumentIO.ts` 单个 GIF 的 timeline claim、`panels/useTimelineFileDrop.tsx` 的后缀／目标／活动文档检查，以及 `workspace-commands-animation-frame.ts::importGifAnimationLayer`。旧后缀条件为 `/\.gif$/i`，因此名为 `.gif`／`.GIF` 的文件也是合法输入。原生 filesystem::extension 对这类文件返回空，导致拖入预览与提交均未进入已有时间轴导入路径。

现原生仅将时间轴拖入过滤器改为文件名末尾四个字符的不区分大小写比较，保持原有单文件提交、复制操作、位置／帧索引、路径去重和其它文件路由。没有新增通用路径解析器、入口、图标、布局或拖放架构。文件名保留完整后缀，与旧 decodeDocumentFileAsync 写回 fileName 后传入 layer.name 的实际链路一致。

源码核对确认现有原生事务已承接：旧帧时长保留、仅溢出帧继承来源时长／disabled、首图层与各帧独立表面、不同画布的局部几何、特殊图层的空槽、目标色彩模式转换、浮动内容提交，以及导入选择与蒙版／图层组上下文的撤销恢复。本轮复用这些逻辑，不另写一套 GIF 时间轴事务。已有 cel_selection_clipboard／free_tile_project 测试的具体断言按源码核对，没有将本轮未重跑的测试算作新的运行验收。

旧版 `useTimelineFileDrop.test.tsx` 与 `workspace-gif-import.test.ts` 两个真实测试文件共 11 项通过（9.08 秒），见 `native/build/timeline-gif-entry-legacy-tests.log`。未编辑旧版源码或扩大成全库测试。

在现有正式程序 `--timeline-gif-drop-check` 中增加 `.gif`、`.GIF`、Unicode 混合大小写 GiF 三个真实文件：经已注册原生拖放通知检查悬停复制反馈／第 1 帧插入位置、提交消费、完整文件名的新图层、首帧像素、旧帧 355ms 与追加 270ms、单次历史及两轮 Undo／Redo 的原时间轴／导入选择恢复。检查之后继续运行原有失败保护、重复／多文件路由、不同画布及混合特殊图层等断言，不把新用例隔离成另一套假入口。

唯一正式 Release 构建成功，见 `native/build/timeline-gif-entry-final-build.log`。正式程序检查 exit 0，11.7957787 秒，见 `timeline-gif-entry-native-result.json`；来源覆盖 1208 文件与快照、架构 723 源文件／302 目标及差异空白检查通过。strict 因整体未完成继续预期返回 1。

本轮没有人工物理拖放、1×／多显示器图像验收或新性能测量；程序通知链路测试与人工桌面验收分开报告。没有版本、打包、发布、外部工程或用户数据清理。前轮 PNG 两项产品行为选择仍待回复，不因本轮继续推进推定同意。
