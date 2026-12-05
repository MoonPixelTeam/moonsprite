# PNG两类标准解码收口（2026-11-26）

用户明确决定：“PNG 两类都按标准正确解码”。本决定覆盖12个灰度1/2/4位（含tRNS、行尾填充、Adam7）样本及2个1位索引Adam7样本，不复现UPNG旧错误。

## 实现与期望来源

文档和PNG笔刷复用现有png_storage_decode.h/libpng逐行路径：扩展全部灰度深度及1位索引，使用已有行填充处理、Adam7合并、PLTE/tRNS展开；保留透明像素RGB及16位高字节行为。没有新增解码库/图标/版本/工程schema。普通其它PNG和既有APNG协议保持。

生成器保留旧decodePng/UPNG的expected及实际浏览器preview/reference，同时从PNG编码前的原始逻辑samples计算独立standard像素（不从原生解码器产出期望）。只有用户批准的14项使用standard，另38项继续比较实际旧版expected；断言总52项且批准样本恰好14。PNG参考图和预览仍与实际HTMLImageElement/ImageBitmap显示比较。全部批准样本增加工程编码保存/重开验证，输入字节保持。CTest入口png-storage替代原38项uncontested目标，完整检查无跳过。

## 已执行证据

- Release image-orientation-tests当前构建成功；完整52项直接执行通过，0跳过。
- CTest png-storage-oracle及png-storage 2/2通过，3.66秒，日志native/build/png-standard-full-ctest.log；每样本实际文档/笔刷/参考图渲染/冷暖预览，旧缓存替换及批准项保存重开均执行。
- PNG eXIf与APNG相邻检查连同旧版oracle生成4/4通过，8.54秒，日志native/build/png-standard-related-ctest.log。
- 唯一正式Release构建退出0，日志native/build/png-standard-formal-build.log；SHA-256：`0142a84f5fda29a37c425f6693524c4d812852c8c5d00f58dce87adbcf1d1f24`。
- 来源覆盖1233文件与来源快照通过，差异空白检查通过。严格整体迁移仍INCOMPLETE，不把来源检查当作全部行为验收。

## 过程失败及限度

首次使用已有png-storage-owned缓存时测试改写一份缓存元数据被Windows5拒绝，没有像素差异报告；未据此宣称通过或诊断外部根因，生产代码不加重试。新的自有目录完整52项通过后，正式CTest在原目录也通过；后续成功不解释最初拒绝根因。新增批准样本计数断言曾被文本替换误插入其它测试函数导致编译失败，已限定在runPng范围，最终构建成功。

本记录收口已登记PNG存储52样本及两类产品决定，不穷尽损坏输入、所有ICC/色彩管理或任意PNG生态，也不替代独立APNG整体验收。没有启动原生窗口/CUA，浏览器仅后台headless生成旧显示oracle；没有访问用户工程、删除数据或发布。整体软件目标尚未完成。
