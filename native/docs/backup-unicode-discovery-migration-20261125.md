# 工程备份 Unicode 目录兼容

旧版依据：`legacy/src-tauri/src/platform_storage.rs` 的 `backup_project_name` 使用 Rust `char::is_alphanumeric`，保留扩展区汉字；`project_backup_directory_name` 将可读名称与完整工程路径的 FNV-1a 哈希组合。`platform_files.rs::list_project_backups` 读取该工程的备份组。

原生 `backupProjectDirectory` 使用 Windows BMP 字符分类，U+20000 等字符会被过滤。因此同一完整路径对应的哈希相同，可读前缀却不同，原生按精确目录名读取时漏掉旧版备份。

本次必要原生适配：在旧版根目录及原生 `native-v1` 下，读取以精确 `-完整路径哈希` 结尾的普通工程目录。前缀继续作为可读标签，稳定哈希继续作为工程归属依据。保留重解析点排除、文件扩展名过滤和时间排序。没有移动、改名或清理旧备份；原生目录名生成规则暂不改变，因此不能将本修正描述为 Rust 与 Windows 的全部 Unicode 字符分类等价。

后台验收：Release `project-save-tests --project-rollback-check` 退出 0。实际自有磁盘夹具覆盖 U+20000 旧版目录、其他哈希排除、pending 文件排除、新旧目录共存及无重复记录，并保留既有真实备份字节、回档 Undo/Redo、保存路径和身份、失败保护、禁用备份检查。只访问测试自有目录，未访问用户工程备份。来源登记检查 1228 个文件通过；全局迁移仍为 INCOMPLETE。

唯一正式 Release 构建退出 0；产物 SHA-256：`9e78655b8531dc58390035961702c3be6ab3138c660b7cc313c215a22fa1f3ad`。没有启动桌面或恢复电脑操作。本证据不覆盖真实满盘、历史恢复故障根因和完整桌面验收。
