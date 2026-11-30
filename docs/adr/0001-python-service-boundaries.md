# ADR 0001：Python 服务边界与旧世界引擎隔离

- 状态：已采纳（AOCI-5）
- 日期：2026-11-30

## 背景

仓库中有两个 FastAPI 服务：居民服务 `services.app`（:8000）和硬件关怀服务 `backend.main`（:8010）。两者启动时都会构建旧黑客松 `WorldEngine`（`services/engine.py`，约 1.4 万行），但 UE 的默认调用链只使用 `/forest/resident_chat` 和情绪类接口。旧的 `/world/state`、`/npc/list`、`/world/action` 仍由 `AocietyClientSubsystem` 以 `BlueprintCallable` 方法公开，属于必须兼容的调用入口；在已跟踪的资产中未发现对它们的直接引用（检索范围见 ARCHITECTURE.md §2）。`backend/main.py` 是单体模块，依赖模块级全局状态，并存在 AOCI-4 中记录的缺陷。详细证据见 [ARCHITECTURE.md §2](../ARCHITECTURE.md)。

## 决策

1. **保留两个进程和端口，不新增服务、队列或框架。** 居民对话与硬件关怀的部署节奏和依赖不同（后者可选 OpenCV/MediaPipe/ONNX），保持分进程是合理的。
2. **依赖方向固定为 `core ← services ← backend`。** 跨服务基础设施（目前只有 `.env` 加载）放在 `core/`。
3. **旧世界引擎懒加载，旧端点继续保留。** 通过 `services.legacy_world.LegacyWorld` 访问，首个旧端点请求时才构建；后台脉冲在此之前为空操作。旧端点契约原样保留，但冻结功能开发。
4. **硬件关怀服务拆分为组合根、运行时容器和按领域划分的路由。** 共享状态集中在 `CareRuntime`；每个领域在 `backend/routes/<domain>.py` 中实现 `build_router(rt)`。这样 reset/override 都是显式操作，测试只需替换 `runtime` 上的字段。
5. **森林居民目录是 NPC 档案的唯一来源。** 关怀服务优先使用 `services.forest_residents.RESIDENTS`，只有未知 ID 才回退到旧引擎。
6. **HTTP 契约保持向后兼容。** 只允许新增字段。`/assessment/turn` 同时接受 UE 发送的 JSON body 和旧的 query 参数。

## 备选方案

- **合并为单一服务**：会改变 UE 的 `BackendURL`/`CareBackendURL` 与 Launcher 的服务配置，并让居民服务背上重型视觉依赖。没有采用。
- **直接删除旧引擎与未接线模块**：可删掉约 2.4 万行代码，但会移除 UE 仍公开调用入口所对应的端点，且无法确认仓库外的硬件脚本是否依赖 `engine/`。没有采用；未接线模块的清理留作将来的独立变更。
- **引入依赖注入框架**：当前规模用闭包形式的 `build_router(rt)` 已足够。

## 后果

- 居民服务不再受旧引擎构建失败的影响；`/health.legacy_world_started` 可以观察旧引擎是否被使用。
- 新领域有固定的扩展位置，也有对应的测试方式。
- 旧模块仍在仓库中，需要一次单独的删除决策。
- 回滚只需 `git revert`，无数据迁移。
