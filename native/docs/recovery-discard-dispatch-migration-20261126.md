# 放弃恢复草稿的任务启动与前驱所有权

旧版依据：`workspace-commands-recovery.ts::discardRecovery` 在派发删除前抑制相关会话自动恢复，失败保留记录及来源并报告 discardError；`recovery-service.ts::delete/enqueue` 按前驱顺序执行删除，即使前一保存失败也不阻止后续显式放弃。

原生原先把会话 future 移进局部 vector，再直接移入 std::async 捕获；若线程创建同步拒绝，捕获析构可能等待实际异步任务，原会话不再持有future，同时提前发布的discard ID没有结果future。原路径没有该边界的错误回执。

现将派发提取到现有 editor_recovery.cpp，接口在 editor_recovery_discard.h，仅被编辑器及后台测试使用。先为前驱集合分配容量，再移动future；可恢复共享所有权覆盖任务捕获/线程创建失败。在拒绝时把future归还原会话，保持suppressed且返回错误；成功时由后台等待全部前驱再执行已有owned删除。成功接受任务后才通过无抛出的swap发布discard ID。已有磁盘删除失败仍由homeRecoveryTick接收，不预先删列表或清来源。不添加自动重试。

后台定向 `editor-recovery-tests <自有目录> --discard-dispatch-only` 通过：bad_alloc、线程资源system_error、无效future及非标准异常四类；两个未完成前驱的future均归还，不等待它们完成；重复会话指针不会重复移动future，其他会话不被抑制或移走任务；原记录及来源保留。在显式重试时实际std::async等待两个前驱，第一个失败不跳过第二个；第二个完成后只删除测试自有恢复记录，作品像素/dirty/历史不变。

首次正式构建的架构门禁拒绝将依赖Editor的声明命名为底层recovery头；已将其明确归属为editor_recovery_discard.h，未放宽门禁。测试构建既有storeChild wchar_t→char警告保留。

来源覆盖1229文件及来源快照通过；最终Release程序与定向测试构建退出0，重跑放弃派发定向检查退出0。正式程序SHA-256：`e63191a2d28e8062130d119fb102b89531f1ed41e1852e22a9c0162af808ad37`，构建日志 `native/build/discard-dispatch-build.log`。没有启动桌面或删除用户恢复数据；实际按钮错误提示、历史child9436、真实满盘和长期设备验收不由后台检查证明。
