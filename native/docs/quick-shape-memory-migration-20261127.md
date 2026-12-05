# 临时形状与线工具独立记忆（2026-11-27）

实际旧版依据是 `legacy/src/renderer/src/core/quick-tools.ts` 的 QUICK_TOOL_TARGETS 和 applyQuickToolTarget。通用 `tool.shape.quick` 只覆盖 tool，保留独立 shapeKind；六个显式形状覆盖 shapeKind，直线/曲线分别覆盖 lineKind。`components/useCanvasToolSession.ts` 对临时工具使用这些有效会话副本；`components/useQuickToolShortcut.ts` 负责组合键、松键和焦点清理，不通过 setTool 改写持久工具。

原生将活动线/形状同时编码在 shapeKind，同时已有 lineToolKind 和 shapeToolKind 独立记忆。临时工具原分支对通用形状只设 shapeTool=true，未从 shapeToolKind 恢复，因此从直线或曲线进入快速形状仍显示并使用线工具。现在通用分支从现有 shapeToolKind 选择，显式六形状和直线/曲线分支继续按旧目标覆盖。现有临时恢复闭包保留原活动 shapeKind；没有写入持久形状/线记忆、修改快捷键默认值、刷头配置或撤销历史。

核对全部六个显式形状、通用形状、直线及曲线目标与实际旧 QUICK_TOOL_TARGETS 一致。既有实际编辑器快捷输入诊断新增12条序列：六种记忆形状分别从直线、曲线按住通用快速形状，检查有效类型和独立记忆，再松键检查原活动线工具、活动类型及形状记忆恢复。用户保持桌面停止，这12条只编译，不报告运行通过；已有临时手势/跨文档/焦点诊断不重复运行。

旧版实际 useQuickToolShortcut 完整8项通过，2.92秒（测试体113ms），覆盖组合键优先、松键回退、输入框和隐藏清理、订阅与配置变化；日志 `build/quick-shape-memory-legacy-test.log`。这些Hook测试证明旧版事件契约，不作为原生子类型运行证据。来源覆盖1273及编辑器753检查通过，架构和最终构建结果补记如下。整体迁移未完成，桌面/物理键盘验收继续开放。

正式Release构建退出0，日志 `build/quick-shape-memory-build.log`；唯一正式程序 `build/Release/moonsprite-native.exe` SHA256为 `E2ED0B5967E4EA8F5CAAC886AF8CE1991C74309B7319332410FC15CE94A5F5CE`。来源1273、编辑器753、架构753源码/310目标及差异检查通过。没有启动窗口/CUA、访问真实用户工程/设置/剪贴板或删除数据。
