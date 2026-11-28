# 旧 Lua 脚本库承接（2026-11-26）

实际来源 legacy/src-tauri/src/platform_scripts.rs 的 script_directory、list_lua_scripts_in、resolve_lua_script_path 和 load_lua_script_file。旧版入口只列出程序旁 scripts 中顶层普通文件，后缀不区分大小写；运行时才检查1MiB和UTF-8。原生已有同名目录及 Directory/Service，却未在跨版本发现中承接这个资源库。

已将注册/配置旧exe旁 scripts 加入正常及显式导入的共同 options，目的地为唯一原生exe旁 scripts。只复制旧可列出的普通 .lua 文件，不运行内容；空、非UTF-8和超运行预算文件原字节保留，由既有运行加载器报错。未复制子目录、非脚本或旧播种标记，原生原有示例播种保持既有规则。

复用已有冻结句柄、1MiB分块SHA、原子流提交及持久意图；同字节去重、同名异内容保留独立legacy文件，原生文件不覆盖。完成记录阻止重复导入及删除后复活；旧源变化按新修订承接。锁定源报错，后续显式重试可继续。源和目的重叠拒绝。摘要新增scripts数量。

后台测试覆盖实际原生目录列出和读取、冲突/原件保留、空文件/无效编码/超1MiB、重复源、删除不复活、源更新、中断续接、锁定及重试、重叠根拒绝。完整legacy-data-handoff CTest通过（21.17秒）；来源1266文件、编辑器749源码及架构309目标检查通过，定向差异检查无空白错误。唯一正式Release构建退出0（build/script-library-official-build.log），exe SHA256 8DE918B57B651B0EFF1971C0036363F10194BEE2B868DC6A29CC281CDA6483A3。仅使用自有夹具，不写用户脚本或真实Release脚本目录，桌面保持停止，整体迁移未完成。
