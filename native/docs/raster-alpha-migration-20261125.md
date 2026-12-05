# 浏览器栅格透明度像素边界迁移（2026-11-25）

本模块承接 BMP／WebP 文档和图片笔刷导入、WebP 缩略图的浏览器透明度取整语义。整体迁移仍 INCOMPLETE；不把本模块扩大为全部图片格式、ICC 或动画播放验收。

## 实际依据

`legacy/src/renderer/src/core/document-files.ts::decodeDocumentFileAsync` 对 BMP／WebP 调用 `raster-image.ts::decodeBrowserRasterImage`，其 ImageBitmap 经 Canvas 后读回 8 位 RGBA。`createRasterImagePreview` 也经过 Canvas，再序列化 PNG。此前原生只把 WebP 全透明像素清零，仍保留不同的半透明颜色值；BMP 则直接保留 WIC 直通 RGBA，与旧版也有差异。

图片笔刷入口为 `platform/brush-library-service.ts::importBrushPath`，经过同一个文档解码、`compositeDocument` 及 `brushes.ts::createImageBrushFromRgba`。源码核对确认新导入的默认单个 RGBA 图层走 `document-composite-region.ts::compositeRegion` 直接复制分支，不额外改变颜色或 alpha。生成器直接执行实际 raster-image 函数；文档仅使用最小像素分配／调色板回调宿主，不声称运行完整 Store 或笔刷库 UI。

## 必要原生适配

共享 `browser_raster_pixels.h` 复用已链接 Skia 的 SkPixmap 通道转换，BMP 原始像素依次预乘、反预乘。WebP 必须直接请求原解码器的预乘输出后再反预乘；实测“先解直通 RGBA 再预乘”仍与旧浏览器不同，已依据实际像素纠正。没有复制舍入算法、改换解码库或引入产品浏览器依赖。

图片笔刷与文档复用同一边界。PNG 文档／笔刷继续使用原 UPNG 语义，不经过浏览器透明度转换。GIF 继续原解码／帧合成；本模块不更改 GIF 动画模型。无透明度的输入跳过转换和临时像素分配；有透明度时仅分配同大小暂存，沿用已有读取／像素预算及候选解码失败路径。

WebP 缩略图直接使用解码器预乘输出，避免再次预乘。现有缩小／PNG 序列化／缓存流程保留，内部缓存升至 v6，使旧 v5 错误像素重算；不删除缓存、改变应用版本或工程格式。参考图现有动画解码链未改动。

## 验证

实际 Edge 执行旧版解码与预览函数；BMP 数据由实际旧 `encodeBmp` 生成，无损 WebP 由已链接 Skia 编码器生成，有损 WebP 由真实浏览器编码。动画输入封装相同的两帧，验证此入口按首帧导入，不冒充完整帧混合／播放矩阵。

16 个样本，每个覆盖全部 256 个透明度值，共 4096 像素，包含四种 RGB 分布、BMP、有损／无损 WebP 与动画首帧。文档、笔刷、笔刷 PNG 存储回读、冷／热缩略图、旧 v5 错误缓存替换、原始文件字节隔离和原生工程保存重开逐像素通过。项目保存不新增编辑历史。

前期直接解直通 RGBA 的 WebP 对照失败，后期文档通过而缩略图失败，均通过统一解码顺序修正。扩大无损样本时测试目标曾缺少 Skia include 路径和 SkColorSpace 完整定义，已补齐；旧二进制不认识生成参数的失败运行不计作验收。最终结果以 `raster-alpha-final-ctest.log` 和正式构建日志为准。

既有 JPEG／WebP 方向、PNG eXIf、额外笔刷格式及 recent-preview 定向回归通过，见 `raster-alpha-ctest.log` 的前六项；该轮新增 alpha 夹具编译失败后的两项不计通过，已在 `raster-alpha-final-ctest.log` 最终两项通过（2.73 秒）。不重复已通过且生产逻辑未再变更的矩阵。正式构建及来源／架构最终状态按本轮最终记录核对。

正式唯一 Release 构建成功，见 `native/build/raster-alpha-final-build.log`；公共头独立编译通过，来源覆盖 1202 文件与快照通过，架构 721 源文件／302 目标通过，差异空白检查通过。strict 因整体未完成保持预期返回 1。没有新增窗口、图标、公开 Editor API、安装包、发布或人工设备验收，不以该模块通过宣布全部迁移结束。
