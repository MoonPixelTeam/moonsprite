# Runtime 请求与编辑器历史往返（2026-11-25）

## 对标与范围

旧 `legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx` 的 document.undo/redo 分别调用 workspace.undo/redo，返回 null。`legacy/src/renderer/src/store/workspace-extension-events.test.ts` 检查实际工作区操作后的历史事件，以及空历史动作不发完成事件。

现有正式 `--script-entry-check --operation-events-only` 诊断已有原生菜单／表单、真实编辑器历史操作到实际 QuickJS 回调和磁盘回执的覆盖。但其中历史操作由编辑器直接发起，不能单独证明反向 JS 请求。

本轮扩展同一诊断模块：给测试扩展增加 document.write 权限，在实际 JS command 回调中调用 moonsprite.document.undo/redo；经现有 SessionHost、extensionWorkspaceServices、requestHistoryAction 执行，然后通过正式 Runtime 事件桥返回同一 VM 并写原有存储文件。原生给诊断 VM 投递 command 事件作为操作触发，不把它声称为新增一次物理菜单点击。

## 验收条件

- 一次实际画笔事务后，JS Undo 恢复原像素且历史位置减一，事件计数增加一次。
- JS Redo 恢复编辑像素且历史位置恢复，事件计数增加一次。
- 无后续可重做条目时，再次 JS Redo 完成请求但不改变历史、不发 history.redo 完成事件。
- 全部历史事件保留实际原工程身份。
- 既有同一诊断的保存／操作完成／导出／禁用清理检查继续执行；不为此扩展独立程序、预览产物或公共 Editor 头。

## 运行记录

旧版对应4项测试通过，9.74秒：`build/extension-editor-history-legacy.log`。唯一正式程序构建成功：`build/extension-editor-history-build.log`。通过 `start-native.bat` 启动同一正式产物的 `--script-entry-check --operation-events-only` 诊断，实际应用进程30424退出0，5.7935811秒，无错误文件。结果：`build/extension-editor-history-test-owned-20261125/result.json`。使用独立 LOCALAPPDATA/APPDATA，不共用用户恢复配置。

程序 SHA256：`9d2775a68e326995bcc1c6c71d0c4ad338557219a533498eb6ac8ce2a811c216`。来源1224文件和已有快照通过，diff检查通过；来源覆盖不等于整体迁移完成。该诊断使用实际原生窗口及正式请求／事件链，合成事件仅用于触发测试命令，不冒充人工菜单操作、物理输入设备或长期稳定性验收。

本轮关闭前观察到正式程序为首页、零文档标签，正常标题栏关闭后进程已退出；未丢弃作品或删除恢复数据。真实满盘验收另行保持开放：当前进程非管理员，缺少 New-VHD；没有创建或填满用户卷，也没有将受控 ERROR_DISK_FULL 当作真实满盘证明。
