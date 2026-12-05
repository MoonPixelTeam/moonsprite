# 扩展安装语言与完整流程（2026-11-23）

实际来源：core/extension-install-dialog.ts及其测试、core/extension-localization.ts、components/app/useAppExtensions.ts和九份locale。旧版先localizeExtension(preview, locale)，再构造确认内容；确认正文、标题、版本说明和安装／替换按钮确实固定中文，只有取消及安装成功消息走t()。因此本轮保留这些实际旧版中文，不伪造不存在的旧版九语言安装正文。

真实.msext打开入口传递已确认界面语言；安装预览复用localizedCandidate选择精确locale的包内名称／描述。安装与替换仍使用原始PackageInspection，不将翻译后的元数据写入安装包。取消和原生错误窗口的关闭按钮取已有common.cancel/common.close，按文字测量宽度。成功回调携带预览显示名，主窗口用preferences.extensions.installSuccess模板显示；与旧版名称一致。未增加浏览器或另一份安装器。

原有检查／安装串行队列、检查中关闭无需等待、确认后禁止中断原子安装、旧版本冲突及启用／设置保留、滚动长说明、坏包及锁定状态文件失败回滚保留。现有检查增加九语言真实包预览／取消、当前按钮文案／布局、中文确认标题保持和安装后的原始name不被翻译覆盖。

唯一正式extension-installer-language-build构建成功；完整--extension-install-check 5.607秒exit0。包含检查取消后成功／失败结果隔离、接受安装后拒绝提前关闭、九语言预览、替换取消／提交、关闭／失败和旧版本回滚。实际法文包名＋Annuler按钮的版本冲突截图已查看，无正文与动作区重叠。来源覆盖1158文件及证据快照通过；strict仍因整体已知缺口返回1。

本模块完成上述语言接线与安装流程定向验收；固定中文确认文案是已核实旧版行为，俄文字形问题与独立扩展设置等剩余模块继续登记。整体INCOMPLETE。
