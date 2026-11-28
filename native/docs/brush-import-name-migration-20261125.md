# 图片笔刷导入文件名规范化（2026-11-25）

本模块对齐图片笔刷导入时的文件名处理。实际来源为 `legacy/src/renderer/src/platform/brush-library-service.ts::brushNameFromPath` 及 `core/document-files.ts::fileNameFromPath`：去目录、移除末尾非空扩展名、JavaScript trim、空名称回退。许可沿用已核对的 legacy/LICENSE。整体迁移仍 INCOMPLETE。

此前原生三个分支各自调用 filesystem::stem，并只去掉空格／Tab／CR／LF。结果 NBSP、BOM、全角空格等未裁剪，且 `.png` 名称不走旧版空名称回退。现在 WIC、WebP、特殊 PNG 路径共同调用 `importedBrushName`，按 JS 的 25 个空白码点裁剪两端，保留内部空格、U+0085 和零宽空格；末尾空扩展名仍保留句点。实际文件测试还发现 filesystem::extension 将 `.png` 视为无扩展名，已按旧 fileExtension 的末尾句点规则提取导入后缀，允许此类合法文件进入既有解码器。原生 filesystem 只适配已解析本机路径，不引入跨平台虚拟路径解析器。

现有默认中文“笔刷”标签保持，helper 可显式接收回退名称。本模块没有把异步工作线程的全部九语言回退登记为完成，也没有改动库文件名消毒、存储、唯一名称、任务队列、批量部分失败、像素或尺寸限制。

开发核对直接从实际旧版提取 unchanged brushNameFromPath，以真实 JS String.trim 执行 55 个输入；结果写入 `native/build/brush-import-name-legacy-oracle.json`。原生既有 pattern-brush-import 测试沿用相同 55 个名称输入，并实际复制已知 PNG 到专属构建目录的 Unicode／`.png` 路径，核对导入名称、完整来源 ID 和像素不变；不删除这些测试文件。保留原绘制／撤销／重做与失败文件断言，不新增测试目标。

最终唯一正式 Release／公共头编译成功，见 `native/build/brush-import-name-corrected-build.log`，共享头触发的完整重编译见 `brush-import-name-final-build.log`。最终 pattern-brush-import 共 0.37 秒通过，见 `brush-import-name-corrected-ctest.log`；最初真实 `.png` 测试的后缀失败保留在 `brush-import-name-final-ctest.log`，不计作通过。来源覆盖 1207 文件与快照、架构 723 源文件／302 目标及差异空白检查通过；strict 因整体未完成预期返回 1。无新增 UI、图标、版本、发布、外部工程或用户数据清理，不声称人工文件选择器／物理拖入验收。
