# 应用退出准备中的颜色与主窗口偏好提交（2026-11-27）

实际来源 `components/app/useAppWindowLifecycle.ts` 为 `workspace-close-coordinator.ts` 的prepare提供两项动作：先flushColorRolePreferences，再await persistMainWindowState；准备发生在待定渐变/未保存作品选择之前，随后用户取消关闭也不撤回这两项软件偏好。旧协调器的已保存/失败/重入门禁继续独立存在。

原生此前颜色主要在Editor析构收尾，窗口状态已有WM_CLOSE观察器，但菜单/快捷退出走共同requestClose，未在此提供相同准备时点。本轮在原有脚本保存/导入/重入/加载延后门禁之后、resolveGradientForIo之前，调用原flushColorRoles及NativeWindowState::persist(false)。窗口持久化仍复用原格式/捕获/错误容忍与去重，不额外通知布局改变；smoke不调用真实主窗口偏好保存，保护用户设置。没有改动后续背景保存、录像、确认/取消、单标签关闭或关闭批准逻辑，也不把本项当作所有关闭顺序已等价。

开始核对时发现的“重置后100ms颜色定时器可能写回”不是新版独有差异：实际旧color-role-preferences.ts也持有100ms pendingPreferences，resetAllSettings不主动清空它。因此本轮未在重置中添加flush/取消/新产品语义，避免按直觉修复旧版行为。

现有真实原生pending-gradient-io诊断新增：隔离colorRolesOverride、停止计时器但保留待写状态，在应用关闭的渐变提示回调前核对实际JSON已包含primary/secondary、dirty已清，再取消关闭确认图像/历史/待定渐变保留；单标签关闭同路径仍不抢占应用颜色提交，最后显式收尾。窗口诊断只编译，不在用户停止桌面期间运行。

旧版workspace-close-coordinator及recent-colors两文件共10测试通过，6.63秒（测试体176ms），日志 `build/application-close-preferences-legacy-test.log`。它们证明旧契约，不当作原生窗口执行证据。来源1277、编辑器756、架构756源码/312目标及diff通过。最终正式Release结果补记如下；整体迁移仍未完成。

正式Release构建退出0，`build/application-close-preferences-build.log`；唯一正式exe `build/Release/moonsprite-native.exe` SHA256：`4F21AE41A52CFDCEE4ACCE5FD1359867E8ACBFE3479C0CDFC9CA2062104B1D91`。没有启动正式程序、窗口/CUA，或访问真实用户工程/设置/剪贴板。没有重跑已通过且未受改动影响的无关检查。
