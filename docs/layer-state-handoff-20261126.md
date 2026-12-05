# 逐作品图层面板状态承接（2026-11-26）

实际旧core/layer-panel-state.ts使用entries内首个路径匹配项，再按当前作品图层/组身份规范化选择、活动层、锚点和折叠组。原生layer_panel_storage.h及layer_panel_state_json.h已有对应接线；本轮将旧moonsprite.layer-panel-state.v1原始JSON接入既有layer-panel-state-v1.json。保留条目顺序、时间和未知字段，不排序、不提前按其它作品过滤。正常和显式旧库导入共用既有账本，原生修改/删除优先。

真实压缩LevelDB、原生路径大小写/分隔符匹配、首匹配不按时间重排、文档身份过滤/去重、无关作品、损坏原字节保留、导入发布、原生修改/删除不复活检查通过；legacy-browser-storage CTest16.47秒。唯一正式Release构建退出0，日志native/build/layer-state-handoff-build.log；exe SHA256：AC48DB1D09566FCC14EF54730474D3909D21CEEE51C43270D0F8F5054659AC39。

后台检查不替代真实窗口打开作品后的选择/折叠验收。桌面仍停止，未操作用户作品或配置；整体迁移未完成。
