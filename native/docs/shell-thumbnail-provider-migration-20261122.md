# Windows Explorer工程缩略图迁移（2026-11-22）

本轮把实际legacy Windows Shell缩略图组件接入原生正式构建，交付DLL、原工程文件图标及可回退注册入口；缩略图算法和COM接口原样复用。模块代码／构建／限定运行验证已收拢，当前系统关联没有切换，Explorer实际安装／缓存与多进程验收仍保留。整体迁移INCOMPLETE。

## 实际来源和复用

- legacy/src-tauri/thumbnail-provider/src/lib.rs、Cargo.toml、Cargo.lock：完整IInitializeWithStream／IThumbnailProvider、类工厂、DLL导出、流读取、ZIP／PNG解码、最近邻缩放、角标与预乘BGRA；4个原有Rust测试直接运行。
- legacy/src-tauri/icons/128x128.png：实际提供器嵌入的应用角标，字节不变。
- legacy/src-tauri/resources/moonsprite-file.ico：实际安装使用的工程文件图标，原样复制；其SVG和scripts/generate-file-icon.mjs只作为来源证据，不改图案，不以应用图标替代。
- legacy/src-tauri/windows/thumbnail-provider.nsh及scripts/register-thumbnail-provider.ps1／unregister-thumbnail-provider.ps1：原CLSID、四个关联路径、原内容类型、图标、覆盖标记和Shell更新通知。

原有MoonSprite源可用许可允许当前内部开发；本轮没有发布／再许可。Rust依赖继续使用锁定版本及各自许可。没有WebView／Tauri依赖或新设计图标。

## 原生接线

native/scripts/build-thumbnail-provider.ps1把上述Cargo输入／lib.rs／嵌入PNG按原目录结构暂存到native/build/thumbnail-provider/source，逐字节不变；Cargo目标、临时目录和DLL全在native/build，不写legacy及其target。锁定离线依赖，沿现有Rust原生适配使用静态MSVC运行时。构建不运行注册脚本。

CMake的thumbnail-provider目标成为moonsprite-native及既有project-save-tests的依赖；正式程序仍是native/build/Release/moonsprite-native.exe，唯一启动器仍是native/start-native.bat。新增依赖native/build/Release/moonsprite_thumbnail.dll，旁边提供moonsprite-file.ico与thumbnail-provider-registration.ps1；没有新preview工程／另一个应用启动入口／打包／版本变更。

直接保留原来的512MiB工程流上限、64MiB预览项／PNG分配上限、共享流seek互斥、不扫描解码其它作品资源；最近邻与长宽比、请求尺寸／角标算法、ARGB预乘和COM对象／server lock生命周期不变。不得把此上限等同于编辑器整体工程准入预算。

## 注册与回退

native/scripts/thumbnail-provider-registration.ps1默认Action=Plan，仅列出22项确切值；-WhatIf不写注册表或备份。显式Register使用HKCU的Registry64，与原NSIS值表一致。注册前持久保存每个值的原存在性／类型／字节和实际新建键；写失败回滚。再次注册校验所有权，不重写原始恢复基线；已被外部程序修改时拒绝覆盖。

Unregister只恢复仍由本次注册拥有的值；保留后来的外部修改和无关值，仅删除本次新建且已经完全空的键，不递归删除共享子树。原有空键保留，恢复记录改名留存。保留并恢复旧版DLL／图标关联，不自动卸载旧版。备份默认存于LOCALAPPDATA/MoonSprite/Native/shell-thumbnail-registration.json；Windows PowerShell5.1明确使用UTF-8读取。

在仓库根可查看计划：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File native/build/Release/thumbnail-provider-registration.ps1 -Action Plan
```

同一脚本显式使用-Action Register安装、-Action Unregister恢复原关联；可先用-WhatIf检查。路径变更前应先回退旧注册，原有所有权记录不会被静默改指向。此轮未执行真实Software/Classes的Register，不更改用户默认打开应用，不重启Explorer。

## 验证与实际产物

- 4个实际Rust原测试全部通过：稳定CLSID、工程不同缩略图、截断／无效PNG、缺失预览。命令：powershell -File native/scripts/build-thumbnail-provider.ps1 -Action Test -Offline，日志build/thumbnail-provider-rust-tests.log。
- 正式程序／project-save-tests构建退出0；最新交付构建build/shell-thumbnail-delivery-build.log退出0，DLL直接位于正式Release目录。
- 既有project-save-tests新增定向参数--shell-thumbnail-check。最终正式DLL实际LoadLibraryEx／导出／COM类工厂／两接口／重复初始化／无聚合／零尺寸／引用计数和LockServer检查通过；使用真实原生编码／保存的中文路径工程，验证16／64／256尺寸和长宽比、项目专属像素、半透明精确BGRA及所有通道预乘、损坏／截断／无preview恢复文件拒绝、作品／历史隔离。无新增测试可执行目标。
- native/scripts/check-thumbnail-registration.ps1在隔离HKCU/Software/MoonSprite.Native.Thumbnail.Tests/GUID进行真实Registry64操作；验证WhatIf无写入、重复注册基线、旧版中文DLL／Binary覆盖标记恢复、外部修改保护、无关数据和原空键保留、备份留存。实际Deny SetValue权限强制中途失败，恢复ACL后核对之前写入值回滚。PowerShell7及Windows PowerShell5.1最终均通过；后者日志build/shell-thumbnail-registration-windows-powershell-final.log。没有写Software/Classes。
- 原始Rust／Cargo／PNG暂存文件及专用ICO与legacy逐字节一致。查看实际DLL GDI位图build/shell-thumbnail-owned/opaque.bmp：工程色块和原应用角标正常；半透明位图同目录half-alpha.bmp，精确通道由自动检查验证。图像不是Explorer桌面截图。

过程证据：首个CMake环境无法自动加载Get-FileHash，改用.NET SHA256读取，不改变依赖路径、不删缓存。Windows PowerShell5.1默认ANSI读取UTF-8备份导致中文路径的再次注册校验失败，已显式ReadAllText UTF-8修正；失败的隔离测试注册已恢复并保留记录，未忽略所有权断言。最终正式关联图标使用旧版专用文件素材，非应用ICO。

## 仍需替换验收

系统实际注册、Explorer缩略图缓存刷新／隔离宿主、多进程加载后更新占用、系统不同DPI、持续使用与最终安装卸载流程尚未进行，不因直接DLL验证通过而称这些场景已验收。未执行全量回归、创建外部工程、发布或清理用户数据。来源／架构检查与功能证据分别记录。


## 2026-11-22 文件关联模块后的共享接线

精确值注册事务已提取到native/scripts/windows-registration.ps1，Release交付也包含该依赖。原22项表、默认Plan／显式Register／Unregister及版本1日志形状不变，原PowerShell7／5.1注册回归再次通过。新增.moonsprite／.msext文件关联入口是独立配置日志；四种联合安装／卸载顺序通过。详见[文件关联模块](file-association-migration-20261122.md)。未因此安装到当前系统或提升Explorer实机验收状态。
