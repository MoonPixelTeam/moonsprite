# 恢复工程打开、名称与提示（2026-11-24）

来源为 legacy/src/renderer/src/store/recovery-service.ts 的 restore（恢复名称、清除保存基线与路径、dirty）和 workspace-commands-recovery.ts 的 restoreRecovery（成功及失败提示）。使用实际九语言 core.recovery.restoredName、workspace.recovery.restored、workspace.recovery.restoreError 模板，生成器仅增加真实旧版消息键。

原生 acceptOpen 在候选恢复工程被接纳后按当前语言设置名称和成功提示；普通打开流程保持。恢复失败保留详细错误正文并设置带记录名的本地化标题及状态。原生已有的孤儿payload名称回退、匹配pending描述符名称、资源与像素、恢复来源ID、保存清理和关闭保留继续保留；损坏缩时录像的警告仍在成功提示之后覆盖显示。

完整 home-recovery 检查增加九语言损坏工程失败和九语言实际恢复成功，覆盖模板、dirty、空保存路径、像素及来源文件保护。成功语言样本在原有卡片、保存、关闭、孤儿、pending、10000条目虚拟列表和滚动验证之后执行，避免引入额外记录或隐藏首页影响既有夹具。两次中间检查因新增样本干扰可视区和首页可见性失败，均保留，不计通过。

唯一正式 Release 构建成功。最终完整 --home-recovery-check 5.161秒、--timeline-gif-drop-check 12.573秒均 exit0，分别验证上述恢复流程及公共 acceptOpen 影响的缩时导入／恢复链路。来源1170文件及证据快照通过，strict因其它已知迁移缺口仍退出1；相关差异检查通过。未新增人工截图；俄文字形、物理断电及完整替换验收不在本轮通过范围内，整体迁移仍 INCOMPLETE。
