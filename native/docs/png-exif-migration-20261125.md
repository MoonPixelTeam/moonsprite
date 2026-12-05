# PNG eXIf 分入口迁移（2026-11-25）

本模块完成 PNG 方向元数据在文档导入、图片笔刷、最近工程缩略图及画布参考图中的已核对语义。整体迁移仍 INCOMPLETE；APNG 动画、ICC、全部 PNG 元数据和硬件交互不在本模块验收范围内。

## 旧版依据

- `legacy/src/renderer/src/core/png.ts::decodePng` 实际调用 UPNG，文档保留原始像素顺序；`brushes.ts::decodeImageBrush` 复用该入口，PNG 笔刷也不应用方向。
- `raster-image.ts::createRasterImagePreview` 实际通过 ImageBitmap 和 Canvas 显示；`CanvasReferences.tsx` 使用 HTMLImageElement。生成器分别执行真实旧版函数及该浏览器加载路径，参考图并非整段 React 组件运行验收。
- 浏览器只使用首个 IDAT 前、CRC 正确的第一个 eXIf。该块 TIFF 无效、空内容、方向非法或错误类型时仍消耗该位置；坏 CRC 的块跳过，后续合法块可生效。IDAT 后的标记忽略。像素结果以实际 Edge oracle 为准，版本写入样本 JSON。

文档 oracle 仅提供最小文档分配和调色板回调宿主，运行原 decodePng 和真实 upng-js；不代替完整 Store、调色板或旧版 UI 验收。

## 原生适配

继续使用已有 WIC 原始 PNG 像素；文档和笔刷不增加方向处理。显示入口使用共享、有边界检查的 PNG 块扫描，复用当前 Skia SDK 的 SkExifMetadata TIFF 解析和 SkPixmapUtils::Orient 整数转向；不复制解析／旋转算法。已核对 Skia BSD 与 UPNG MIT 许可，浏览器仅用于开发测试，产品没有浏览器依赖。

缩略图的私有 PNG 解码副本去掉 eXIf，方向仅从原始输入解释一次；坏 eXIf CRC 不再使整张预览失败，其它既有块 CRC 校验保持。参考图 WIC 解码保留原始像素，再应用一次浏览器方向；实际样本已覆盖重复、坏块及后置标记。原始文件和持久化字节不变，方向复制不插值，既有读取／像素预算及候选加载错误路径保留。

内部缓存从 v4 升至 v5，已有错误方向缓存正常重算，不删除缓存或改应用版本。去掉前轮重复的 orientation include 和完全重复的头文件归属登记；公共头编译检查补入 zlib 依赖。

## 验证

30 个实际旧版样本：八方向 × 两种 TIFF 字节序、无标记、非法数值／类型／IFD、空块、重复、坏 CRC、IDAT 前后位置。四个原生生产入口逐像素比较，缩略图冷／热缓存、合法但错误的 v4 缓存替换、原始字节不变及代表性原生工程保存重开通过。PNG 文档保持 UPNG 原方向，显示入口使用浏览器方向。

既有 47 个 JPEG／WebP 静态及 5 个动画 WebP 样本继续通过。四项 CTest 共 6.02 秒全部通过，见 `native/build/png-exif-ctest.log`；正式唯一程序 Release 构建成功，见 `native/build/png-exif-final-build.log`。来源覆盖 1200 文件及快照检查通过，架构 720 源文件／302 目标通过，差异空白检查通过；strict 按整体未完成预期返回 1。无新增窗口或控件，不声明人工图像／设备验收。
