# 工作区文件夹后端对照

## 实际证据

`native/scripts/verify-home-folder-scan.py` 从 `legacy/src-tauri/src/platform_gallery.rs` 提取未经改写的十种后缀常量、path_has_extension、list_projects_in_directory，去掉Tauri/serde宿主包装后以相同三个字段结构和独立CLI编译运行。原生使用既有home-sections-tests --list，调用实际gallery::list(folder=true)。不复制旧版排序算法。

自有目录中的26个有效文件完整行（文件名、毫秒时间、完整路径及顺序）完全相同。包括moonsprite/ase/aseprite/psd/png/jpg/jpeg/webp/bmp/gif全部十种大小写后缀、同时间ASCII/重音/中文/扩展区汉字排序、更新文件优先。额外SVG/ICO/Lua/备份/无后缀/点文件排除，名字像图片的子目录及其中图片不被递归列出。payload使用opaque字节，证明本检查属于目录扫描，不冒充工程解码验收。

不存在目录和普通文件作为目录，两实现均失败（旧CLI退出2、原生测试CLI退出1，退出编号仅测试包装差异）。原生现有默认home-sections-tests同时通过495组实际旧版栏目模型与15种格式/64掩码、目录身份、配置往返及排序检查。

最终自有夹具及result.json：`native/build/test-tmp/folder-scan-owned-1795624997169487500`。旧版临时Rust程序只在该测试目录，未建外部工程。首次比较时错误stderr采用Windows本地编码，引起Python读取线程UTF8解码告警；改为按字节接收，只有成功列表按严格UTF8解码，错误只验证非零状态。最终完整重跑无告警且成功，前一含告警结果不作最终证据。

## 当前状态与边界

本轮未发现新的生产扫描行为差异，因此只新增可重复验证脚本和证据，不修改主程序、不重编正式程序。home-sections测试目标已从当前头文件构建并通过。

没有执行目录选择器、窗口栏目添加/移除或拖放；只读提取实际入口确认已有接线，不能将其作为本轮桌面验收。没有覆盖所有ACL/重解析点/网络目录/长时间扫描、文件扫描中被外部删除或实际预览/打开组合。目录别名/名称/格式过滤的模型证据与扫描后端证据分开，后者也不证明完整工作区功能替换。

未启动桌面、未访问用户目录或删除任何工程；仅创建测试自有文件。整体迁移仍INCOMPLETE。
