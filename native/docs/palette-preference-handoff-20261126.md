# 调色板显示与编辑偏好承接（2026-11-26）

依据legacy/src/renderer/src/components/panels/PalettePanel.tsx六个实际useState初始值：色卡tiny/small/medium/large/huge（非法回退small）、布局精确manual否则auto、排序精确descending否则ascending、同步与名称精确true、编辑锁除精确false外开启。不得trim或接受大写别名。

六项已进入正常/显式旧库转换，输出原生已有palette-swatch-size/layout-mode/sync-colors/show-names/sort-direction/edit-locked.txt；不存在的旧键不生成记录。复用浏览器承接账本，原生文件及导入后修改/删除优先。

定向检查覆盖12种实际输入的六项规范化及真实压缩LevelDB接线。真实旧库、偏好oracle与接收器三项CTest通过9.40秒；来源1266文件、编辑器749源码/架构309目标通过。唯一正式Release构建退出0，日志build/palette-preferences-official-build.log，exe SHA256 30E7190A7A1D214749560794FE5EED746C9384556200E23FD7725BEA5F8526BB。活动色板身份和隐藏内置色板清单是另一个有关资源身份的承接范围，本记录不声称完成。未启动桌面，整体迁移未完成。
