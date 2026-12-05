# 扩展持久数据承接（2026-11-26）

依据：core/extension-runtime.ts 与对应测试，dialogs/ExtensionSettingsDialog.tsx 的 settingsUi 同命名空间读写，core/extension-contributions.ts 的面板显隐，extensions/ExtensionPanelHost.tsx 与 core/panel-preferences.ts 的浮动位置。

运行时所有 moonsprite.extension-runtime.v1.* 记录保留完整键名和原始JSON文本，转换为既有Storage的二列字符串数组，正式接收文件 extension-storage.json（editor_lifecycle.cpp创建JsRuntimeHost和ExtensionMenuAdapter的实际路径）；extension-runtime-storage.json是部分smoke路径，不能作为生产接收目标。扩展ID和存储键均可含点，迁移不拆分或查询当前已安装扩展，因此未安装扩展的数据也可在后续安装后读取。未知设置字段、JSON数字字面量、转义和非法JSON载荷不重写。损坏载荷仍在list/配额范围内，get回退null。

面板显隐保留原始字符串，只有严格true表示可见；浮动位置对象写入原有extension-panels.json的同名键。缺省/非法位置继续由既有原生面板接收器回退，坐标保持旧逻辑单位并由现有原生2×适配消费，不在导入时按当前显示器预先固定。

继续使用既有冻结旧LevelDB、原始源库不写入、持久导入意图、归档及原生文件优先流程；已有原生扩展存储文件整份保留，不用旧快照覆盖或逐键合并。建立意图后的修改由原流程保护，重复导入和原生删除不复活规则保持。

验证：真实压缩LevelDB fixture含带点扩展ID/键、中文与emoji设置、未知字段、非法JSON、面板显隐和位置；实际Storage读取导入文件并验证设置与损坏值，保存原生修改后重跑保持。独立载荷检查验证1e+20、负零与转义孤立代理码元原文不变。既有真实旧版扩展存储脚本对照命名空间、配额、键拒绝和UTF16排序通过；四项相关CTest通过。最终正式构建与CLI结果在完成后补记。

范围是跨版本扩展持久数据承接，不包含扩展安装包、旧HTML界面执行兼容或新增WebView。桌面操作仍停止，不把后台导入与Storage读写结果当成实际扩展窗口验收。总体迁移仍未完成。

最终验证：正式Release退出0，日志build/extension-storage-handoff-official-build.log；正式路径修改后相关三项CTest再通过（5.53秒），此前extension-storage及真实旧版脚本对照已通过。隔离无窗口CLI首轮30条、重跑0条/已处理30条；修改两份原生扩展文件后SHA保留，删除面板接收文件再跑不复活；源库SHA不变。证据build/extension-storage-handoff-cli-result.json，正式exe SHA256 C1E46047D9F0134F780B6A2540F0D00827D59321D04C6C1ACA90174264CA9454。来源1265文件、架构748源码/309目标通过。
