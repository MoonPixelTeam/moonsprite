# 已读公告标记承接（2026-11-27）

实际旧 `latest-release.ts::shouldShowLatestRelease` 比较 `readStoredString('moonsprite.latest-release-seen')` 与公告版本，完全相等才抑制提示；不同则立即记录版本。读取/写入不可用不阻止启动。该标记描述嵌入的旧版公告，不是原生版本发布状态。

此前原生已有同名文件和提示策略，但旧浏览器转换没有承接该键，且原生读取只取第一行。本轮将原始字符串送入现有冻结旧库/归档/持久意图链，保存空串、空白及换行；原生读取完整二进制文本后比较。已有原生文件、后续编辑和删除优先，发布中断可以续接。启动先导入后判断公告，不修改公告文本、版本、菜单入口或用户作品。

完整 `legacy-browser-storage` 和 `release-notes` CTest 2/2通过（23.63秒），日志 `native/build/release-marker-handoff-ctest.log`。覆盖真实压缩数据库提取、字符串原样保留、中断续接、原生首次/编辑/删除优先，以及现有版本提示与存储错误策略。来源1269、编辑器751源码与差异检查通过。正式 Release 构建退出0，日志 `native/build/release-marker-handoff-build.log`；唯一正式exe SHA256：928562546EA2CE30DF8E090FFF9380A52DACE6C41569E54CA03F087D3A943B82。

桌面继续停止，未运行真实启动弹窗或窗口交互；这些后台证据不证明完整桌面验收，全软件迁移未完成。
