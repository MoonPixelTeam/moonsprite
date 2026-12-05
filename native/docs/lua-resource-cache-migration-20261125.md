# Lua／MSE 瓦片资源与显示缓存（2026-11-25）

## 来源及差异

实际 lua-script-operations.ts 的 tiles.edit／place 与 freeTiles.edit／place调用旧资源事务和重绘；资源始终保存RGBA，tilemap.ts::renderTilemapCellIntoSurface按目标surface.format选择RGBA字节或色板ID，Free Tile按document模式重建同格式surface。索引色不能把资源RGBA值直接写入Uint32色板ID缓存。原生renderScriptTileCells与直接free placement此前遗漏映射，现有Indexed缓存会存入0xff0000ff等RGBA字，被当作不存在的色板ID；保存重开又按资源重建，画面随之变化。

## 迁移实现

复用RasterColorContext既有paletteColorIdForCanvas逻辑，不新增色板匹配算法。网格瓦片仍只重绘受影响格；自由瓦片仍使用原free_tiles::render与实例顺序，写回时按原缓存format转换。资源自身、半透明／透明RGBA及palette不被修改。新MSE网格／自由瓦片图层及新增free Cel按文档模式初始化缓存。既有共享资源、链接根Cel、外来格、偏移、格式和预算保持；沿用上一模块逐批执行／失败回滚，不引入另一套历史或缓存框架。

## 旧版与原生证据

verify-lua-resource-cache.cjs在native/build生成Vitest入口，实际导入旧service、workspace、history与资源实现，平台仅返回资源信息和脚本回执。三模式（RGBA／grayscale／indexed）×两种创建入口（普通命令／MSE）×grid/free共12场景，比较真实格式、原始packed值及UndoRedo。初次扩展灰度断言误用线性54，真实旧版返回经过sRGB的127；改为实际旧版0xff7f7f7f，并保留原失败日志，不更改生产灰度算法。最终12项通过（lua-resource-cache-legacy-corrected.log）。

原生真实Rust Lua worker生成资源操作回执；修正前已复现“RGBA写入Indexed缓存”（lua-resource-cache-before-result.log）。新增grid/free×RGBA／grayscale／indexed×链接／独立12场景，以及MSE新建Indexed grid/free两场景，检查单条历史、格式／原始ID、资源仍为RGBA、链接身份、撤销重做和实际编码重开画面一致。既有广泛脚本测试继续覆盖共享／资源身份、原始字节解析、选区／浮动／图层／工作区边界、笔刷失败及持久回调。原生第一次扩展链接夹具误以为空白内容会被addLinkedFrame链接，实际旧版／原生会跳过空白内容。现用有效的直接Cel链接夹具，严格保留linkedCelId／根格式／像素断言，原失败日志保留；未修改产品链接规则。最终完整lua-script-invocation CTest7.43秒通过（lua-resource-cache-final-corrected-ctest.log）。唯一正式Release／公共头构建成功（lua-resource-cache-final-build.log），同一正式程序完整--script-entry-check64.166秒exit0（lua-resource-cache-final-native-result.json）。夹具修正后只重建测试，不重复未变生产程序的正式检查。来源1220文件及快照、架构723／302、差异检查通过；strict仍因其它迁移缺口失败。

本模块不宣称任意非法混合格式工程、所有资源损坏组合、人工显示器／物理输入或整软件替换验收完成；整体仍INCOMPLETE。无界面布局／图标／版本／发布或用户数据清理。
