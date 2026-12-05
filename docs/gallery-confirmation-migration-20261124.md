# 画廊删除确认与九语言（2026-11-24）

## 旧版依据

HomeWorkspace.tsx的deleteGalleryProject通过requestDialog显示home.deleteProject、deleteConfirm、deleteDetail，取消和“删除工程”两选择；成功删除文件并移除最近记录及画廊置顶，失败显示错误并保留当前列表。原生此前复用BrushLibraryDeleteDialog，导致提交标签为通用“删除”且固定中文。

## 修改

改用已经存在的ConfirmationDialog，接通九语言标题/正文/详细风险/取消/删除工程及成功/失败状态，用户工程名原样进入模板。实际采用返回的最小宽度，避免长译文用固定340px宽度截断。原画廊文件准入、DeleteFileW、内置示例删除标记、置顶/最近记录清理和预览列表保持原实现。

## 验证

唯一正式Release构建成功。完整--gallery-check5.702秒exit0：新增九语言共27次取消/Escape/页眉关闭不修改文件/列表/最近记录；以不共享删除权限的真实Windows文件句柄触发Win32共享冲突，删除失败后文件和列表/最近记录均保持并显示错误。原确认成功删除、置顶/最近同步、内置示例不重装、实际打开和10000条目虚拟化检查保留并通过。

已查看本次gallery-delete-confirm.bmp：中文标题、工程名、完整风险说明和两按钮正常；底部共享冲突消息来自本轮失败夹具。其它语言完成实际关闭流程，不宣称逐语言人工视觉通过；俄文字形既有问题保留。

来源1170文件/快照和diff通过，strict因整体缺口仍退出1。全软件迁移尚未完成。
