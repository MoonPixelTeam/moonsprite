# 首页 Steam 完整卡片（2026-11-24）

依据 legacy/src/renderer/src/components/HomeWorkspace.tsx 的 home-steam-card、homeExternalLinks.steam 和 openExternalLink。旧版卡片包含 MoonSprite 品牌、Steam 标识、原Logo、home.steamDescription 及 home.steamWishlist 操作；原生此前只有同URL的按钮，不能把入口接通算作整张卡片完成。

在现有首页左资源列承接完整内容。直接复用已转换的原11×11 Steam图标与已有原Logo，不新增设计素材。说明和愿望单按钮按当前九语言、实际字体测宽换行，卡片及按钮高度同时用于绘制、按钮位置和下方新闻起点；wishlist继续使用原生按钮、现有URL启动器及失败状态。保持原资源列滚动容器、物理像素可视区的绘制及输入裁切。没有新网络读取、追踪或外部调用。

沿用完整 home-sections 检查，增加九语言按钮逐行宽度及总高度和实际资源滚动到完整按钮可见后的点击／截图；原精确URL、失败反馈和作品状态保护继续保留。相邻 home-announcements 检查负责新闻滚动与动画消费者。本轮不新增独立测试目标或重新测试未改动链接启动器。

首轮正式构建成功，首页检查4.468秒失败于新增按钮宽度断言；随后实现按钮换行，第二轮编译发现背景包装器类型不匹配，已按原生 DialogBackground 包装方式修正。这些中间失败不计作通过。最终唯一正式Release构建exit0；完整 --home-sections-check 7.256秒、--home-announcements-check 3.900秒均exit0，九语言文字行宽／高度、真实滚动后按钮可达、精确URL与失败保护、原目录／语言窗口／新闻动画流程通过。已查看实际2×截图 build/Release/home-sections-ui-test-owned-1795481405424/home-steam-card.bmp，卡片标题、图标、Logo、两行说明及按钮完整；不把此截图扩称整个首页或所有语言视觉通过。来源1170／快照及diff通过，strict因其它缺口仍exit1。俄文字形和全软件替换验收仍保留。
