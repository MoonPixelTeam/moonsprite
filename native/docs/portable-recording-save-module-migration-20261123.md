# 本地引用与携带录像保存链路（2026-11-23）

## 实际来源与模块范围

本轮完整核对legacy/store/document-file-service.ts的原生保存分支、timelapse-library-service.ts及测试、SaveAsDialog.tsx的includeTimelapse默认false。范围是缩时本地引用／便携副本的快照、写入、失败、保存确认及后续普通保存。原录制采集／智能采样／本地库／工程编解码／备份和恢复方案继续复用。

## 发现与修正

实际旧service在prepareLocalTimelapseSave完成后，便携分支portableTimelapseDocument生成独立副本、逐帧readTimelapseFrame、移除local，完整encodeProjectAsync／writeBinaryAtomic；明确“keep it outside the incremental baseline”。只返回路径与revision，不接受普通encodeProjectSave基线。原生已有worker快照、hydration和原子写入，但成功后统一acceptSaved，误将便携归档替换live sourceArchive与projectId。

本轮Document::acceptSaved增加默认true的installBaseline参数，只在SaveTask的原生portableTimelapse确认时为false；仍校验成功归档／身份、沿原exact判定更新dirty，路径按原成功流程更新。普通保存、图片确认、恢复清理和后台队列不变。首次便携保存保持原空基线；已有基线保留原archive指针与projectId，源录像仍为本地引用，不把hydrate副本回写live。旧版便携输出在另一电脑可独立重开，后续普通保存重新写本地引用；不把携带选项变为持续保存偏好。

复用既有CapturedSave／DocumentSnapshot／native writer／local reader。现有保存编码器已经输出完整ZIP／原子发布，不建立第二种编码算法。便携副本保留未知源metadata／资源的既有读写策略与许可边界。

现有原生临时“仅引用／携带／取消”选择框保留行为，但其说明原单行会越界，现复用已有文字换行及共享DialogLayout按内容计算高度。不能把这个技术适配窗口称为旧版完整另存为表单：旧版单窗口名称、目录／位置菜单、格式、倍率／预设和携带checkbox仍待统一迁移；此缺口明确保留，不借本轮宣称另存为UI完整。

## 验收计划与状态

扩展既有captured-save检查：首次／已有基线×即时／迟到确认×前台／后台8种，实际本地库range读取／完整便携写入／工程独立重开，随后普通保存不读历史字节、输出local引用；缺失录像失败不替换旧目标、不改变源状态。保留原256种实际worker编码／原子写入失败和显式重试断言。

扩展既有native-save实际入口：原生路径选择后取消／Escape／仅本地／携带四决策，便携成功后普通保存、源文件字节和live基线／作品／历史保持。最终唯一正式生产构建portable-recording-save-module-ui-contract-build.log成功exit0，保存核心case-isolation构建成功；全部构建／运行句柄已成功终止。

最终标准CTest captured-save／save-task两项全部通过（2.93秒），报告build/portable-recording-save-module-isolated-core-validation.log；包含新增8种实际便携归档场景／missing-reader失败保护及原256种实际worker失败／显式重试。实际旧timelapse-library-service六项通过，日志build/portable-recording-save-module-legacy-tests.log。

完整native-save-check 1×／2× exit0（8.36／7.12秒），报告build/portable-recording-save-module-final-ui-validation.json；不仅新增四个便携选择和后续普通保存，原完整异步／旧代际／队列／后台／元数据／失败重试／恢复及关闭断言也保留并通过。已查看最终实际2× Release/native-save-ui-owned/19868-147305765/portable-choice.bmp：说明完整换行，三个操作与标题正常，不越界。源码1139文件登记／快照及diff通过，strict保持exit1、allLegacyAligned=false。

本模块的本地引用／携带录像保存数据与确认链路完成本轮迁移及定向验收；完整另存为表单及全软件替换验收仍INCOMPLETE。

## 保留边界

完整另存为原生表单、所有硬件／长时录制／格式及资源极限、全软件替换验收仍未完成。来源覆盖不等同于行为等价。无版本／发布／分支修改、无用户工程／录像／恢复／会话／缓存删除。


## 过程失败与修正

首轮正式构建因新native-save夹具缺少project_file.h声明失败，已只补头文件后增量构建通过。初次UI异常退出的原始错误为“Normal save after portable did not start”：夹具错误要求saveProject异步启动返回true，而既有savePath明确返回false，完成结果接管关闭／打开后续流程。现改为检查Pending::Saving并等待原finish，不修改生产返回契约。错误断言触发main的std::exit时worker仍在写入，观察到worker读取流locale的后续访问异常；debug/stack证据保留，未将其计为产品便携输出失败或改标准库。修正后完整双倍率流程通过。

原captured-save失败矩阵在多个独立用例中反复复用destination.png／destination.ico，标准CTest两次出现Windows5拒绝替换；独立根cwd运行曾通过，日志保留，不据此宣称标准环境通过。现各独立fault／background／source-only用例各自持有目标目录，同一用例的失败与显式重试仍使用同一路径，所有原断言保留。最终标准CTest通过，未给生产原子writer增加等待／盲目重试，也未声称已证明Windows锁的外部来源。一次根cwd测试生成的40784-146838109夹具已完整移动到native/build/test-tmp/captured-save-owned/40784-146838109-root-invocation，未删除数据。

## 功能—证据矩阵

| 功能 | 实际承接与证据 |
| --- | --- |
| 默认本地引用保存 | 原Session flush／本地库／原生编码，普通输出保留local／空data且不hydrate；原录像字节不删除 |
| 携带录像副本 | 原CapturedSave冻结快照、reader逐帧读取、移除副本local、完整原子ZIP；实际工程独立重开验证PNG字节 |
| 成功确认与路径 | 原SaveVersion exact／旧代际和所有者校验；只便携确认不安装live sourceArchive／projectId，成功仍更新目标与保存状态 |
| 首次／已有基线／后台／继续编辑 | 八种真实worker组合，原基线身份与live local引用、作品／修订／历史保持；旧代际保持dirty |
| 缺失录像与失败／重试 | 缺失reader在替换前失败，旧目标和源状态不变；原256组写入／编码／验证／备份失败和同用例真实重试通过 |
| 便携后普通保存 | 普通输出回到local引用，历史reader调用数不增加；便携副本独立保留或按用户当前目标正常覆盖，原来源文件字节保持 |
| 实际入口与显示 | 当前原生路径／便携选择的取消、Esc、本地、携带四分支双倍率通过；最终2×说明和操作截图核对。完整旧版另存为单窗口表单未计完成 |


后续状态：本记录保留的完整另存为表单缺口已在同日[完整另存为模块](save-as-form-module-migration-20261123.md)完成本轮迁移及定向验收；本文原有边界是当时状态，不再作为当前未迁移表单的结论。
