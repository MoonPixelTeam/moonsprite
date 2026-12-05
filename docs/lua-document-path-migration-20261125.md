# Lua/MSE 文档文件身份（2026-11-25）

## 实际旧版依据

`legacy/src/renderer/src/store/lua-script-service.ts` 的 buildInvocation 和 `lua-script-operations.ts` 的 buildLuaMseSnapshot 均使用 `document.filePath ?? document.sourceFilePath ?? ''`。这同时约束 `app.activeSprite.filename` 和 `mse.document.info().filePath`；已保存原生工程路径优先于导入图片来源，显式空字符串不触发 nullish 回退。持久回调重新捕获当前文档信息。

原生工程保存路径由会话持有，Document.sourceFilePath 只保留导入来源。原 MSE 序列化和普通 Lua 捕获均只读取后者，已保存工程可能返回空路径或仍返回图片来源。这是元数据功能缺口，不是文件保存失败。

## 迁移

现有 buildMseSnapshot 增加可选保存路径，未提供时保持来源回退，显式空路径保持空值。Editor 的既有快照提供者传入当前会话非空保存路径。InvocationCapture 保留原路径/显式覆盖标记，工作线程在 contextJson 已有 JSON 校验中复用新鲜 MSE 文档路径给普通 Lua 上下文；显式捕获路径覆盖两种投影，避免两套 API 回报不同身份。无 MSE 文档对象的原有无界面捕获仍使用来源路径，null/缺省上下文保持既有处理。

首次运行及持久回调继续共用原捕获器，不新增保存服务、文件读取、路径 owner、Document 字段或 Lua 公共方法。不更改来源、像素、历史、保存状态或回执目标校验。MSE 文档对象沿工作线程现有 WinRT JSON 校验处理，未增加界面线程快照解析或序列化，未复制栅格。生产默认路径保持原快照字符串，不额外序列化；仅既有显式捕获覆盖需要同步MSE路径时重新序列化。

## 验证

- 既有 verify-lua-mse-snapshot.cjs 扩展5个真实旧服务案例：无路径、仅来源、保存路径优先、显式空保存路径、null保存路径回退。平台回执桩仅捕获输入；实际上下文和MSE快照来自旧服务和工作区。连同原5项快照测试共10项9.45秒通过（build/lua-path-legacy.log）。
- 原生初版完整 lua-script-invocation 9.44秒通过（build/lua-path-ctest.log）；随后将路径解析移入既有worker校验后，最终完整调用12.57秒通过，CTest总12.65秒（build/lua-path-worker-final-ctest.log）。新增真实Rust Lua/Client检查三种初始身份及持久Dialog回调前更改保存路径；同时查询两套API，核对Unicode/空格、显式覆盖和显式空路径、来源/revision/history保持。回调通过原Client调度和worker执行，没有伪造Lua结果。
- 来源1222文件及快照通过，strict仍因整体缺口返回1；架构724源/302目标及定向diff检查通过。首次构建暴露WinRT Collections定义头缺失，已显式补入；初次失败日志保留（build/lua-path-build.log）。唯一正式Release/公共头最终构建成功（build/lua-path-worker-final-build.log，exit0），正式产物已更新。没有重复未改的GUI流程；实际Lua查询和持久回调由原生Client/worker测试证明。

本模块不涉及界面布局；未新增物理文件选择器、真实另存为手势或人工图像验收。测试中的会话路径变化验证元数据回调链，不冒充额外一次实际磁盘另存为验收。整体迁移仍INCOMPLETE，无版本/发布/外部工程或用户数据清理。
