# JPEG方向与WebP元数据兼容模块（2026-11-25）

本模块完成JPEG八种EXIF方向在工程导入、图片笔刷、画布参考图和最近工程缩略图中的承接，并保留实际旧版浏览器忽略WebP EXIF方向的行为。全软件迁移仍 INCOMPLETE；本结论不扩展到全部图片格式、色彩配置文件或全部工作区／脚本组合。

## 真实来源与适配

实际执行 legacy/src/renderer/src/core/raster-image.ts 的 decodeBrowserRasterImage、documentFromRgbaImage、createRasterImagePreview。只以最小宿主提供文档像素分配和调色板回调，解码、ImageBitmap、OffscreenCanvas、取像素及预览PNG都用真实浏览器API；不把该宿主称为完整Store或调色板验收。浏览器版本与输入记录在生成的oracle.json。浏览器仅用于开发期生成对照，软件继续使用原生WIC／Skia。

旧版JPEG默认ImageBitmap按方向显示；实际WebP样本（含直接TIFF及Exif前缀）忽略方向。初次把WebP也当成需要旋转的假设被真实运行否定，最终以实际像素结果承接，未新增WebP自动转向功能。JPEG非SHORT类型、越界方向值与损坏IFD的默认行为也按真实浏览器核对。

复用既有WIC元数据读取和已链接Skia的公开 SkPixmapUtils::Orient，后者使用整数像素复制，不进行插值或颜色转换。已核对Skia BSD许可，未复制其算法源码。JPEG在生成文档／笔刷／参考图之前转向，缩略图在原有缩小采样之前转向。普通PNG／BMP和原编码、颜色处理、持久化接口保持原路径。

SkAnimatedImage会解释WebP方向，因此只在参考图解码的私有SkData副本中移除浏览器忽略的EXIF块并同步VP8X标记；ICC、图像块及原始持久化数据保留。继续复用现有动画时长、循环和缓存，不增加每帧逆旋转。RIFF结构不完整时仍交给原解码器判定，不另建通用格式框架。

有JPEG转向时临时持有同大小RGBA输出；无转向时不新增像素复制。既有尺寸／单幅像素及输入预算继续使用，内存失败在候选加载阶段传递。原文件字节与来源路径保留，原生工程保存重开不会再次应用已消费的方向。缩略图缓存内部格式升级至v4，旧v2／过渡v3像素正常重算，不删除用户缓存来绕过问题；应用版本号和工程schema未改。

## 验收

- 实际浏览器47个静态样本：JPEG／WebP、两种TIFF字节序、八方向、无标记、0／9／65535、损坏IFD、错误类型及WebP直接TIFF边界。
- 原生四个生产入口逐像素核对；缩略图包括冷／热缓存，合法但错误的旧v2／v3 PNG缓存会被替换，原文件字节不变。代表性JPEG／WebP走实际原子工程保存与重开，并核对像素、尺寸和编辑历史隔离。
- 5个带不同EXIF标记的动画WebP，参考图首帧、下一帧和循环帧与实际旧版对照一致，原动画状态机保留。
- image-orientation-oracle、image-orientation、pattern-brush-import和recent-preview通过。旧canvas-references检查最初因窄字符CLI参数误读中文路径失败，已将测试入口及oracle参数改为UTF16 filesystem::path；原24064组几何、事务、格式、动画检查随后通过，未移动工程或删减断言。

构建与修复过程保留日志：早期误用SkAnimatedImage私有函数、缺少WinRT集合定义／Windows GetObject宏冲突均已改正。缩略图镜像失败定位为重复应用方向，已去重；最初对SDK方向能力的推测不作为最终结论，最终继续使用一次原SkCodec方向值。只在最终通过后登记验收。

正式固定程序构建日志 native/build/image-orientation-final-regression-build.log；像素与相关回归见image-orientation-final-ctest.log，参考图最终通过见image-orientation-reference-final-ctest.log。源输入和期望为native/build/image-orientation-owned/oracle.json。来源／快照、架构及差异检查通过。

没有新增图标、窗口、公开Editor API、版本发布、外部工程或用户数据清理。本次没有物理文件选择器、设备／多DPI、峰值内存或全部ICC／PNG eXIf兼容验收；不以本模块通过代替这些范围。
