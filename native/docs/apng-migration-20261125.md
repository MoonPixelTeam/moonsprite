# APNG 各入口与参考图动画迁移（2026-11-25）

本模块承接 APNG 文档首帧、图片笔刷首帧、最近工程缩略图与画布参考图播放，覆盖各自不同的首帧、失败、元数据容错、取色和持久化语义。全软件迁移仍 INCOMPLETE；前轮低位深灰度／1 位索引色 Adam7 的两项用户选择仍待回复，本轮没有代替用户决定。

## 真实旧版依据

- `legacy/src/renderer/src/core/png.ts::decodePng` 调用实际 UPNG 的 `decode`／`toRGBA8()[0]`，仅导入第一动画帧，不生成工程时间轴。`brush-library-service.ts` 与 `brushes.ts` 复用文档首帧。
- `raster-image.ts::createRasterImagePreview` 使用浏览器第一合成帧；默认静态 PNG 不参与动画时，预览也取动画首帧。首个动画补丁只有局部大小时，UPNG 文档按其返回数组顺序复制到画布开头，浏览器则按实际偏移放置。保留两个入口的原始差异，没有自行统一。
- `CanvasReferences.tsx` 用 HTMLImageElement 显示、播放，并以 Canvas `drawImage(element, …)` 取色。实测 DOM 图像已播放下一帧时，Canvas 取色仍读首帧，原生 APNG 取色据此保留首帧。

生成器直接运行实际 `decodePng` 和 `createRasterImagePreview`，文档仅使用最小像素分配／调色板回调宿主。动画像素、时长和循环来自实际浏览器 PNG ImageDecoder；另以透明背景 DOM 元素截图核对实际 HTMLImageElement 的首帧与下一帧，避免把 Canvas 始终返回首帧误判为 DOM 不播放。开发期用已安装 Edge，产品没有浏览器依赖。

已核对 UPNG 的 MIT、libpng 与 Skia 的许可，以及现有 MoonSprite Source-Available 1.0 来源。未获取到的外部 Chromium 源码没有作为实现或验收证据；最终依赖实际浏览器输出与现有已溯源原生组件。

## 原生适配

`png_animation.h` 仅新增 APNG 容器／播放适配：有界读取 acTL／fcTL／fdAT，保存不可变原始 SkData 的偏移片段，复用现有 libpng／SkPngDecoder 解码单帧 PNG 补丁。没有引入另一套 PNG 解压器。原生入口继续使用已有 256 MiB 工作预算、实际帧数上限及笔刷 64×64 准入；工作预算计入五份 RGBA 工作表面，不按不可信声明帧数分配内存。

直通 RGBA 补丁复用既有、来自 `raster.ts` 的 `blendLayerRow` 普通合成，再复用原生 Canvas 通道转换。早期 Skia 预乘 SrcOver、UPNG 截断合成都在半透明重叠样本上失败；最终已有直通图层合成器与浏览器像素一致，不新增近似舍入公式。

参考图承接 Source／Over、None／Background／Previous、局部帧偏移、有限播放次数与无限循环。零分母按 100 处理；浏览器将分数时长截到整数毫秒，≤10ms 延迟按既有动画宿主规则钳至 100ms。继续使用原生参考图时钟、缓存、上传、错误路径及工程隔离；大跨度时间直接跳过完整循环，再重建目标循环内需要的帧，避免重放百万次循环。有限播放结束保留末帧。

APNG 的首帧取色缓存独立于正在播放的显示像素，现有 Controller 统一通过 `samplePixel` 读取。没有新增控件或布局；已阅读 UI 规范，现有选中、坐标、缩放和素材不变。原始 DataURL／编码字节继续持久化，播放和取色不写工程历史。

文档仍取 UPNG 首帧；其首帧 Previous disposal 导致解码失败的既有行为也保留。为保持旧版导入的失败时机，文档路径验证所有实际帧的解压，而不是忽略后续损坏帧。

缩略图复用现有采样与缓存流程，缓存内部版本 v7 会重算 v6 的错误默认静态图，不删缓存或改变应用／工程版本。

## 元数据与失败边界

实际输入证明 UPNG 忽略动画块 CRC、序号和声明帧数；文档路径据此按实际帧读取。浏览器路径分别承接：首个序号／fcTL CRC 错误拒绝；acTL CRC 错误或声明 0 帧回退静态 PNG；声明不足限制播放帧数，声明过多只使用实际可读帧；后续 fcTL CRC 错误保留已完成的有效帧。首帧压缩数据损坏时各入口均拒绝。没有用一种统一的严格解析策略覆盖这些实际差异。

完整块边界、尺寸、帧位置和工作集仍有检查；不声称穷尽所有任意损坏文件组合、ICC 或前轮仍待用户决定的 PNG 解码缺陷。

## 验收

19 个实际旧版样本覆盖：默认图参与／不参与动画、局部首帧、半透明首帧与重叠补丁、三种 disposal、两种 blend、有限／无限循环、零／短／分数时长、零分母、首帧 Previous 的导入失败、损坏首帧，以及 CRC／序号／声明帧数边界。

核对文档、笔刷与笔刷 PNG 回读、冷／热预览、旧 v6 错误缓存替换、参考图各帧像素、帧期限前后、循环结束／重启、大跨度时间、动画期间首帧取色、原生工程保存重开、原始参考图字节和输入文件隔离。参考图重开后按原文件重新播放；文档仍为旧版的单首帧工程。

最终唯一正式 Release／公共头编译成功，见 `native/build/apng-complete-final-build.log`；13 项定向 CTest 共 15.73 秒通过，见 `apng-complete-final-ctest.log`。相关回归包括原 JPEG／WebP、PNG eXIf、BMP／WebP 透明度、38 个无争议 PNG 存储样本、recent-preview 及 24064 组参考图几何／格式检查；另 14 个待用户选择的 PNG 样本继续明确排除，未混算为通过。来源覆盖 1206 文件与快照、架构 723 源文件／302 目标及差异空白检查通过，strict 仍预期返回 1。

本轮没有原生 GUI 人工截图或物理取色手势验收；浏览器 DOM 截图是旧版动画证据，不冒充原生 UI 图像验收。
