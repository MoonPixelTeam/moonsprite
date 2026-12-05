# Lua 图层自动链接真实宿主能力（2026-11-26）

依据：旧版 platform_scripts/lua_api.rs 的 ScriptLayer/queue_update/事务检查点与创建结果；workspace-commands-layer-properties.ts 的真实 autoLinkAnimationCels；现有原生同名字段与图层历史/帧继承。用户已授权优先补真实宿主能力。固定Aseprite基线用于核对isContinuous的属性含义，不复制其应用实现。

旧Lua代理continuous硬编码true且 setter仅改局部值；之前原生明确拒绝。本模块由真实宿主字段替代：Invocation和MSE层快照携带autoLinkAnimationCels，Lua现有/外部层读取同一值；setter复用layers.update队列，在原生既有候选时间轴/事务中提交。新层和新文档创建结果新增同一字段，创建接纳保留；缺字段旧结果兼容false，新建默认与原生真实默认false一致。

相同值不排队、不产生历史。失败事务恢复continuous代理值，包含pcall捕获后继续运行；检查点记住所涉及层的旧值，避免局部代理与宿主分离。既有其它不支持接口保持明确拒绝。app.getCompatibility().api['Layer.isContinuous']改为host-auto-link；不扩称全部Layer或Lua接口完成。

实际后台检查：lua-script-runtime和lua-script-invocation均通过（0.20/7.71秒，共7.96秒），覆盖原生字段改变、一条事务、相同值无历史、撤销重做、工程编码重开、失败事务及pcall后代理恢复、后续真实addFrame产生链接、新建层/新建文档字段和外部层快照只读。Rust完整18项通过（0.08秒），日志build/lua-auto-link-rust-final-tests.log。最初新文档夹具误用现有层集合，改用真实s.activeLayer接口后通过；未为夹具改变产品接口。

桌面操作保持停止，本轮不把后台worker和模型测试当作真实窗口/设备验收。正式构建结果在完成后补记；整体迁移未完成。

最终交付：正式Release构建退出0，build/lua-auto-link-official-build.log；正式exe SHA256 C02FA8D639F54885F517E5CDDDC236A710CAEB292C6EC5D9F86F7187372C0033。外部层读取夹具补强为必须找到目标后，最终两项CTest再次通过（0.20/8.18秒，共8.43秒），未改动生产代码。Rust18项、来源1266文件及架构749源码/309目标通过。实际桌面未运行。
