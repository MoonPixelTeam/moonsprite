# 工具设置整模块承接（2026-11-26）

来源：legacy/src/renderer/src/core/tool-preferences.ts 及其测试；workspace-session.ts 的持久化与 createDocumentSession；pressure.ts、brushes.ts、gradient-color.ts、pattern-fill-settings.ts、symmetry.ts、contiguous-region.ts、storage.ts。

直接包装旧版纯归一化函数，经已有 QuickJS 数据上下文执行，限制64 MiB内存、512 KiB栈和2秒截止时间，不暴露 Node、浏览器或宿主服务。独立对照加载完整44模块源图，38组输入覆盖所有字段、八工具配置、v2–v6动态升级及4101渐变节点。

完整输出16份原生记录，涵盖笔刷、图像/程序纹理、抖动、墨水、动态、选区、喷枪、平滑、液化、移动、对称和独立线/形状/选区/填充子类型。资源ID跟随持久导入身份；同名原生资源不被替换，缺失旧资源使用限定ID，资源导入失败保留工具记录重试。已有原生数据优先；建立意图后的修改、删除亦保留；耦合工具缓存最后发布。

启动语义纠正：createDocumentSession 最后调用 applyBrushProfile(session, brushProfiles.pencil)，因此启动必须应用铅笔缓存。初始化对象中较早写入的全局值不是最终运行值。全局持久记录与八份缓存分别保留；ink-v2保存两者并兼容原生ink-v1。移除后续重复加载全局动态覆盖缓存的路径。早期关于全局启动值的记录以本段为准。

六项后台CTest通过：legacy-tool-normalizer、legacy-browser-storage、legacy-data-handoff、legacy-preference-import-oracle、legacy-preference-import、tool-brush-profiles。正式 Release 构建退出0，日志 build/legacy-whole-tool-official-build.log。

正式exe隔离AppData无窗口导入首次27条、重复0条/已处理27条；16工具文件齐全，八缓存/子类型/限定资源ID/墨水接收正确，原生工具编辑与删除以及旧库SHA均保留。证据 build/legacy-whole-tool-cli-result.json；exe SHA256 889434A8E42892B37393325A6EDF6ECB07C1F4EDFE62FE05B2C9A45F9F373E1E。

桌面操作仍停止，本记录不代表实际交互验收或整体迁移完成。工具栏分组记忆使用独立存储，属于后续独立模块；不从笔刷子类型推断工具栏图标。已取消的工具栏编辑器不恢复。
