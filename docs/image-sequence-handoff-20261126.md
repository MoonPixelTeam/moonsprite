# 图像序列记忆选择承接（2026-11-26）

依据实际旧版core/image-sequence-preferences.ts的loadImageSequencePreference和sequenceDuration：仅接纳animation/separate及有限number时长，截断后限制1–60000ms；非法、缺失、溢出时不生成接收文件。转换写已有image-sequence-v1.txt，正常启动和显式旧库导入共用入口，现有原生修改及删除由既有账本保护。

压缩LevelDB夹具验证实际接线，覆盖小数、下限、上限、字符串类型、无效选择、溢出、null及损坏输入；legacy-browser-storage与既有image-sequence-import两项CTest通过，16.65秒。唯一正式Release构建退出0，日志native/build/image-sequence-handoff-build.log；exe SHA256：5FF86AD21F0D2FF56FD7ECF43C818754C6CF3F23417D6A6373C3029B5A86910D。

桌面仍停止；未运行实际文件选择器/序列弹窗验收，未操作用户工程和旧配置。整体迁移未完成。
