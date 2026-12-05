# Lua 既有图层排序承接（2026-11-26）

依据 legacy/src-tauri/src/platform_scripts/lua_api.rs 的 stackIndex getter/setter、Invocation 全局图层快照和创建层 placement。旧 setter 仅改变局部代理；此次按用户持续迁移授权接入真实宿主。没有复制上游应用代码。

保留旧版全局从底部一基计数，参数沿用 max(1) 转 u32。原生通过 layers.update 在候选文档中调用已有 moveLayerPanelRows，不重写图层树算法。必要适配：请求位置超出当前父组的范围时，按同父级可达位置限制移动，parent 仍由独立 setter 修改；不是 Aseprite 同父级索引语义。组内及根层移动不改变父组。局部代理仍为调用快照和请求值，不承诺实时重排其它代理。

相同实际位置不生成历史；现有事务统一接纳排序，支持撤销重做与工程保存。失败事务检查点恢复 stackIndex 局部字段，含 pcall 捕获后继续。新建层仍由原有创建 placement 接纳。兼容查询 Layer.stackIndex.set 为 host-global-stack-parent-clamp。

后台运行时和宿主两项 CTest 通过（9.55秒），覆盖真实排序、活动层及像素保持、同值无历史、上下越界、组内排序、失败事务回滚、撤销重做和保存重开。Rust 18项通过（0.08秒）；来源1266文件及编辑器749源码检查通过。正式Release构建退出0（build/lua-stack-official-build.log），exe SHA256 B1ACC767B5D4E8747F5909DEBB361D1832AEA0743042DCA95012DE91FACE21DD。架构749源码/309目标检查通过，定向差异检查无空白错误。桌面操作仍停止，整体迁移未完成。
