# 原生桌面工程／扩展文件关联迁移（2026-11-22）

本轮补齐实际旧版注册的两个文件类型：.moonsprite工程、.msext扩展包。交付显式注册／回退入口、打开方式表、原始图标和正式构建资源；复用原生现有启动参数／单实例IPC及打开流程，没有另写文档或扩展安装器。代码与限定验证收拢，当前系统默认应用没有切换，整体迁移仍INCOMPLETE。

## 旧版来源及必要原生适配

实际legacy/src-tauri/tauri.conf.json的fileAssociations只有moonsprite与msext，Editor角色、说明和MIME明确；src-tauri/src/lib.rs::supported_file_paths／startup_file_paths及single-instance回调提供文件启动和二次实例转交。native/src/native_document_launch.h已承接参数过滤／UTF16 Win32单实例队列，main.cpp的50ms队列经native_document_open.h送入原文档路由；editor_session.cpp::openPath已有.msext安装确认入口，工程保持多标签与原有未保存作品保护。本轮不改这些逻辑。

Tauri安装器的文件关联载体改为直接Win32 Registry64表。工程MIME采用实际安装后NSIS钩子的image/x-moonsprite，扩展包为application/x-msext。必要的原生／旧版共存适配使用MoonSprite.Native.Project及MoonSprite.Native.Extension两个ProgID，保留旧版ProgID本身；显式注册时更改的扩展默认值都有原值恢复记录。

图标直接使用legacy/src-tauri/resources/moonsprite-file.ico（工程）和legacy/src-tauri/icons/icon.ico（扩展／应用），完整字节相同；不设计新素材。复用MoonSprite当前内部开发许可及现有Windows接口；未发布或重新许可。

## 完整接线

native/scripts/file-association-registration.ps1默认Plan，显示19项确切值：两个扩展的默认ProgID／内容类型／OpenWithProgids；两个原生ProgID的说明／DefaultIcon／open默认verb和command；Applications/moonsprite-native.exe的名称／图标／打开命令及两个SupportedTypes。没有把PNG等其它可读取图片格式注册为默认应用。

命令为带引号的唯一正式moonsprite-native.exe路径与带引号的%1，不经cmd.exe或批处理解释，不创建另一个preview启动入口。命令行中的中文／空格／&以及文件名中的百分号、美元、分号保持一个字面参数。native/start-native.bat仍是现有手动启动器，Shell注册定位同一正式exe；没有新应用、外部工程或改版发布。

上一轮的精确值所有权、UTF8持久备份、失败回滚、原空键／无关键保留及外部修改保护，原样提取到windows-registration.ps1供两个入口共用。缩略图原22项值表和版本1日志形状保持，路径身份字段DllPath沿用旧日志格式；文件关联使用独立的file-association-registration.json，缩略图仍用shell-thumbnail-registration.json。初始设置重置的确切文件名单不包含这两份OS注册恢复记录。

本轮构建把两个入口、共享引擎及原图标放入native/build/Release，程序仍是唯一正式moonsprite-native.exe。构建只准备资源，不自动注册系统。StatePath默认在LOCALAPPDATA/MoonSprite/Native，Unregister保留恢复记录为.restored-*，不删除已有工程／恢复／录像／会话或用户关联子树。

## 使用及范围

在仓库根查看实际注册计划：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File native/build/Release/file-association-registration.ps1 -Action Plan
```

显式使用-Action Register注册、-Action Unregister恢复先前值；-WhatIf不写注册表与备份。受Windows保护的UserChoice不写、不绕过；已有系统用户默认选择可能仍需用户通过Windows“打开方式／默认应用”选择MoonSprite。该边界与普通扩展ProgID注册不同，不声称改一个Classes值就能覆盖所有Windows默认应用状态。

## 验证

正式moonsprite-native及既有native-document-launch-tests构建退出0（build/file-association-build.log），没有新增测试可执行目标。实际现有native-document-launch-tests退出0：真实子进程／Win32消息／UTF16路径／非首次实例转交、繁忙保留、激活和单次递交、空启动和坏消息拒绝；没有启动或关闭用户正在使用的编辑器。

native/scripts/check-file-association-registration.ps1在隔离HKCU/Software/MoonSprite.Native.FileAssociation.Tests/GUID中运行生产入口。PowerShell7及Windows PowerShell5.1均通过：完整19项表和两个格式、不抢占图片格式、Plan／WhatIf／缺失exe无写入、注册命令由系统CommandLineToArgvW解析并保留实际中文／空格／&可执行路径和字面特殊文件名、重注册恢复基线不变、旧默认值恢复与后来外部修改保护、其它编辑器OpenWith及无关UserChoice样式子树不变。该子树是隔离测试数据，实际受保护UserChoice没有写入。

与生产缩略图入口共享同一隔离根，覆盖两种注册顺序×两种卸载顺序，原默认ProgID和不同旧MIME最终均恢复。真实Windows Deny SetValue权限在最后SupportedTypes写入时使注册中途失败，解除本测试ACL后核对前面的默认值回滚及无关数据保留。日志分别为build/file-association-registry-check.log和file-association-windows-powershell-check.log。

提取共享代码后的原缩略图注册完整回归在PowerShell7／Windows PowerShell5.1均通过（含旧版中文DLL路径、二进制旧值、真实权限失败回滚）；原测试没有删除或放宽。正式Release三个脚本与源码逐字节相同，两个ICO与对应legacy原文件逐字节相同。未改缩略图Rust算法，不重复无关画布／绘图全量测试，无新增界面或图像验收声明。

## 保留验收

实际Software/Classes安装、Windows打开方式／受保护默认应用选择、Explorer双击及缓存／多进程安装卸载、不同Windows／DPI与长期使用仍待最终替换验收；实际工程／扩展打开路由本轮为源码核对，单实例是限定真实IPC测试，不能把它合并称为新系统关联下的端到端桌面验收。来源、架构和diff检查与运行证据分开记录。整体INCOMPLETE。
