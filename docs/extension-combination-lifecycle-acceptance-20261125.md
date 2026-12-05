# 双扩展组合生命周期验收（2026-11-25）

本模块完成 EX-004 中双扩展存储、窗口所有权和禁用清理的宿主组合验收。整体扩展桌面验收仍开放。

## 旧版依据

- `legacy/src/renderer/src/core/extension-runtime.ts` 的 extensionStorage 按扩展 ID 添加前缀；对应 `extension-runtime.test.ts` 的同名键用例和注册替换／注销用例。
- `legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx` 的 sendAuthorized 按 events 权限转发 editor-event；清理发送 deactivate、注销注册表、关闭当前扩展窗口，新一代启动等待旧窗口关闭。
- `legacy/src/renderer/src/core/extension-editor-events.ts` 的 publishEditorEvent 保留 name、projectId、detail 和 timestamp。此轮核对 name、projectId、detail；不把构造事件算作真实编辑器执行 Undo。

## 原生组合验收

扩展现有 `tests/extension_js_test.cpp` 的实际 JsRuntimeHost 生命周期场景，两个磁盘包 alpha/beta 经过 RuntimeDirectory、独立 QuickJS VM、SessionHost、真实文件存储和 JsForms。窗口呈现器为受控测试替身；没有模拟脚本执行或存储结果。

1. 两个 VM 的 activate 回调写同一 `shared` 键，值分别为各自 ID；重新打开存储文件，核对两个命名空间保持各自数据。后续每次激活先读取旧值并拒绝跨扩展污染。
2. 两者各开同名 `pane` 窗口；沿现有生命周期核对发现代次替换时先解绑／关旧窗口再绑定新 VM。
3. 经宿主广播 history.undo 事件，两个实际 VM 收到相同项目 ID 和 steps 载荷并调用通知回执。
4. 保留既有语法失败、同一失败代次不盲重试和新发现代次恢复场景；失败不停止另一个扩展。
5. 禁用 alpha，核对其窗口关闭一次、文件类型移除、旧令牌请求拒绝；随后 beta 仍收到新的 history.undo，alpha 不收到。
6. alpha 旧令牌发 storage.set 被拒绝，重新读取磁盘确认两个值未改变。移除全部扩展、重新启用 alpha、最终销毁宿主后再次检查存储保留。

没有修改生产逻辑；组合行为本来已由现有宿主实现，本轮补齐同一流程的证明。

## 结果及边界

- `extension-js-tests` 定向目标构建成功：`build/extension-combination-build.log`。
- `extension-runtime-lifecycle` 通过，0.25 秒（CTest 总 0.32 秒）：`build/extension-combination-ctest.log`。
- 直接运行旧版 `extension-runtime.test.ts`，4/4 通过，2.62 秒：`build/extension-combination-legacy.log`。

未运行真实桌面输入，不关闭或操纵用户正在使用的实例；未重建无生产改动的正式程序。窗口像素布局、物理设备、多 DPI、真实编辑器 Undo 到通知的完整链路和长期运行不由本场景证明。EX-004 不能据此整体关闭。
