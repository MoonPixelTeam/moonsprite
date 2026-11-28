# 工作区颜色栏持久尺寸锁定迁移

来源为 legacy/src/renderer/src/components/WorkspacePanels.tsx 的 restoreColorSquare、renderDock、分隔线拖动处理，以及 styles.css 的 square-locked 和 renderDock 内联 flex。保持保存时测量的栏目尺寸，不随窗口重算方形。colorSquareAnchor 仅参与同次操作的提前返回判断；真实栏目顺序决定固定边界，不额外反转或移动栏目。单独颜色栏仍受内联 flex 锁定。

旧 JSON 中与实际颜色栏停靠侧一致的 colorSquareDock 现在转换为 lockedExtent：侧栏使用 verticalWeights.color，底栏使用 bottomWeights.color。当前布局和初始布局各自转换；不匹配的旧锁按旧版不生效。此前明确拒绝这类文件的限制已取消，失败文件重试仍走原资源承接账本。

原生 panels-v5 将 lockedExtent 独立存储，v1–v4 按零值兼容读取。侧栏其余栏目分配剩余高度，底栏优先让未锁定栏目填充。锁定颜色栏保持原顺序；移动到其他停靠侧解除锁定。原生恢复方形按钮更新测量尺寸和持久锁定；手动拖同侧内部高度或宽度分隔线超过1逻辑像素解除锁定，侧栏解除时先用实际显示高度重建普通权重，避免旧权重造成跳动。既有独立 fixedExtent 不与持久锁混用。

原生小窗口继续采用现有尺寸约束与空间适配，并不实现浏览器 CSS。正常尺寸的模型测试覆盖窗口改变、单独栏目、底栏固定宽度、序列化、解锁与跨侧移动。正式 exe 无窗口工作区检查走真实转换器、资源承接和预设存储，导入180px锁并保存重开。实际桌面、指针拖动和多 DPI 验收仍按用户要求停止，不能以后台通过代替。

最终验证：首轮正式Release及最后增量构建均退出0（workspace-color-lock-build.log / workspace-color-lock-final-build.log）。最新 panel-docking 测试重新编译后通过，0.03秒（合计0.09秒），包含单独颜色栏和panels-v4读取。正式exe --workspace-builtins-check 在新建 workspace-color-lock-owned-20261126-a 目录退出0，真实导入180px锁并通过文件列表重读；其余双内置、当前/初始、旧v4外层、删除和中断续接检查一并通过。正式exe SHA256和退出码记录于 native/build/workspace-color-lock-result.json。来源覆盖1248文件、736源码/305目标架构边界和差异空白检查通过。没有启动原生窗口或操作真实用户库；实际桌面及整个软件的迁移完成状态未据此关闭。
