# GIF 图片笔刷完整解码边界（2026-11-25）

本模块对齐 GIF 图片笔刷的完整解码／失败边界，保留逻辑画布、首帧、偏移裁切、尺寸限制和资源身份。整体迁移仍 INCOMPLETE，不代表所有 GIF／任意损坏组合均已验收。

实际来源为 `brush-library-service.ts::importBrushPath` → `document-files.ts::decodeDocumentFileAsync` → `gif-import.ts::decodeGifAnimation`。旧版实际 gifuct-js 解压全部帧，compositeGifFrames 创建合成帧，再从默认单 RGBA 图层提取首帧作为笔刷；不是只验证第一图像块。PNG 后缀的 GIF 聊天缓存同样经过结构化 GIF 路径。已核对 gifuct-js MIT 和 legacy/LICENSE。

真实旧版 14 个输入核对确认：现有原生 WIC 首补丁的逻辑画布、透明像素、偏移及裁切已一致，但后续帧截断时仍可能成功创建笔刷，旧版拒绝。现 GIF 后缀及 PNG 后缀且有 GIF 签名的导入直接复用 `openGifAnimation`，完成全部帧验证后才取首帧创建笔刷。不新增解码器、帧合成或修复算法，也不把 JPEG／BMP 浏览器首帧路线改为完整动画导入。

64×64 笔刷尺寸在合法 GIF 头的逻辑画布处预检，避免为超限笔刷展开整套动画；完整候选继续使用原 GIF 256 MiB 工作预算、帧数、WIC 解压和既有合成／调色板路径。复用文档解码带来的 core 链接依赖在 moon-pattern-import 显式登记。原 worker 顺序仍是 `importPatternBrush` 成功后才 `library.save`，因此失败不会进入新资源保存，不改批量成功／失败累计及已有激活资源的逻辑。

生成器直接执行原 `gif-import.ts`、实际 gifuct-js 与 compositeGifFrames；仅提供文档分配／调色板／ID 宿主。输入复用已有 offset.gif 和现有 GIF 导出器生成的三帧文件，修改真实块的逻辑画布和位置，不通过任意字节模式定位图像描述符。原生期望来自实际旧版，不由原生被测合成器生成。

14 个样本包括 1×1／2×2／64×64／超限画布、两帧／三帧、补丁在原点／边缘／画布外及偏移 100、GIF 内容的 PNG 后缀、后续帧截断和头截断。检查准入、首帧逐像素、PNG 笔刷存储回读、名称／来源 ID 及原始文件字节不变。最初完整矩阵明确暴露后续截断误接纳；实际修正后才计通过。

初次正式目标成功，但额外格式独立测试链接暴露 moon-pattern-import 对 core 的隐含依赖，已补入真实库依赖后重建，不以旧二进制当作最终结果。最终唯一正式 Release 与独立导入测试构建成功，见 `native/build/gif-brush-final-corrected-build.log`；4 项定向 CTest 共 0.76 秒全部通过，见 `gif-brush-final-ctest.log`。来源覆盖 1208 文件与快照、架构 723 源文件／302 目标及差异空白检查通过，strict 仍按整体未完成预期返回 1。无新 UI、图标、版本、发布、外部工程或用户数据清理；没有新增物理文件选择器／取消手势验收。
