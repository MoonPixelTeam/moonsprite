# 文字字体资源跨版本承接（2026-11-26）

来源为 legacy/src-tauri/src/platform_fonts.rs 的 font_dir、is_font_file、stored_font 和 copy_font_into_library：程序旁 Font，兼容旧 fonts；顶层 TTF/TTC/OTF/WOFF/WOFF2 后缀不区分大小写。原生 TextFontService 使用偏好根 text-fonts，原先没有旧库承接。

注册/配置旧exe发现两个来源，正常启动和显式导入共同复制到原生 text-fonts。字体与脚本复用原有冻结句柄、分块SHA和原子流提交；原脚本账本key保持不变。原字节复制，空或损坏文件保留在磁盘，由现有字体目录解码隔离。相同内容去重、不同内容冲突另存稳定legacy名字；不覆盖原生文件，不改写旧库。完成账本保留删除决定，源变更产生独立修订，中断可续接，源锁定可重试，目录重叠拒绝。

这里只承接用户字体文件；原生内置字体和许可继续由原有 TextFontService 播种。旧浏览器字体使用计数/字号偏好是独立记录，本模块不声称已承接。也不改变UI Fusion字体规格或作品文本语义。

真实后台字体测试新增旧双目录发现、大小写后缀、同名冲突及原件保持、损坏/空资源隔离、真实catalog与字形渲染、重复源、删除不复活、中断续接、锁定重试和重叠拒绝。text-font与legacy-data-handoff两项CTest通过（21.45秒）；来源1266文件、编辑器749源码及架构309目标检查通过，定向差异检查无空白错误。唯一正式Release构建退出0（build/font-library-official-build.log），exe SHA256 090D27B901E2176562F6C91D9ABB38898965B9D24AD8501ABD5F4ACAC5ACB58B。使用自有目录，不访问用户字体库，桌面保持停止，整体迁移未完成。
