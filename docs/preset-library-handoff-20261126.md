# 预设库跨版本承接（2026-11-26）

已核对旧pattern-fill-presets.ts、animation-tween-path-presets.ts和gradient-map-presets.ts，以及原生FillPatternPresetStore、TweenPathPresetStore、GradientMapPresetStore。四个接收文件沿用旧JSON结构，直接保留原始字节：填充图案预设、补间路径、渐变映射预设和隐藏内置渐变清单。正常/显式旧库导入均接入既有归档与账本，原生文件优先，已完成导入后的删除不复活。损坏/未来格式同样保留，由原生读取器报告，不转换为空库。

压缩LevelDB实际接线验证四份原始JSON字节；实际原生读取器验证填充参数、补间坐标、渐变模式/反转和隐藏项顺序/重复。legacy-browser-storage CTest通过15.87秒。唯一正式Release构建退出0，日志native/build/preset-library-handoff-build.log；exe SHA256：01A38AAB0A8E381788CDAAF2FA4EB801828D5F90AE6E5B87321EDFF8A386DD04。

本轮未穷尽旧与原生读取器的所有非法数值/Unicode边界，不据格式接纳声称全部行为等价。实际窗口选择/应用预设未验收，桌面仍停止；未操作用户资源。整体迁移未完成。
