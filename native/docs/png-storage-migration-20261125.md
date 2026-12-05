> 2026-11-26更新：用户明确两类均按PNG标准正确解码，完整52项已零跳过通过并完成正式构建。当前状态见[标准解码收口](png-standard-decoding-20261126.md)，下文为决定前历史证据。

# PNG 存储解码核对与灰度修正（2026-11-25，模块未收口）

本轮推进 PNG 存储解码模块，尚未将整个模块登记为完成。52 个旧版实际样本中，38 个无产品取舍的样本已对齐；14 个涉及旧版缺陷，已向用户提出两项行为选择，等待决定。整体仍 INCOMPLETE。

## 来源与实测

执行 `legacy/src/renderer/src/core/png.ts::decodePng` 及真实 `upng-js`，宿主仅提供文档像素分配与调色板回调。笔刷来源另核对 `brush-library-service.ts` 和 `brushes.ts`。显示对照执行实际 `raster-image.ts::createRasterImagePreview`，并使用 `CanvasReferences.tsx` 对应 HTMLImageElement 加载加 Canvas 读回路径，不声称运行完整 React 组件。

生成 52 个样本，覆盖全部合法 PNG color type／bit depth 组合、tRNS、非隔行与 Adam7、未字节对齐的 9×7 尺寸和 16 位取整边界。夹具生成器定义原始样本及 PNG 存储布局，预期解码像素来自实际旧版函数，没有用原生算法生成期望。

已确认的无取舍差异：

- WIC 对无 alpha 的 16 位灰度转换采用比例缩放，UPNG 和浏览器取通道高 8 位，边界值会差 1。
- WIC 灰度 tRNS 解码清掉全透明像素的 RGB，旧版文档和笔刷保留原始灰度颜色；这些 RGB 必须在工程／笔刷持久化中保留。
- 原生参考图的 16 位灰度显示也存在比例缩放差异。

待用户决定的旧版缺陷：

- 12 个低位深灰度样本：UPNG 的灰度 1／2／4 位展开使用连续像素索引，错误消费行尾填充；部分 Adam7 也存在对应错误。原生当前解码符合 PNG 标准，不能未经用户决定自行把这种差异称为完成迁移。
- 2 个 1 位索引色 Adam7 样本：实际 UPNG 像素重排错误，原生当前按 PNG 标准解码。

两项选择均已通过聊天提出，推荐保留正确解码，但尚未收到决定。没有凭等待时间推定同意，也没有为迁就测试复现这些错误。

## 已实施的必要适配

将 `image_decode.cpp` 已有 WidePngReader、libpng ABI 声明和逐行解码逻辑提取到共享 `png_storage_decode.h`，继续调用已链接的 libpng，无新解码器或算法复制。已核对 `upng-js/LICENSE`（MIT）及当前 libpng LICENSE。宽图仍使用原来的 Skia／libpng 后备路径和相同读取／像素预算；普通非灰度图继续 WIC。

灰度 8／16 位文档和 PNG 笔刷复用该行解码，以保留高字节与透明 RGB；笔刷在像素分配前继续限制 64×64。参考图 16 位灰度从现有输入字节调用同一路径，再复用既有方向处理，持久化原数据不变。低位深及 1 位索引色 Adam7 产品路径尚未因上述待决定事项更改。

参考图对照使用与 `canvas_renderer.cpp` 相同的 Skia straight RGBA 上传到预乘表面的路径，再读回像素比较实际浏览器显示，避免把原始透明 RGB 与 Canvas 显示像素混为一谈。

## 验证边界

`--png-storage` 保留完整 52 项旧版比较入口，当前应因待决定的差异失败。`--png-storage-uncontested` 明确跳过并断言恰好 14 个待决定样本，验证其余 38 项；这不是整个 PNG 模块通过。它核对文档、笔刷、参考图渲染、冷／热预览、代表性 PNG 工程保存重开及旧缓存重算。初次完整矩阵及灰度修正过程分别保留在 `png-storage-initial-matrix.log`、`png-storage-gray-matrix.log`。

38 项定向检查见 `native/build/png-storage-uncontested-ctest.log`，2 项 CTest 共 2.54 秒通过；最终八项相关 CTest 共 10.77 秒通过，见 `png-storage-final-ctest.log`。该集合明确排除 14 个待决定样本。唯一正式 Release／公共头编译成功，见 `png-storage-final-build.log`；来源覆盖 1204 文件与快照通过，架构 722 源文件／302 目标通过，差异空白检查通过。来源登记不代表行为等价，strict 继续预期返回 1。

无新界面、图标、应用版本、工程 schema、外部工程、安装包、发布或用户数据清理；没有新增物理设备／人工图像验收，也未把 APNG 动画或全部色彩配置文件纳入本轮完成范围。
