# 瓦片缩略图尺寸旧配置承接（2026-11-26）

依据实际旧TilesetPanel.tsx的两个独立初始化器，分别承接moonsprite.tileset-swatch-size和moonsprite.free-tile-swatch-size。仅接纳tiny/small/medium/large/huge原始字符串，非法现存值回退medium；缺键不生成记录。写既有tileset-swatch-size.txt和free-tile-swatch-size.txt，原生读取和保存接线不变，现有原生修改/删除继续由导入账本保护。

五种尺寸及空值/空白/非法值定向检查、真实压缩旧库独立两键承接通过，legacy-browser-storage CTest16.69秒。正式Release构建退出0，日志native/build/tile-swatch-handoff-build.log；exe SHA256：42D8EC29FC99E264F5F08DCC4E6B751B6CA641BA7EE14181126C17EBE508DED7。

本轮未修改或验收窗口渲染；桌面仍停止。笔刷缩略图尺寸与可见性共用原生文件，尚需独立承接，不能把本轮声称所有资源面板配置完成。整体迁移未完成。
