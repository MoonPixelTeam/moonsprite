# 恢复元数据额外字段兼容

来源：`legacy/src-tauri/src/platform_recovery.rs` 的 `RecoveryRecord` 使用 serde `Deserialize`，没有 `deny_unknown_fields`；`list_recoveries` 读取并保留已知 id/name/updatedAt 字段。原生 `decodeRecoveryRecord` 额外拒绝所有未知字段，因此带扩展信息的描述会被当成无效元数据，现有孤儿回退只能使用文件ID和文件时间，丢失原描述。

本次删除额外的未知字段拒绝。必填字段及字符串类型、安全ID、严格UTF8、1MiB输入预算和字段长度限制保持。未知内容在内存中忽略，读取和列举不重写原文件；保存自身的新记录仍只输出旧版三个字段，不声称未知字段会通过重新编码保留。

实际验证：新增 scalar/nested/path+schema 三种额外字段；缺少必填字段、已知字段类型错误带额外字段仍拒绝。修改前新增检查报 Unknown recovery metadata field，退出1；修改后默认元数据检查通过。`recovery-codec-tests --discovery native/build/test-tmp/recovery-extra-metadata-owned` 使用真实自有json/payload文件，通过实际 listRecoveryRecords 核对原名称和时间、原始JSON逐字节不变；退出0。列表不解码opaque payload，没有伪造有效工程重开证据。

来源登记1228文件及来源快照通过。唯一正式Release构建及最终增量确认均退出0；产物SHA-256：`c2851d736a02c55d6df0b238f85c08fa021f2e7d7befd27b9e6b1e1d5c2634c6`，最终日志 `native/build/recovery-metadata-final-build.log`。未启动桌面、未访问或删除用户恢复数据；此修正不关闭真实满盘、历史恢复提交错误及完整恢复桌面验收。
