# 旧工作区JSON承接（未关闭全部布局兼容）

实际来源为 `platform_workspaces.rs::WorkspaceDiskFile/read_workspace`、`workspace-layout-preferences.ts::normalizeWorkspaceLayout`、`WorkspacePanels.tsx` 和 `panel-preferences.ts`。旧程序旁workspaces/*.workspace.json此前没有承接；原生只读取自身.workspace.native。

新增原生布局转换器，保持应用层与文件承接层边界：main向现有承接器提供纯转换回调，平台承接器不依赖编辑器或创建窗口。正常启动及显式 `--import-legacy-data` 均发现已登记旧exe旁目录，逐项冻结/转换/原子发布；目的为现有native数据根workspaces。使用稳定legacy-SHA自定义ID，旧内置预设也作为独立副本，不覆盖当前内置或用户当前布局/active记录。当前与初始布局分别转换，旧版缺初始字段时以当前布局为初始。

已转换字段：schema1身份与名称、panelDocks/panelVisibility/previewOpen、inspectorLayout里的栏目顺序和上下/底部权重、左右宽度/底部高度比例、工具栏四方向、时间轴、浮动位置/尺寸/来源视口、主窗口位置尺寸及最大化。原生颜色模型保留一个宿主页签。转换使用现有模型的可接纳坐标/尺寸边界；不是浏览器CSS兼容层。

为导入的尚未测量squarePanels新增native-workspace-layout-v5初始方形ID列表，v1-v4仍可读取。实际应用走现有原生取色区域测量，随后800ms自动保存清除一次性标记，避免将未测量方形近似为随意固定高度。持久文件来源和当前/初始分别保留，不改变旧文件。

复用SHA来源版本/目的身份、intent→publish→done，删除已完成导入副本不复活，来源新版本独立承接，发布中断重试复用目标。失败逐文件报告并保留源，不写成功账本。旧版非空colorSquareDock持续锁定仍需要原生同等语义，当前明确拒绝此类文件并保留原件，不生成缺失该语义的成功副本；因此旧JSON工作区模块仍为legacy-partial。实际桌面几何、多DPI和小窗口最小值仍需验收。

验证采用正式exe无窗口工作区检查，回调执行真实转换器+承接器+WorkspacePresetLibrary，检查当前/初始独立、停靠/顺序/可见性/权重/比例、浮动/主窗口、方形初始化标记、删除、中断/重试、原件不变和旧v4编解码兼容。既有完整资源承接CTest保持执行。结果待最终构建与检查补记；无用户数据/桌面操作。

最终结果：`workspace-json-import-final-build.log`正式及测试构建退出0；正式exe无窗口 `--workspace-builtins-check` 在 `workspace-json-final-owned-20261126-a` 退出0，包含新增真实旧JSON字段/原件/删除/中断、nativev4兼容和持续锁定布局拒绝检查。完整legacy-data-handoff CTest通过1.73秒（合计1.78秒）。来源1248文件、架构736源码/305目标、差异空白检查通过。未创建原生窗口、未访问真实旧用户库。

后续源码补齐：非空 colorSquareDock 的旧限制已由 [持久尺寸锁定迁移](workspace-color-lock-migration-20261126.md) 取代；原件/账本语义不变。实际桌面验收仍开放。
