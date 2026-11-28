# 图层面板偏好跨版本承接（2026-11-26）

依据layer-panel-preferences.ts和useLayerPanelPreferences.tsx的实际加载规则，承接列宽、密度、侧边自动隐藏、自由瓦片实例布局、快捷操作五类记录。使用既有原生接收文件和快捷操作解析器，不新增交互。

列宽按JS Number后取非零值或默认190，四舍五入限制140–2000；密度六项非法回退compact；侧边设置仅精确false关闭；实例布局仅integrated合并，其余separate。快捷操作保留已知ID首次出现顺序、精确true启用、补齐默认项。缺少旧键不生成对应文件，原生文件及后续修改/删除沿用浏览器导入账本保护。

实际旧模块19组对照及真实压缩LevelDB接线，三项CTest通过15.73秒，覆盖数值/Unicode空格/溢出、密度/布局回退、快捷操作重复/未知ID和布尔规则。来源1266文件、编辑器749源码及架构309目标检查通过。唯一正式Release构建退出0，日志build/layer-preference-handoff-official-build.log；exe SHA256 6B2609F0D58D361E2C61A0937FC8DD04E6CD36E446454D42B4638219F267366F。桌面未启动，整体迁移未完成。
