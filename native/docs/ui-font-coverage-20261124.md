# Fusion Pixel 10px 九语言字形核对（2026-11-24）

> 2026-11-26后续：用户委托直接按推荐方案解决，已实施仅缺字10px备用点阵；九语言目录缺字全部归零，原生离屏检查通过。见[模块记录](ui-font-fallback-migration-20261126.md)。本页缺字/待答为当时仅Fusion主字体的历史报告，不是当前仍待产品决定。

本轮未更改程序字体或渲染器。原生 PixelFont 完整读取配置 BDF 的全部 ENCODING，没有过滤西里尔字符；当前文件共25314字形，西里尔区 U+0400–U+052F 为0。因此俄文方框来自字体源缺字，不能靠放宽加载范围修复。

配置字体 SHA-256：08f9ccc3866282137c8b1f56697c0a4d12fb367b34b0f7ad17f4608cc1ae515d。

对每种实际 legacy locale 的3397条消息，运行 `node native/scripts/check-ui-font-coverage.cjs --output native/docs/ui-font-coverage-20261124.json --strict`：俄语缺59种字符、82600次出现；中文及英文各缺6种、7次，来自原文俄语语言名；韩文缺U+2047（⁇）1种、3次。日／法／德／西／葡五种目录中未发现配置字体缺失的非空白字符。报告保留逐字符代码点及消息键，不能把目录覆盖等同界面可达或视觉验收。

上游正式版本[2026.11.10](https://github.com/TakWolf/fusion-pixel-font/releases/tag/2026.11.10)的10px-monospaced-BDF压缩包也已只读核对：七种地区变体各25395字形，均无西里尔区字形。包SHA-256为a6c58b0d23eb0e0dc011ab11c49974b9fccd069f22a89a49e889d205dbd4a2f3；其中简体BDF为6b74cde56dd6be78b6bba67a4b839b5c5afd10bb231d73158b49359389f57060。上游OFL文本与仓库现有许可逐字节一致。没有将新版字形包写入assets或升级依赖。

因为用户要求统一Fusion10px，本轮已询问是否仅对缺失字符允许备用像素字体；答复前保留现状，不自行换字体、改字号或移除俄语。静态coverage严格检查应退出1；这是一项真实待决缺口。完整迁移继续保持INCOMPLETE。
