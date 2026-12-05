# 工程 ZIP64 容器兼容模块（2026-11-25）

本模块在现有内存 ZIP 读取器和工程／恢复归档写入器内补齐 ZIP64 元数据，不引入另一套归档框架。默认输入、展开及资源预算仍为256 MiB，默认最多100000条目；没有扩大到任意大于4 GiB的资源或存档。整体软件迁移仍 INCOMPLETE。

来源为 legacy/src/renderer/src/core/project-format-zip.ts 的 projectZipDirectory、project-format-decode.ts 的实际 unzipSync 回退，以及 project-format-encode.ts／project-format-save.ts 和原 sparse raster 编码。旧版快速目录在ZIP64哨兵字段上返回null，实际 decodeProject 改用 fflate 解码。已执行本机真实 fflate 0.8.3，并核对其 MIT LICENSE；未复制第三方解码器源码。C++沿用现有 parser、zlib、字段预算、CRC、存储源共享和原子文件接口，仅适配 ZIP64 容器元数据。

## 实现与边界

- 解析 ZIP64 EOCD／locator、64位计数、中央目录按哨兵字段条件排列的0x0001扩展，以及本地头ZIP64长度。64位值先检查，再在现有资源表示范围内收窄，避免截断后绕过预算。
- 保留stored／raw-deflate、数据描述符、CRC、本地／中央头一致性与中央目录边界检查；分卷、加密及不支持的压缩方式继续拒绝。ZIP32恰好65535条目且无locator的合法边界同样接受。
- 资源数达到65535时，现有写入器增加ZIP64目录计数记录；普通工程继续原ZIP32路径。预算包含增加的76字节ZIP64目录尾部；压缩和原子保存流程不变。
- 保留manifest语义准入。ZIP64支持不等于接受未登记的任意资源、未知图层或超出既有工程语义／内存限制的内容。

## 实际验证

1. 执行真实旧版目录函数与fflate：12种ZIP64变体通过，覆盖stored／deflate、仅本地扩展、各条件字段、普通EOCD字段加ZIP64记录、数据描述符、注释、空目录和65536条目；另外验证ZIP32的65535条目边界。原像素／稀疏数据来自旧版实际编码器。
2. 原生project-reader通过上述输入，保留所有有效负载与stored backing策略，并拒绝缺失／截断扩展、损坏定位／目录、64位溢出、分卷、CRC／本地长度不一致和预算超限。原生写入65535／65536条目后自行重读成功；真实旧版fflate也读取成功并保留首尾非空负载。
3. 合法2×2工程仅替换为ZIP64目录封装，走生产readProjectManifest → prepareEditableImport → createEditableDocument → saveDocumentAtomic → 重开；像素、工程／图层／帧／Cel身份、实际资源和历史保持，条目预算失败不修改文档。小工程重存使用原有ZIP32路径。
4. 现有verify-native-project-with-legacy.cjs执行真实旧版decodeProject，成功读取ZIP64输入和原生重存的两个工程，核对实际画布／帧／Cel／色板／像素。
5. CTest project-reader与extension-runtime-directory通过，共1.07秒；现有project-save通过，共0.93秒。唯一正式程序构建成功，随后只增加／修正验收夹具并构建测试目标，没有生产改动后漏更正式程序。

原完整工程夹具误添65536个未登记资源，按既有manifest规则被拒绝；保留失败日志，已改为合法工程的ZIP64封装，未放松资源校验。大计数读写保留独立有效归档检查，不把该夹具失败作为应用缺陷或删除原断言。

证据位于 native/build/：project-zip64-module-final-build.log、project-zip64-contract-ctest.log、project-zip64-save-regression.log、project-zip64-project-final-validation.json、project-zip64-real-legacy-project-validation.log，以及project-reader-fixtures/zip64-legacy-validation.json和zip64-native-output-legacy-validation.json。来源／快照及差异检查通过。

本结论收口既有预算内ZIP64容器读写及上述工程链路，不代替所有导入格式／工程语义组合、物理桌面输入、硬件断电或全软件替换验收。本轮无界面、图标、公开头、工程schema、版本、发布、外部工程或用户数据清理。
