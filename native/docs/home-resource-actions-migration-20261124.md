# 首页资源入口接通（2026-11-24）

## 依据

旧版HomeWorkspace桌面入口调用openProjectBackupFolder；tauri-api传入当前projectBackupDirectory，platform_files.rs的open_project_backup_folder先创建目录再交给系统打开。Steam使用固定https://store.steampowered.com/search/?term=MoonSprite。现有原生首页同时保留使用帮助/技巧按钮，相关窗口已完成迁移，本轮将这些原本禁用的按钮接入已有实现。

## 实现

工程备份复用projectBackupPolicy().directory与projectFolderLauncher_，不需要当前工程路径，也不因备份捕获开关关闭而禁用目录入口；打开前创建配置目录，异常显示原始错误及九语言失败提示。帮助和技巧复用showHelp，保持首页位置和当前工程，标签沿实际帮助模块中英规则。Steam复用已有HTTP链接启动器，使用旧版精确URL，异常保留可观察状态。

资源按钮在首页可用时全部启用，仍受pending状态禁用；新建/打开行为不变。备份、Steam和新闻标题使用已有locale，提示说明接通；移除“更多入口 · 待迁移”临时标记。旧save/info/link图标继续复用，未重画素材。保留当前原生布局，不将这组入口算作完整Steam推广卡片或社区/语言入口迁移完成。

## 验证

唯一正式Release构建成功。完整--home-sections-check5.449秒exit0，新增真实按钮点击：创建/打开配置备份目录、启动失败提示、Steam精确URL/失败、实际帮助/技巧窗口及身份/像素/历史/首页状态保持。系统文件管理器/浏览器启动在检查中由现有回调拦截，未对外启动。原完整目录、筛选、排序、持久化、移除不删文件检查保留。

因启用资源按钮可能影响相邻新闻区域，完整--home-announcements-check3.640秒exit0，原三条公告关联、窄容器滚动和动画像素合成通过。无新增人工截图，本轮不宣称全部首页视觉或全软件完成。

来源1167文件和快照、diff通过，strict因整体已知缺口仍退出1。
