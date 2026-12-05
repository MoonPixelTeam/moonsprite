# 笔刷文件夹新建/重命名表单（2026-11-24）

依据实际 BrushLibraryPanel.tsx 的 openFolderDialog、openRenameFolderDialog、submitFolderDialog 和表单 JSX，以及 useBrushLibrary.ts 的后台调用及错误/成功消息。保留现有原生 Pending::BrushFolderName 表单框架及 PatternBrushLibrary，不另建并行文件夹实现。

提交前使用既有 javascriptTrim 处理两端Unicode空白；空名称保留表单并显示旧版 folderNameRequired。后端异常原文显示在表单，继续编辑清除错误，再次提交允许恢复。创建与重命名标题、字段名、说明、按钮和成功消息接入旧版九语言键；用户名称原样承接，仅按旧版提交前trim。标题/按钮测量、说明及错误换行纳入窗口宽高。重命名预填当前末级名称，取消不调用文件操作。

本地文件夹清理名称、创建冲突后缀、同名/大小写重命名及文件移动继续复用原库算法，本轮未更改底层路径规则。同步文件操作期间没有新的UI输入处理，保持原生调用边界。

## 验证

唯一正式 brush-folder-form-render-build 成功。完整 --brush-library-panel-check 7.1996881秒退出0，包含Unicode空白拒绝、编辑清除错误、九语言新建/重命名取消、不覆盖已存在目录的重命名失败、失败后成功重命名及内部笔刷保留，并保留原面板/快捷键/删除和持久化检查。首次截图为空帧，不计验收；增加实际消息循环等待后，法文重命名窗口已目视核对，长说明、输入框和按钮完整。

测试文件夹均在原有构建目录测试库内。未发布、改版本或清理用户数据。此模块完成不代表整个笔刷库或全软件已完成替换验收；俄文字形、其它窗口与剩余总台账继续INCOMPLETE。
