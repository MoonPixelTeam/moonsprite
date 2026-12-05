# 逐作品视图记忆承接（2026-11-26）

正常/显式旧库导入已将moonsprite.document-view.v1:编码身份键及原始JSON字符串保留到legacy-document-views-v1.json，既有账本保护原生文件。恢复复用实际旧loadDocumentViewState及storage函数，在现有隔离QuickJS执行，保留encodeURIComponent身份、有限数值默认和JavaScript镜像truthiness；无真实浏览器服务。恢复/保存以工程路径或sourceFilePath识别作品。

既有原生逐作品视图文件优先；旧映射损坏时不阻断已有原生视图读取。工程内对称中心优先，只有工程未存中心时才采用旧缓存，不产生编辑历史。平移按现有canvasBackingScale转换至原生显示坐标。

实际旧加载器、编码身份大小写、默认值、镜像truthiness、对称中心和压缩LevelDB接线CTest通过18.40秒。来源1266、编辑器边界749、架构749源码/309目标通过。唯一正式Release构建退出0，日志native/build/document-view-handoff-build.log；exe SHA256：A7626954CCA09EB316D92411AF1AE6FE6D6BA131AB7E91AA893B5BD6204E9283。

仍有明确行为差异：旧缓存加载任意有限zoom，原生恢复限制0.0625–64（与旧导航操作范围相同，但旧会话初始化没有该限制）。当前保留此差异为待修正，不能据测试宣称整模块完全等价。真实窗口坐标恢复、原生文件优先及对称中心保存重开未运行桌面验收。桌面继续停止；整体迁移未完成。

后续修正：恢复不再使用导航操作的0.0625–64限制，原生文件读取同样取消范围拒绝，保留有限数值检查。零、负值、低于最小、128及1e100旧加载器定向检查通过；legacy-browser-storage CTest19.99秒，正式Release构建退出0，日志document-view-zoom-build.log。此前缩放范围差异已在源码修正；极端数值的完整渲染/交互及桌面恢复仍未验收，不据加载器测试声称极端值可正常操作。
