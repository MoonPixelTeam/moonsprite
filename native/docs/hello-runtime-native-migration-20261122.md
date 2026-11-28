# Hello Runtime 原生示例与入口说明迁移（2026-11-22）

状态：示例实际功能的原生接线与定向验证已收拢；字体覆盖及实机替换验收保留，整体迁移仍 INCOMPLETE。

## 旧版实际范围

直接复用 `legacy/docs/extensions/examples/hello-runtime/` 的 manifest.json、runtime.html、window.html。实际示例包含 before:help 顶层菜单、hello 与 settings 命令、capabilities 查询、默认问候语、preferences.greeting 存储与 maxLength64 的原生可描述设置、独立窗口 hello-ready／hello-ping 握手、设置变化实时推送和关闭按钮。它是旧仓库实际示例，不是对任意 HTML/DOM 兼容性的承诺。

## 必要原生适配

`native/scripts/port-hello-runtime.py` 按唯一源码锚点转换；manifest 字节保持原样，runtime 仅在已有 dialog options 加 component:form。原窗口段落改为原生 message 控件，关闭按钮改为原生 button action，其他 ready／ping／greeting 字符串及 String(message.text) 保持。初始 ui-state 接受后发送 ready，接收问候语后发送 ui-state；关闭动作调用既有 window.close。脚本外壳是既有 QuickJS 读取脚本的资源容器，不启动浏览器、不实现 DOM／CSS。

CMake 从实际旧文件生成 loose example 资源并复制到唯一正式程序 assets/examples/hello-runtime；不是自动安装、内置默认启用或发布扩展包。用户作品与扩展设置不变，正式验收使用独立带 test-owned.marker 的目录。

安装确认与扩展列表原先仍显示 Runtime 执行器未接入，这与当前 QuickJS 生产路径矛盾，现改为“Runtime 脚本由原生宿主执行；网页界面需迁移为原生组件”。此说明不保证任意旧包原样运行；非原生窗口仍由实际宿主拒绝。原生组件能力和用户取消通用 HTML 兼容的范围保持。

## 验收设计

沿用正式 --script-entry-check，新增 --hello-runtime-only 定向分支：实际发现／启用、顶层菜单命令、真实 QuickJS 会话、NativeJsForm／FormWindow、默认握手与重复打开不多建窗口、实际 SettingsDialog 输入 Unicode、持久化和实时更新、原生关闭按钮、重开后持久化值、重置默认值、停用关闭所属窗口／移除菜单，以及作品像素／revision／history 隔离。

仅运行本模块及受影响的扩展安装／管理入口，不新增测试目标或全量回归。图像采用实际原生窗口控件树离屏绘制，不能当作物理鼠标／多DPI／长期验收。

## 最终结果

唯一正式 Release 构建退出0（hello-runtime-capture-build.log）。首轮构建缺少新增截图诊断的 ui_frame_capture.h 声明，补包含后完成正式构建，没有绕过边界检查。

实际 `--script-entry-check --hello-runtime-only` 经 Start-Process -Wait -PassThru 取得退出0，覆盖上述完整链路，包含真实 SettingsDialog 原生输入控件、即时持久化和 settings-changed → 实际 runtime → window → FormWindow 更新，未用手写业务桩代替旧版示例。实际 `--extension-install-check` 和 `--extension-preferences-check` 退出均0，沿用已有取消／替换／失败／回滚／启停／列表检查，不添加仅比较提示文案的测试。没有重新跑无关测试。

静态对照证实 manifest 字节一致，runtime 去掉唯一 component:form 差异后与实际旧源码完全一致；窗口资源没有 document／onclick 操作。来源1098文件及旧源码快照、架构664源码／291目标、Editor边界与diff检查通过。

已查看 `native/build/Release/hello-runtime-test-owned-49440000/native-form.bmp`，实际窗口标题、中文／英文问候语和关闭控件使用宿主原生像素字体和皮肤。测试字符串“原生问候 Moon 🌙”在存储／消息／关闭重开中完整保留，但 Fusion 字库缺 U+1F319，图像显示方框；明确保留 GAP-006 字体覆盖缺口，不偷偷替换字号、字体或内容。本图是实际控件树离屏渲染，不是物理桌面截图，不宣称全部 Unicode 字形可用。

生成的可审查资源位于 `native/build/Release/assets/examples/hello-runtime/`；如需独立使用，其内容应放到扩展目录的 `com.example.hello-runtime/` 文件夹，沿用宿主现有发现／启用规则。本轮没有默认安装示例、生成发布扩展包、提交生成物、修改版本或清理用户数据。
