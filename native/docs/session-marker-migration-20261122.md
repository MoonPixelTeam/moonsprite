# 会话结束标记迁移（2026-11-22）

本模块完成普通原生主实例的启动／正常结束标记及关闭失败处理。整体迁移仍 INCOMPLETE；不将本模块称为完整桌面生命周期迁移。

## 实际来源与边界

- `legacy/src-tauri/src/platform_recovery.rs` 的 `session_marker`、`chrono_like_timestamp`、`mark_session`、`initialize_session_marker`：文件名 `session-state.json`，JSON 字段 `clean` 布尔值与 `updatedAt` 整数 Unix 纳秒。启动写 false，写失败只记录错误并继续启动。
- `legacy/src-tauri/src/lib.rs::approve_close`：先写 true，写失败返回错误，不执行退出。`useAppWindowLifecycle.ts` 及 `workspace-close-coordinator.ts` 提供现有保存／确认／退出协调来源。
- 搜索实际旧源码没有发现以该标记筛选恢复列表或触发崩溃提示的消费者；不新增此类行为。原生恢复发现、内容和清理继续沿既有流程。
- Native 独立目录约束优先：文件在现有 `LOCALAPPDATA/MoonSprite/Native` 下，不复制旧版漫游目录标记或恢复作品。浏览器 trace 清理不迁入原生程序。

## 原生承接

`native_session_state.h` 复用现有 process-wide 原子文件写入：同目录唯一临时文件、刷新、替换。C++ 系统时钟输出相同单位的整数纳秒；不要求两种时钟具有相同物理分辨率。

`main.cpp` 仅在普通主实例、二次实例转交退出分支之后写启动标记，再把同一标记对象交给 Editor。普通诊断不写真实会话标记；异常或析构不自动写 clean。启动写入错误输出 stderr 后继续，沿用旧版非致命行为。

`editor_dialogs.cpp` 在既有全部文档关闭协调完成、最终 `closeRequested` 回调之前写 clean。取消、保存等待或保存失败不提前写 clean。标记失败沿共享原生错误组件显示“无法退出软件”，保留窗口并允许解除文件锁后再次退出；不另造关闭协调器。

## 实际验证

- 唯一正式 `native/build/Release/moonsprite-native.exe` 构建成功，日志 `build/session-lifecycle-build.log`。
- 实际 `--multi-document-check` 退出 0；保留原有文档身份、像素、历史、保存、异步保存后关闭和多标签检查。补充启动 JSON、dirty 取消不改标记、全部标签完成才 clean，以及 Windows 文件真实锁定导致替换失败、旧字节保留、错误状态与解除锁后重试。结果 `build/Release/multi-document-test-owned/session-lifecycle-passed.txt`。
- 实际正式程序主实例，独立 LOCALAPPDATA／APPDATA：启动写 false；终止仅由检查创建的进程后保留相同标记；重启重写 false；向其真实窗口发送 WM_CLOSE，程序退出 0 且写 true。
- 锁住同一独立标记后再次启动，确认启动写入失败仍创建可用窗口；解除锁后正常关闭退出 0。结果 `build/session-lifecycle-process-validation.json`。受控进程终止不等于硬件断电验收。

没有修改实际文件关联、用户配置或旧数据，没有关闭用户实例，没有全量回归、发布或新增测试可执行目标。无新增视觉组件，因此没有新增图像验收。来源／架构检查另行记录，不能替代以上实际运行证据。

另核对到旧版 `app-window-state.ts` 的窗口状态持久化入口；该能力独立待后续核对，不能沿用早期“旧版没有窗口状态持久化”的判断。

最终静态检查：来源1117文件及旧版证据快照通过；架构672源码／291目标、Editor边界及diff检查通过。覆盖通过不代表所有行为已等价，allLegacyAligned保持false。
