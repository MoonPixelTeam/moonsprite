# Lua／MSE 文档快照投影（2026-11-25）

## 依据与差异

buildLuaMseSnapshot及layerInfo来自真实lua-script-operations.ts。旧版文档／图层投影的format是indexed或rgba（含灰度）；既有native调用上下文保留各Cel实际存储格式，MSE逻辑层信息仍须按文档图层模式汇报。原生layerInfo以前始终写“rgba”，导致Indexed文档的mse.document.activeLayer／mse.layers.list与模式及普通Lua上下文矛盾，按format分支的脚本会误走RGBA逻辑。

现仅把该常量改为文档模式的实际值；保持活动／非活动层一致。未修改原始Cel值／格式、色板、混合存储、图层顺序、range与cellKeys、资源累计像素预算／截断、笔刷／样式／面板字段，也未在查询中重新渲染或复制作品像素。

## 实际旧版核对

verify-lua-mse-snapshot.cjs在native/build生成Vitest入口，导入真实旧服务／工作区／动画及快照实现。三颜色模式检查捕获调用上下文及MSE两种图层查询字段；两项手动矛盾Cel数据夹具检查ensureAnimationDocument归一化后结果。初次将混合Cel格式直接等同于MSE图层格式、并假设链接free Cel不同实例不会归一化，均被实际旧源码执行否定；原失败日志保留（lua-mse-snapshot-legacy.log），按真实结果更正后5项7.41秒通过（lua-mse-snapshot-legacy-corrected.log）。没有据这两条误判修改产品的Cel格式或free实例路由。此证据不扩大为任意非法混合工程兼容。

原生新增三个模式／多图层快照检查，并执行真实Rust Lua的mse.document.activeLayer与mse.layers.list查询，验证查询不增加revision或历史；修正前已实际复现“active layer format contradicts document mode”（lua-mse-snapshot-before-result.log）。既有完整调用测试继续覆盖范围、资源／色板／样式／笔刷、创建文档、元数据和持久回调。完整lua-script-invocation CTest7.70秒通过（lua-mse-snapshot-final-ctest.log），包括新增真实Rust Lua查询与既有范围／预算／资源／回调回归。唯一正式Release／公共头构建成功（lua-mse-snapshot-final-build.log），正式产物已更新。本轮未重复未改的GUI流程；查询的实际执行由真实Lua worker及原生Document测试证明，不称新增人工图像或整软件验收。来源1222文件及快照、架构724源文件／302目标、差异检查通过，strict仍因其它已知迁移缺口失败。整体迁移仍INCOMPLETE，无新增UI布局／素材或图像验收、版本发布／外部工程／用户数据清理。
