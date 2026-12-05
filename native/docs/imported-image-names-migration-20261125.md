# 图片文件打开后的文档名称（2026-11-25）

本模块对齐已支持图片文件打开后的文档名称：保留实际文件名、扩展名大小写、Unicode、多个句点和名称内部／两端合法空格。整体仍 INCOMPLETE，不把此项等同于所有打开／恢复／备份语义完成。

实际旧版来源 `document-files.ts::decodeStructuredDocumentFile` 和 `decodeDocumentFileAsync` 在各解码器返回后统一写入 `document.name = fileName`。传给内部像素解码器的临时去扩展名参数不是最终文档名称。旧版同步结构化入口已用实际函数和最小解码器占位宿主执行 18 个名称／来源／filePath 元数据样本；异步浏览器分支的最终赋值另核对真实源码。该宿主不声称验证像素解码或整个旧版 Store。

原生普通 PNG／JPEG／BMP／WebP 使用 path.stem，ASE／ASEPRITE 文件包装器也传入 stem，导致新打开的标签和文档名称丢失扩展名。现仅将两个文件包装器的名称参数改为 path.filename。GIF／PSD 已按完整文件名处理，保持原路径；GIF 签名优先的 PNG 聊天缓存也保留实际缓存名。字节解码 API、自定义 GIF 名称参数、工程清单内部名称、备份／恢复重命名及图片序列名称不变。

原生 Editor 已有的 source-only 保存准入和来源路径设置继续复用。低层 ASE 文件解码包装器仍不自行设置 sourceFilePath，Editor 按原流程赋值；没有用名称修正改变该已有 API 边界。导入名称赋值在候选构造中完成，不新增修改修订、dirty 或撤销记录。

实际原生 19 个文件检查：两种 Unicode／多句点及空格前缀 × PNG、JPG、JPEG、BMP、WebP、GIF、ASE、ASEPRITE、PSD，以及 GIF 内容的 PNG 后缀缓存。使用现有编码器生成输入，核对完整名称、非 ASE 的原来源路径、导入干净状态／无撤销、原生工程保存重开的名称与像素、保存后的原对象名称／身份不变及原图片字节不变。名称期望来自明确的旧版入口契约，像素只是持久化隔离回归，不冒充新增编解码对照。

定向 imported-image-names CTest 共 0.60 秒通过，唯一正式 Release／公共头编译成功，见 `native/build/imported-image-names-final-build.log`。来源覆盖 1208 文件与快照、架构 723 源文件／302 目标及差异空白检查通过，strict 因整体未完成预期返回 1。测试通过后未改变生产源码，不重复无变化的整个图片矩阵。

本轮未修改共享 UI 头、名称输入控件、字体、图标或布局，无应用版本、工程格式、发布、外部工程或用户数据清理。没有新增物理文件选择器／多 DPI／人工标签截图验收。
