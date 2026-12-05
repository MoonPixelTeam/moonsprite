# 扩展菜单与面板语言边界（2026-11-23）

实际AppMenuBar.tsx分别构造三类贡献：existing-menu直接用extensions，top-menu用extensions.map(localizeExtension)，panels直接用extensions。useAppExtensions的panel列表和ExtensionPanelHost也直接使用源文案。原生此前在request解析时对整份candidate强制zh-CN，既无法正确切换顶层语言，也错误改变了已有菜单与面板。

现保留原始候选和清单；只在构造顶层贡献时复用localizedCandidate按当前语言本地化。单独检测主菜单已确认locale的变化，包JSON相同也安排既有的关闭菜单后刷新。已有菜单／面板仍使用原始文案，不将其未翻译误报为迁移遗漏；设置窗口得到原始candidate，再由自身按当前locale显示，避免二次翻译丢失源键。

动态菜单名和条目由原runtime状态提供，不以静态翻译替换；命令ID、事件、勾选、可用性、忙碌限制和排队执行保护不变。面板候选未变化，切换语言不重建或移动已有面板。没有恢复WebView或增加新宿主架构。

唯一正式extension-contribution-language-final-build成功；完整--extension-menus-check 3.155秒exit0。现有实际菜单／面板／设置生命周期检查中加入九语言同JSON刷新，验证顶层标题及命令尺寸、已有菜单与面板保持源文案、面板对象与几何保持；运行时动态标题／条目跨语言保持。原有过期generation、排队点击失效、状态、设置单实例／取消／失败、面板显示／几何保存与占用失败仍通过。首轮期望夹具漏放子菜单导致未计箭头宽度，补入真实子项后通过，未放宽断言。最终测试顶栏截图已查看。

来源覆盖1158文件与证据快照通过，strict因全软件其余缺口仍1。此处完成该贡献显示链路的定向迁移，全部扩展兼容、物理输入和字体完整覆盖仍未完成，整体INCOMPLETE。
