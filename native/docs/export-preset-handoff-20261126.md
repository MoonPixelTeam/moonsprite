# 导出预设跨版本承接（2026-11-26）

直接复用export-settings.ts的loadExportPresets及storage，在既有隔离QuickJS数据执行器运行。保留有效v2优先、损坏v2回退v1、无效预设过滤、名称/扩展名规范化和旧scale升级；不重写旧规范化算法。

结果转换至原生既有export-presets格式7：静态/动画/帧序列、十二格式、比例、裁切/共同边界、选区/层/切片、帧范围/循环段/方向、文件名及目录。正常/显式旧库导入共用，已有原生文件与后续修改/删除沿用账本保护。逐工程导出设置仍需独立承接。

独立Node原模块图与打包版本比较，真实QuickJS/原生字段接收和压缩LevelDB两项CTest通过19.00秒，覆盖v1/v2回退、十二格式、范围/目标/路径与非法预设。未运行桌面表单验收。来源1266文件、编辑器749源码及架构309目标检查通过。唯一正式Release构建退出0，日志build/export-preset-handoff-official-build.log；exe SHA256 CBCDECB9E875871FB6A6DF156765B4B7891F273306B44444A3D4EB97298C1941；整体迁移未完成。
