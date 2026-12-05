# 吸管来源独立偏好承接（2026-11-27）

实际旧 `core/eyedropper-source.ts::loadEyedropperSource` 从 `moonsprite.preference.eyedropper-source` 读取独立字符串，只有完全等于 `current-layer` 时取当前图层，其余取合成图像。不裁剪空白，不读取 JSON 字符串，也不把此键纳入 `tool-settings` 缓存。

原生已存在来源选择、采样与 `eyedropper-source.txt` 启动读取，但此前跨版本转换遗漏独立旧键。本轮在现有浏览器转换中补齐该键，输出两个既有枚举值；缺失键不生成文件。正常/显式旧库导入均复用原子发布、冲突归档和持久意图账本。已有原生选择优先，导入后编辑保留，删除不复活，发布中断可续接。没有修改采样/放大镜算法、角色颜色、作品历史或UI。

完整 `legacy-browser-storage` CTest通过（23.56秒），日志 `native/build/eyedropper-source-handoff-ctest.log`：真实压缩旧库、七种合法/空/空白/换行/大小写/JSON字面量输入，以及中断、首次原生优先、编辑和删除保护；原库保持检查沿用同一测试。来源1269与编辑器751源码、差异检查通过。正式 Release 构建退出0，日志 `native/build/eyedropper-source-handoff-build.log`；唯一正式exe SHA256：E1794CBE5EC9E80631FFF2D97E419DE1F9D3699ACE812EF71DBD7167B1C4879C。

桌面保持停止，没有运行实际来源下拉框或跨会话采样验收。已有原生工具会话来源归属不由此证明完全符合旧全局通知；本轮关闭独立键数据承接遗漏，不扩大为整个吸管模块或全软件完成。


后续归属核对发现来源仍错误地按会话存储，已另外纠正为应用共享，启动改为完整字符串严格匹配。见[全局归属记录](eyedropper-source-ownership-20261127.md)。本页旧库转换检查不证明跨标签运行行为。
