# 首次启动与二次实例文件投递迁移（2026-11-22）

本轮收拢原生首次启动／二次实例文件请求的来源、顺序、忙碌延后和文档保护。正式程序及限定实际检查通过；系统文件关联安装、Explorer真实双击、硬件／DPI和长期替换验收仍保留，整体迁移INCOMPLETE。

## 实际legacy契约

legacy/src/renderer/src/components/app/useAppDocumentIO.ts的takeStartupFiles分支逐个处理全部.msext扩展包，然后仅将其它路径交给workspace.openPaths；取消安装仍继续打开后续文档。首次启动不经过routeExtensionFileDrops，也不播种document-drop-service的一秒去重缓存。

二次实例由legacy/src-tauri/src/lib.rs的single-instance回调投递app:file-drop，经过platform/document-drop-service.ts和useAppDocumentIO的共享claimPaths：保留扩展自定义文件接收、去重和普通文档／图片序列逻辑。原生原先把两种来源都直接送入共享拖放，遗漏首次启动差异。

本轮直接执行实际旧源码中的启动then回调与core/extension-packages.ts分类函数，记录混合包取消、仅包取消、打开后组件失活三组调用序列，见build/native-document-delivery-legacy-oracle.json。不是手写近似排序函数。

## 原生承接

- 复用native_document_launch.h的原Win32单实例／UTF16消息／激活与FIFO队列。初始enqueue携带startup标记，收到的WM_COPYDATA仍为secondary；pump新增可选首次启动消费者，原两参数调用保持兼容。繁忙时保留来源与顺序，不重复抢焦点。
- native_document_open.h仍复用既有文档DropMessage路由；增加只绑定当前消息指针的临时来源属性，RAII恢复原属性。嵌套弹窗期间其它消息不会继承启动身份，没有增加公共Editor接口或另造文件服务。
- Editor在消耗路径和去重缓存前检查现有模态、脚本保存、活动笔画及指针捕获；未就绪时不确认，主循环以后重新投递。后台读取／原文档发布的原有保护不变。
- 首次启动绕过扩展自定义拖放及物理目标识别，先走原扩展安装确认，然后沿现有图片序列／工程打开流程处理文档。共享最终打开批次也按实际legacy先处理包，再处理其余文件；没有重写安装器、解码器或撤销系统。
- 二次实例继续使用原扩展路由／一秒去重／普通打开。核对确认原代码已有重复通知确认逻辑，本轮保留并验证，不能把它算成新实现的修复。外部打开错误沿原错误聚合，标题明确为外部文件。

## 相关实际回归修正

实际UI诊断触发0xc00000fd。保留异常现场并通过正式程序链接地址定位到Document::commitFloatingPasteImpl、settleProjectGesture、addProject／acceptOpen链路。实际legacy workspace-commands-selection-floating.ts::commitFloatingPaste在没有pendingPaste时立即返回；原生虽在重型实现开头检查，但C++栈帧已提前分配。将同一空操作检查放在轻量入口、既有selectionOperation RAII之后；浮动存在时的算法、历史和通知不变。

同时将旧GIF诊断与新增投递诊断置于独立noinline调用帧，并把诊断中的大Document夹具／暂存副本放在堆上；原断言保留。没有增大正式程序栈，最终PE栈保留量仍为1MiB；不把夹具栈布局问题解释为功能验收通过。

完整旧回归随后暴露一条过时的备份期望：要求.bak成为可覆盖工程路径。实际legacy core/document-files.test.ts明确要求备份name去掉.bak、filePath为null、sourceFilePath为undefined。原生生产代码已如此处理，本轮只把旧回归改为严格空保存／源路径及chooser.moonsprite名称检查，保留原像素、项目数量、dirty原工程保护、备份原字节不变检查；没有改变备份生产逻辑。实际该旧测试文件14项通过。

## 验证

唯一正式Release最终构建退出0（build/native-document-delivery-backup-check-build.log），仍为native/build/Release/moonsprite-native.exe，启动器不变；无外部工程／preview／版本／发布。

最新正式程序：

- --timeline-gif-drop-check --native-document-delivery-only退出0：真实扩展包检查／安装确认框先出现，点击取消后两个真实原生工程按顺序打开；以受控宿主Bridge回调观察首次启动不触发自定义接收／不写去重、二次实例保留接收及重复确认；活动笔画、捕获、脚本保存和设置页期间不消耗请求；原属性恢复、已有标签激活与原dirty会话／像素／历史不变。此处不是完整JS VM扩展的再次端到端验收，没有安装该测试包。
- 完整--timeline-gif-drop-check退出0：保留已有GIF时间轴／多文件／URI／去重／失败兄弟文件、备份、异步读取／进度、缩时与格式等全部现有检查，以上备份期望按实际legacy纠正。
- --canvas-resize-check退出0，沿用相关浮动／临时捕获和取消事务检查。
- 既有native-document-launch-tests退出0：新增首次来源／忙碌重试／单次激活和secondary不能误进首次消费者断言；原真实子进程IPC、UTF16路径、空激活、重入保护和坏消息检查仍保留。
- 实际legacy document-files.test.ts一文件14项通过，日志build/native-document-delivery-legacy-document-files.log；无全量回归或新测试目标。

实际UI投递记录为build/Release/native-document-delivery-owned/passed.txt。来源／架构／Editor／diff检查另外记录。没有新增视觉组件／图标，不把日志或文档检查称为Explorer系统验收；未修改当前系统关联、关闭用户正在使用的实例或删除用户数据。
