# Lua 既有图层父组真实承接（2026-11-26）

依据：legacy/src-tauri/src/platform_scripts/lua_api.rs 的parent getter/setter（组ID字符串或nil）及queue_update/事务检查点；原生document_layer_groups.cpp已承接的旧图层树拖动算法。原旧Lua setter只有局部代理变化，原生此前明确拒绝；用户授权优先补真实宿主能力，本模块以既有原生图层移动能力落实。

现有图层parent setter沿用字符串或nil参数，不擅自扩展为Aseprite Layer对象。修改通过既有layers.update队列提交parentGroupId，在脱离实际宿主的候选文档中调用moveLayerPanelRows：非空组用Inside，nil用Top根。原生原有树算法同步组归属和层顺序；资源/Cel/蒙版不另造迁移算法。实际当前活动层/帧和选择保持既有Lua接纳路径，候选修改通过原结构事务安装，可撤销重做/保存。

不存在目标组明确失败，结果预检拒绝前面的在途像素；相同父组不入历史。Lua失败事务检查点恢复本地parent字段，含pcall捕获后继续运行。新建层继续使用旧创建placement路径。app.getCompatibility().api['Layer.parent.set']为host-group-id-or-nil，stackIndex仍created-layer-only；不把父组完成当作排序或全部Lua接口完成。

后台：lua-script-runtime与lua-script-invocation两项通过9.52秒；实际脚本移入组、nil移根、同值无历史、撤销/重做、非法目标预检且像素/历史不变、捕获失败后代理与宿主恢复，以及工程编码重开均验证。旧已有新建层parent/stack检查仍同轮通过。正式构建和Rust检查完成后补记。

桌面操作仍停止，未运行真实窗口/拖动设备验收。固定上游基线只用于API含义辨别，不复制其应用实现。整体迁移未完成。

最终交付：正式Release构建退出0，日志build/lua-parent-official-build.log；exe SHA256 6D5A6677BC3585046674E22CD6CF2A0A3CD9BFC5C2206FF7A6125125D06776C7。Rust18项通过（0.08秒，build/lua-parent-rust-tests.log）；两项运行时/宿主CTest通过9.52秒。来源1266文件和架构749源码/309目标通过，差异检查无空白错误。新模块只实现既有层父组，排序setter仍created-only，桌面验收未运行。
