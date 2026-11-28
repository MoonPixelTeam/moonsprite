# 重复打开工程的独立会话迁移（2026-11-26）

## 决定与旧版依据

用户最新目标要求“不用提问，直接按照你推荐的最优解解决”，取代此前四项行为取舍暂时搁置。本模块采用推荐的旧版独立会话语义。

实际 `legacy/src/renderer/src/store/workspace-commands-document-io.ts::openPath` 每次读取文件并调用 `addSession`；`core/project-format-decode.ts` 的文档构造使用 `createId('doc')`，不沿用归档内的文档ID；`workspace-commands-session.ts::addSession` 只拒绝同一个新文档ID。旧版实跑证据沿用 `desktop-startup-corrected-legacy.log` 的两项检查及来源快照，不重复执行未修改的旧版测试。

## 本轮完整源码路径

原生移除 `Editor::openPath` 的保存路径/来源路径提前激活、加载完成后再次按路径激活、`acceptOpen` 按归档工程ID激活，以及后台保存目标提前激活。普通打开、最近文件、MSE打开、多文件选择、启动与二次实例投递、显式复制视图均汇入已有 `openPath`，不改变其序列检测、扩展安装和读取错误聚合。

`project::createIndependentDocument` 仅由实际工程/备份文件打开调用，生成新GUID文档ID。复用此前显式复制视图的归档适配：仅替换源归档manifest中的文档ID，保留已被读器接纳的资源条目，再交回既有导入构造。原生编码器要求实时ID与导入基线ID一致，因此必须同步基线；没有放宽非法资源/未知内容的导入门禁。内部图层/帧/Cel/参考资源ID和像素不重新编号，不克隆未保存的实时编辑。恢复、回档和历史检查点继续调用原来的 `createEditableDocument`，维持各自身份契约。

旧版拖入服务的一秒缓存继续保留，启动投递仍走其独立路径。读取与另一个会话的原子保存重叠时，只读取已经提交的文件；新目标尚未提交时显示正常读取错误，不用现有会话替代打开。写入目标的并发占用保护继续有效：同路径会话可以先后保存回自己的源文件，另一会话正在写入时仍拒绝并发保存。SaveVersion按运行时identity接纳，不按路径或归档ID混用回执。

正式程序原有启动、备份、聊天GIF、大图、多工程和保存目标占用诊断已同步改为独立会话预期；尚未运行这些窗口诊断。用户此前的桌面停止要求继续有效。

## 后台检查与实际边界

新增 `project-independent-open` 调用同一生产导入入口，检查同一路径重复读取、相同归档复制到另一文件、文档/运行时ID、内部资源ID、透明RGB、链接帧、参考图、干净历史、输入文件不变、逐会话编辑/Undo/Redo、同路径错误所有者回执拒绝、旧修订回执保留后续编辑，以及两个会话先后原子保存和重开。两项CTest均通过（project-save 1.60秒、project-independent-open 0.15秒，总计1.82秒），日志为 `build/independent-open-verified-ctest.log`。相邻完整 `project-save` 检查覆盖既有编码及保存规则。

首轮检查暴露测试夹具错误，保留失败记录：绝对中文路径经测试程序窄字符argv后不能再当UTF8解码，CTest改用工作目录相对路径，实际工程文件仍使用中文文件名；随后构造的孤立归档资源及未知manifest字段被现有导入门禁拒绝，移除这些不合法输入，改为核对所有合法资源字节。没有修改生产门禁以接受夹具，也没有将这些失败算作迁移通过。

最终唯一正式Release及project-save-tests构建退出0，见 `build/independent-open-final-build.log`；包含所有后续窗口诊断预期修正。正式exe SHA256为 `77b4ec23c3b83c2685b4331efb5fdbe6d9796373d4d82398437d019b5e26dcc0`。来源覆盖1233文件与快照、架构728源/303目标及差异格式检查通过；整体strict缺口继续保留。构建身份、定向检查及九个相关输入SHA见 `build/independent-open-result.json`。没有启动正式程序或窗口诊断。后台导入/保存通过不替代真实系统文件选择、拖放、界面布局、物理输入和多DPI验收；本模块不据此关闭整体FS-001/002/003或全软件迁移。
