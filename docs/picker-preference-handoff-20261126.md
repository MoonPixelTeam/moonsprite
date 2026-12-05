# 取色器配置跨版本承接（2026-11-26）

来源panel-preferences.ts的parseColorPickerConfig和ColorPanel.tsx的实际预设顺序。旧color-picker-config及color-picker-scheme接入正常/显式导入，写入已有color-picker-scheme-v1.txt、color-picker-moon-field-v1.txt、color-picker-quantization-v1.txt。

保留方案白名单、旧scheme回退、hsl-triangle精确选择及色相0/6/12/24/36、颜色0/5/9/15最近预设；相等距离保留先出现预设。不存在两个来源键时不播种记录。已有原生文件、修改与删除沿用导入账本优先规则。

直接运行旧parseColorPickerConfig的24组对照，含损坏JSON、原始类型、数值字符串/数组、等距、溢出/下溢和旧方案回退；真实压缩LevelDB验证三项配置接线。三项CTest通过11.63秒。来源1266文件、编辑器749源码及架构309目标检查通过。唯一正式Release构建退出0，日志build/picker-handoff-official-build.log；exe SHA256 4D11B60C5C1CA026813FE9BBD6D467D7DB2D534606FEB992833040EFD007C58C。桌面停止，整体迁移未完成。
