# 首页帮助入口语言边界复核

本轮先检查首页帮助/技巧固定英文是否属于未迁移九语言，实际来源核对后没有修改产品文案。

旧 `components/dialogs/HelpDialog.tsx` 明确 `locale === 'zh-CN' ? 0 : 1`，标题使用 text('使用帮助','User guide') / text('使用技巧','Tips & tricks')；文章数据本身只有双语。旧HomeWorkspace.tsx中的帮助/技巧是web trial入口，标题甚至为固定中文，不能据此制造不存在的九套文章/固定帮助标签。当前native HelpDialog lang_与首页help/tips caption采用相同中文/其它语言英文分支，关闭/诊断和当前快捷键名称则走九语言既有数据。这与2026-11-24已验收help-language-migration记录一致。

所以固定英文在此处是当前已确认的实际旧版边界，不是本轮可以擅自翻译的剩余实现；本轮不改翻译、不重跑既有18个窗口检查、不启动桌面。

另针对明确“未接入”源码标记做了有限定位：supportedExportPreference目前接纳0–8全部目录选项，unsupportedExportPreference为域外保护；createExportFormatControl有泛称“其它格式·未接入”禁用项，但未指向新的具体旧格式要求。这两种标记不能直接计成九种导出格式未实现。copySelectionPixels/paste入口的时间轴保护文字、工具栏command<0状态条件和首选项runtimeSetting/单独动作消费者仍需按实际接线路径逐项核对，不能只按字符串扫描宣布未迁移或完成。

本轮只有源码与已有契约复核，无生产代码/测试变更，无新增运行通过结论。没有访问用户数据。整体迁移继续INCOMPLETE；待决Lua/PNG/字体/资源提示/数据承接等不能由此关闭。
