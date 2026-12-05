# 工程保存与文件打开后的名称（2026-11-25）

## 实际差异及来源

本轮以computer-use技能的SendInput/真实Windows窗口检查正式程序。32×32画布上的真实鼠标笔画、Ctrl+Z撤销及按钮重做正确；从原生另存为表单输入“桌面鼠标验收-20261125-165139”，成功写入build/Release/gallery，但标签仍显示“未命名”。保存归档与原始二进制身份记录在build/desktop-input-test-owned-20261125-165139/observations.json；该自有作品及profile保留。

旧workspace-commands-document-io.ts::saveActive成功回执先接纳filePath/sourceFilePath，再无条件将document.name改为fileNameFromPath(result.filePath)，之后按修订判断dirty。取消或失败不更新名称。旧document-files.ts::decodeStructuredDocumentFile普通工程也使用实际文件名；备份仅去掉.bak，低层decodeProject内部名称与文件包装器职责不同。

原生image路径已有acceptAsepriteSaved名称更新；native路径的workspace::acceptSaveResult只接纳archive/id/path/savepoint，漏掉名称；普通工程打开也直接沿用内部manifest.name。因此同一内容保存/另存为/外部改名后，标签、项目摘要及后续默认文件名可能与当前文件不同。

## 实现

沿用现有统一保存回执，在接纳native结果前准备目标filename字符串，接纳成功后通过Document文件身份元数据接口无分配交换名称，不新增编辑、revision或历史。portable及成功旧修订回执也更新名称，仍保持既有baseline/dirty策略。image确认路径不重复实现。

Editor普通工程文件包装器在候选构造时使用path.filename；备份仍使用原stem，恢复的既有名称处理保留。直接manifest/import/encode/低层saveDocumentAtomic接口不被改成文件包装器。后台完成提示使用实际目标文件名。失败、取消、不同文档身份和归档拒绝不发布新名称。

## 验证范围

新增verify-saved-file-names.cjs导入真实旧workspace::saveActive和文件包装器，保存传输/解码器分别提供受控回执/内部名称，实际成功/失败接纳及路径命名逻辑不替换。13案例13.07秒通过（saved-file-name-legacy.log）：native/source-only×精确/旧修订×前台/后台8例，取消/失败2例，工程大小写/备份包装3例。此证据不声称旧编码器或文件系统验收。

既有save-task测试补充前后台延迟回执名称、Unicode/多句点/大小写、portable/旧修订以及无效归档失败不改名；像素/来源/历史/修订和dirty断言保留。当前构建的captured-save 2.30秒、project-save 1.59秒和save-task 0.04秒三项通过，CTest共4.03秒（saved-file-name-ctest.log）。来源1223文件/快照、架构724源/302目标通过，strict仍因整体缺口失败；唯一正式构建与桌面回查结果待本轮收口补记。

## 桌面验收边界

系统保存对话框已由Ctrl+S实际打开，但computer-use助手对其模态索引/焦点缓存不一致：可读树中的settable/Secondary Actions与实际操作报告不符。未将其误报为应用保存失败；Escape取消后笔画保留，改用软件原生另存为表单完成保存。未证明系统选择器完成、IME组合/候选位置、数位笔、多DPI/多显示器或长期运行。文字注入只证明Unicode文件名输入，不是输入法硬件验收。

正式程序通过唯一start-native.bat启动并使用测试拥有的LOCALAPPDATA/APPDATA。首次关联方式启动批处理辅助进程挂起且未创建应用，核对其PID/子进程后结束该辅助进程，显式cmd批处理调用成功；没有创建外部工程、preview或其它产物。测试作品保存后通过OS标题关闭正常退出，不删除测试/恢复/用户数据。


## 桌面回查追加：未知名称后缀

第一轮新正式程序已实际打开旧测试作品，标签显示实际中文文件名；原生另存为后标签也立即改为新文件名，保持无撤销/干净状态。该回查又发现输入末尾.v2在native格式准备时被无条件replaceImageFileExtension删除，生成了名称修正验证-20261125-165139.moonsprite，而旧版sanitizeFileStem会保留未知后缀再追加.moonsprite。该文件保留为实际缺陷证据。

现将native格式准备及格式回退也接入已有normalizedImageSavePath，不另写命名算法。实际旧saveDocumentFile增加两个真实编码/受控写入案例，名称“多句点.v2”和“多句点.v2.png”均输出“多句点.v2.moonsprite”；加原13例共15例9.05秒通过（saved-file-name-stem-legacy.log）。最后仅改Editor调用点，不重复已通过的核心保存检查；等待定向正式构建与桌面回查补记。


## 最终结果

唯一正式Release/公共头构建saved-file-name-build.log退出0，最后调用点修正后定向正式构建saved-file-name-stem-build.log也退出0。最终程序经start-native.bat实际打开原测试作品，标签显示实际中文文件名、历史0/0且画面不变；Ctrl+Shift+S原生表单显示正确初始名称，输入“名称修正验证-20261125-165139.v2”后成功生成同名.v2.moonsprite文件，标签立即更新并保持干净。通过OS标题关闭，已确认无残留应用进程。

对最终实际另存归档逐Cel资源SHA256与原始桌面作品比较完全一致，原始测试归档完整SHA256未改变。原/最终可执行文件SHA256、作品路径/尺寸/资源摘要、操作边界及运行日志汇总于build/desktop-input-test-owned-20261125-165139/observations.json。原生三项保存检查4.03秒、真实旧版最终15项9.05秒通过；来源1223/快照、架构724/302及差异检查通过，strict继续因整体缺口返回1。未对最后仅Editor调用点改动重复无变化核心测试。

本轮完成保存成功/旧回执/失败取消/前后台/portable及普通工程文件包装的名称模块；同时补充真实Windows鼠标/键盘绘图-撤销-重做-原生另存为-外部文件打开链路证据。系统选择器完成、IME候选/硬件、多DPI和全软件替换仍未由本记录证明，整体保持INCOMPLETE。无图标/布局/版本/发布/外部工程或用户数据清理。
