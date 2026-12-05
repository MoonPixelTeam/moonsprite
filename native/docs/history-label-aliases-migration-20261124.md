# 原生历史标签与旧版键对齐（2026-11-24）

按实际旧版命令源码新增16种原生标签的明确映射：两种补间统一使用timeline.tween.title，亮度／对比度使用adjustment.title，帧／单元格反转使用timeline键，尺寸使用各自resize标题，平滑／自由瓦片擦除使用canvas.history，源瓦片／清空使用实际资源标题，属性／粘贴／瓦片选区移动使用实际workspace.history。所有来源在provenance列出；不凭文字相似性推断未确认分支。

共同入栈翻译器先使用已有历史目录，再处理这些明确别名。固定脚本名称及未知标签继续保留，原始文档事务不变。补齐运行语言资源缺少的键。

正式Release及核心测试目标成功。history-panel CTest0.03秒（总0.08秒）、完整history-panel实际程序7.9059175秒exit0；16×9共144条实际运行目录值全部存在。原历史捕获、切语言后旧名称保留、UndoRedo、脚本字面保护和完整面板检查继续通过。

上轮23种静态缺口中完成16种，剩余7种包括旧版固定的回档名称和有上下文差异的名称，保留在 `native/build/history-label-static-audit-after.json`，不以本轮通过宣称所有标签完成。上轮实际验收工程在关闭前已保存至 `native/build/history-label-ui-validation.moonsprite`，未删除用户数据。来源1177及快照、diff通过；无新增截图，整体INCOMPLETE。

目录核对初次误读旧的build/preferences-language.json，未通过；改用正式程序实际加载的build/Release/assets/preferences-language.json后，144条全部通过，结果保存于history-label-aliases-catalog-validation.json。旧中间文件未修改或删除。
