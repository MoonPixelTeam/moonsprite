# Lua / MSE 能力查询与原生宿主对齐（2026-11-23）

本轮完成能力查询模块收拢。`mse.isSupported("document.create")` 和 `mse.isSupported("io.export")` 此前仍返回 false，尽管实际原生 WorkspaceHost 和 ExportHost 已接入并有新建／导出完整流程。这会让按能力查询分支的脚本跳过已经可用的功能。

## 旧版来源和原生适配

- `legacy/src-tauri/src/platform_scripts/mse_api.rs` 的 MODULES、install 和 is_supported_path：逐方法 implemented、模块 stable、空白／mse.前缀及未知路径行为。
- `legacy/src/renderer/src/store/lua-script-operations.ts` 的 document.create／io.export 分支；`lua-script-service.ts` 的有序执行、当前工作区和事务边界。
- 原生 `editor_lifecycle.cpp` 已将 WorkspaceHost 连接 runScriptWorkspace，将 ExportHost 连接 runScriptExport；`lua_script_result.cpp` 保留有序执行、预检和失败边界。

删除 build.rs 中过时的两项禁用名单及生成的能力查询替代模块，直接引用原始 mse_api.rs；保留 Lua Cel 借用生命周期的必要适配、旧协议和资源限制。原始能力查询测试也不再改写 stable 为 partial。能力声明不改变实际导出／新建的参数、取消、失败或历史行为。

## 验证

- 唯一正式 Release 及 lua-script-runtime-tests／lua-script-invocation-tests 构建成功：`native/build/mse-capability-alignment-build.log`。
- 三项 CTest 全部通过，共31.61秒：lua-script-runtime 0.25秒、lua-script-invocation 8.94秒、lua-runtime 22.33秒。工作线程遍历全部方法，验证 implemented／isSupported／模块状态一致、空白／前缀和未知路径；查询不产生批次。
- 正式 `--script-entry-check` 退出0，19.345秒：新建文档与12格式导出在能力断言通过后执行，保留原先的实际文件输出、工作区切换、事务、取消、失败及后续调用检查。见 `native/build/mse-capability-alignment-ui.json`。
- 首次 GUI 启动未获得可靠退出码；等待其结束后用 Start-Process -Wait -PassThru 重跑取得上述退出0，未将空退出码计为成功。

这证明已登记 MSE 能力列表与现有宿主接入一致；不是全部 API 任意参数／组合等价、Aseprite 全兼容或全软件替换验收。整体仍 INCOMPLETE，严格来源检查仍须因剩余缺口失败。本轮没有界面布局变化或新增图像验收结论，没有版本、发布、外部工程或用户数据清理。
