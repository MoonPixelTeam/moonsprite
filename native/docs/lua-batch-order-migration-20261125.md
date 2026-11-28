# Lua／MSE 文档事务顺序（2026-11-25）

## 来源与旧版契约

lua-script-service.ts 的 validateResult 先检查整个回执的像素链／类型／操作路径／配额及创建结构，applyResult 才逐批 focusScriptTarget、beginCompound、按原像素和MSE顺序执行、endCompound。语义操作失败只abort当前compound并恢复dirty／revision／contentInvalidation等批次基线；已完成批次保留。ui.notify在操作执行时排队timeout，后续失败不会撤销外部通知。run／dispatch失败须关闭原持久会话，撤销重做仍作用于成功的历史。

## 本轮差异与实现

原生只有浮动／变换／文件／工作区边界使用顺序执行，其余结果会先对全部批次planOperations，导致后续语义错误阻止前面的有效事务和通知。复用现有orderedBrushBatch／brushBatchRollback／逐操作adapter，把所有MSE语义批次纳入同一顺序流程；operationsOnly内部调用保留单操作计划与严格无原始栅格写入约束，避免递归。纯像素结果原有验证与提交不变，仍先验证全部线协议而后按批执行。

锁定图层的metadata操作允许继续同批执行，下一栅格批次／持久回调仍须拒绝锁定目标；内部operation-only验证不再套用外部绘画准入。已完成的锁定事务不能因下一批失败被撤回。复用当前每批COW回滚，保留外部保存／笔刷／通知副作用，未增加文档序列化、历史服务或另一套事务栈。顺序compound的空label按旧版回退fileName和脚本默认名。

## 验证进展

verify-lua-batch-order.cjs在native/build生成Vitest入口，导入真实legacy service／workspace／history／operations；未改legacy源码。原九项服务测试加五项针对性场景共14项通过，7.11秒（lua-batch-order-legacy-playback.log）：当前／后续批次失败、通知、持久会话清理、锁定后元数据、下一批拒绝及非历史播放。平台仅提供脚本回执，事务执行不是桩。原生真实Rust Lua worker产生同类回执，修正前复现通知被丢失（lua-batch-order-before-result.log）。

修正过程中，旧测试对锁定／删除成功事务及播放／面板／通知的“全部预演不执行”预期不符合实际旧服务，按真实旧源码和新增场景改正；各项仍保留失败批次像素／色板／历史回滚和先前事务UndoRedo检查。扩大顺序流程后暴露内部metadata锁检查、工作区后selection.transform分支及浮动稳定像素处理的连接差异，已分别接回既有专用路径；没有删除失败用例或将其改为忽略。诊断构建和失败日志保留，临时逐块诊断输出已从测试移除。

最终完整lua-script-invocation CTest7.00秒通过（lua-batch-order-floating-final-ctest.log），含实际Lua回执、索引／混合格式、Cel链接与替换、色板／资源／样式、1024帧元数据、顺序保存／导出、工作区切换、选区变换、浮动与批次失败／持久回调检查。最终正式Release／公共头构建成功（lua-batch-order-floating-final-build.log）。正式同一程序完整--script-entry-check退出0，57.295秒（lua-batch-order-final-native-result.json），覆盖原生脚本窗口／回调与文档、工作区新建／打开／保存／12格式导出及扩展示例组合；不是人工图像或长期稳定性验收。来源1219文件及快照、架构723源文件／302目标和差异检查通过；strict继续因其它已知迁移缺口失败。整体仍INCOMPLETE；本轮无新界面布局／素材、图像验收、版本、发布、外部工程或用户数据清理。
