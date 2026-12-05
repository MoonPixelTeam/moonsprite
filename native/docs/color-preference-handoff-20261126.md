# 前景背景色与替色偏好承接（2026-11-26）

来源 color-role-preferences.ts、color-replacement-preferences.ts 和 ColorReplacementDialog.tsx。前景/背景逐通道有限数四舍五入、0–255限制及默认色；替色完整整数RGBA校验、记忆/预览布尔和范围原语义承接。

正常/显式旧库转换接入color-roles-v1.json与color-replacement.txt。替色缺失/非法颜色以-1记录，在真实打开对话框时取当前文档前景/背景，不能在导入时固定默认色。remember=false沿用现有每次打开当前色。范围读写加quoted，保留带空格loop-section ID，兼容原未加引号文本。原生已存配置及用户修改/删除继续由既有导入账本保护。

实际旧版9组颜色函数对照（含溢出/下溢、无效字段、透明alpha和动态回退）与原109组偏好通过，两项CTest共7.01秒。真实旧库接线CTest通过7.80秒；来源1266文件、编辑器749源码和架构309目标检查通过。唯一正式Release构建退出0（build/color-handoff-official-build.log），exe SHA256 F1F6577702A2D15DD6A1C9828DAC210BC42F92A8CBA50C53B2290F8C7BD2E19B。未启动桌面，整体迁移未完成。
