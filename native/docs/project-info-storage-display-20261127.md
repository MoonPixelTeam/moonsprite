# 项目信息容量显示（2026-11-27）

对照实际旧 `ProjectInfoDialog.tsx`，现有原生四项摘要、九项详情、九语言接线和独立系统区域格式已存在。本轮发现容量显示使用 C++ 固定小数格式，而旧 `formatBytes` 使用 `Number.toFixed`；恰好半数的舍入规则不同，例如 100.5 KB 旧版显示 101 KB，C++ 默认可能显示 100 KB。

实际窗口改用已有 `ProjectInformationFormat` 的容量显示接口，复用同一隔离 QuickJS 中的原生 `Number.prototype.toFixed`。保持不足 1024 的 B 文本、逐级 KB/MB/GB 转换、小于 100 时一位小数、其余零位小数及单位间空格。无新增运行时或依赖，不改变工程统计、录像资源、保存格式或语言设置。旧核心头中已有的容量辅助函数不再是窗口显示入口，本轮未修改其独立测试范围。

现有差异检查脚本直接提取实际旧 `formatBytes`，在原九语言、三个时区的 540 条 Date/Intl 行中增加容量断言，轮换覆盖单位切换、100 阈值、半数两侧、四分之一/四分之三以及 uint64 最大值。完整 `project-information-format` CTest 通过（0.65秒），日志 `native/build/project-info-storage-ctest.log`。不重跑未改变的工程编辑/持久化或桌面测试。

初次构建因 QuickJS 的 JS_Call 参数要求可变 JSValue 指针而失败，已去除实参局部变量的 const 限定；失败日志 `project-info-storage-build.log` 保留。来源1267与差异检查通过。正式 Release 构建退出0，日志 `native/build/project-info-storage-corrected-build.log`；唯一正式exe SHA256：AE7BF3F9E0EB41348EA2E60803DA702ED6315F6ADD9956B5E554BC08F0C03672。

桌面保持停止，未打开窗口验证布局或物理交互；本轮只证明显示格式与编译/来源范围，整体迁移未完成。
