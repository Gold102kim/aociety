# Aociety 系统架构

本文是 Aociety 仓库的整体架构说明：现状评估、目标架构、模块边界、迁移结果，以及启动、扩展和回滚方法。Launcher（Electron）的详细设计保留在本文第 7 节。关键决策见 [ADR 0001](adr/0001-python-service-boundaries.md)。

## 1. 系统组成

```mermaid
flowchart LR
  subgraph Desktop["Windows 桌面"]
    L["EchoVerse Launcher<br/>electron/ + src/"]
    UE["UE5.8 游戏<br/>ue5_project/Source/Aociety"]
    HW["硬件管线<br/>services.emotion_pipeline"]
  end
  subgraph Py["本机 Python 服务"]
    R["居民服务 :8000<br/>services.app"]
    C["硬件关怀服务 :8010<br/>backend.main"]
  end
  L -- "启动 + Launcher Session 1.0" --> UE
  L -- "spawn + /health" --> R
  UE -- "BackendURL: /forest/resident_chat" --> R
  UE -- "CareBackendURL: /emotion, /tts, /assessment" --> C
  HW -- "/emotion/analyze, /emotion/state" --> C
  R -- "HTTPS" --> DS["DeepSeek deepseek-v4-flash"]
  C -- "HTTPS（可选）" --> M["情感/关怀模型、edge-tts"]
  L -- "HTTPS（仅开发）" --> P["DeepSeek / OpenAI"]
```

| 进程 | 入口 | 职责 | 状态 |
| --- | --- | --- | --- |
| Launcher | `electron/main.ts` | 本机账户、人格 AI 对话、伴生窗口、启动居民服务和 UE | `%APPDATA%/echoverse-launcher/` 本地 JSON |
| UE5 游戏 | `AocietyGameInstance` / `AocietyClientSubsystem` | 森林小镇、Ecy、居民交互；读取 Launcher Session | 会话文件 + 本地对话历史 |
| 居民服务 :8000 | `services/app.py` | 森林居民实时对话（核心玩法）；旧世界模拟兼容端点 | 进程内存：每名居民最多 12 条短期记忆 |
| 硬件关怀服务 :8010 | `backend/main.py` | 情绪分析、关怀台词、TTS、性格评估、简单记忆；旧世界兼容端点 | 进程内存（`CareRuntime`），重启即清空 |
| 硬件管线 | `services/emotion_pipeline.py` | 摄像头/麦克风/姿态采集，推送到 :8010 | 无持久状态 |

Launcher 与 UE 之间的契约是 `contracts/launcher-session.schema.json`（版本 1.0），本次未改变。

## 2. 现状评估（重建前，基线 `d2a5b1b`）

产品核心流程：Launcher 登录 → 首次资料 → 启动居民服务 → 以 Launcher Session 启动 UE → 玩家靠近居民按 `E` → UE 调 `/forest/resident_chat` → DeepSeek 实时回复（失败时显示 `source=error`）。NPC-NPC 对话走同一接口的 `ambient` 模式。情绪、TTS、评估属于硬件侧 :8010，UE 默认只做可选的 HTTP 轮询。

关键耦合与故障点（均有代码证据）：

1. **两个服务启动时都会构建旧黑客松世界引擎。** `services/engine.py`（13,771 行，股市/区域/家族模拟）在 `services/app.py` 与 `backend/main.py` 导入时各实例化一份，启动时执行 `reset()`，:8000 还会每 60 秒在后台脉冲一次。旧引擎出现任何异常都会拖垮居民对话服务。UE 侧对旧端点的引用分三层说明：
   - **保留的公开调用入口**：`AocietyClientSubsystem` 仍实现 `RequestWorldState`（`/world/state`）、`RequestNPCList`（`/npc/list`）、`RequestWorldAction`（`/world/action`），并在 `Public/AocietyClientSubsystem.h` 中以 `BlueprintCallable` 暴露；`scripts/test-game-integration.cjs` 也断言 `/world/state` 请求代码存在。因此旧端点仍是 UE 可调用的契约，必须保留。
   - **当前默认调用链**：`AocietyGameMode` 与 `AocietyConversationWidget` 只调用 `RequestNPCDialogue`（→ `/forest/resident_chat`）；`AocietyGameInstance::Init` 在 `bAutoStartCapture` 时调用 `Connect()`，只会启动情绪轮询（→ :8010）。除 `AocietyClientSubsystem` 自身外，`ue5_project/Source` 中没有 C++ 调用上述三个方法。
   - **已检索的资产范围**：对仓库跟踪的 210 个 `.uasset`/`.umap` 按字节搜索这三个方法名，没有命中。这只能说明已跟踪资产中未发现直接引用，不能排除未入库资产、运行时反射调用或外部工具调用。
2. **关怀台词使用旧角色档案。** `/emotion/care*` 从旧引擎查找 NPC，`npc_01` 解析为旧股市人物，而不是森林居民林汐，违反了 HANDOVER 中“旧黑客松设定不属于本 Demo”的要求。
3. **`backend/main.py` 是 795 行的单体。** 情绪、关怀、TTS、评估、记忆、世界和两个 WebSocket 共用模块级全局变量；`/emotion/reset` 只给局部变量赋值，状态从未清空（AOCI-4）。
4. **评估接口不可用。** `/assessment/turn` 以过时签名调用 `merge_scoring` / `compute_dimension_confidence`，返回 500（AOCI-4）；UE 以 JSON body 发送 `session_id`，服务端却只读 query 参数，因此总是返回 “session not found”；离线引擎的 `_infer_missing_focus` 永远返回非空焦点，评估无法结束。
5. **依赖声明与实际使用不一致。** `backend/main.py` 导入了 `openclaw_gateway` 却从未使用，导致测试环境必须安装 `cryptography`；`backend/auth.py` 依赖的 `python-jose`、`passlib` 从未声明；代码使用了 `edge-tts`，但依赖中没有声明（AOCI-4）。
6. **非 UTF-8 控制台下导入失败。** `TTSService` 初始化时 `print` 中文，在 cp1252 控制台下抛出 `UnicodeEncodeError`，导致 `backend.main` 无法导入（AOCI-4，已在基线复现）。
7. **配置加载重复，规则不一致。** 两个服务各有一份 `.env` 解析器，覆盖规则不同；测试会读取开发者真实的 `.env`。
8. **WebSocket 浪费模型额度。** `/ws/emotion` 每帧调用云端情绪模型，却丢弃返回结果。
9. **存在未接线代码。** 没有任何服务入口导入以下模块：`backend/auth.py`、`db.py`、`assistant_service.py`、`openclaw_gateway.py`、`desktop_speech.py`、`schemas.py`、`personality_prompts.py`、`activation_prompts.py`，以及只被 `desktop_speech.py` 引用的 `engine/` 包。

## 3. 目标架构

### 依赖方向

```text
core            配置等跨服务基础设施（不依赖任何业务包）
  ↑
services        居民服务、模型客户端、TTS、旧世界（LegacyWorld）
  ↑
backend         硬件关怀服务：路由 + CareRuntime（可复用 services 中的领域模块）
```

`services` 不得导入 `backend`，`core` 不得导入这两者。新增服务、队列或框架必须有当前需求支撑，本次未引入。

### 模块边界

| 模块 | 职责 | 不负责 |
| --- | --- | --- |
| `core/env.py` | 唯一的 `.env` 解析和加载入口；按服务指定覆盖规则；`AOCIETY_SKIP_DOTENV=1` 用于测试隔离 | 业务配置校验 |
| `services/app.py` | 居民服务组合根：森林对话路由、兼容路由、可选的旧世界脉冲 | 旧引擎的构建时机 |
| `services/forest_residents.py` | 居民目录 `RESIDENTS`、短期记忆、场景白名单、模型结果校验 | HTTP |
| `services/ark_client.py` | DeepSeek 客户端与响应校验（`source/provider/model`） | 业务状态 |
| `services/legacy_world.py` | 旧 `WorldEngine` 的懒加载、NPC 查找和后台脉冲（首次使用前为空操作） | 新功能 |
| `backend/main.py` | 硬件关怀服务组合根：`create_app(rt)`、`/health`、挂载路由 | 业务逻辑 |
| `backend/runtime.py` | `CareRuntime`：情绪状态、模型/TTS 客户端、记忆、评估会话和旧世界句柄；提供 `reset_affect()`；关怀 NPC 档案优先取森林居民 | HTTP |
| `backend/routes/emotion.py` | `/emotion/*`、`/ws/emotion`、关怀策略与规则回退 | 本地模型加载细节 |
| `backend/local_affect.py` | 可选的本地视觉/ASR，模型每个进程只加载一次，失败时降级 | 情绪融合 |
| `backend/routes/assessment.py` | 评估会话生命周期，同时兼容 JSON body 与 query 参数 | 评分算法（在 `assessment_engine.py`） |
| `backend/routes/tts.py`、`memory.py` | TTS 与内存记忆接口 | — |
| `backend/routes/legacy_world.py` | 在 :8010 上原样保留旧的 `/world/*`、`/npc/*`、`/ai/*`、`/ws/world` 契约 | 新功能 |

### 数据流

- 居民对话：UE → `/forest/resident_chat` → `ForestResidentService.chat` → `ArkClient.generate_forest_resident_reply` → 校验 `source=llm`、provider、model 和旧设定词 → 写入双方短期记忆 → UE。旧引擎完全不参与。
- 情绪与关怀：硬件管线/UE → `/emotion/analyze` → `local_affect`（可选）+ 云端情绪模型 → `AffectRuntime` → `/emotion/state`；`/emotion/care*` 通过 `CareRuntime.npc_profile()` 获取档案，模型不可用时走规则回退，并可附带 TTS 音频。
- 评估：`/assessment/start` 返回首题 → `/assessment/turn` 进行启发式评分并选出下一题，信息充分后返回 `finished=true` → `/assessment/finish/{id}` 返回画像。会话规则：
  - 空白回答返回 `accepted=false`、`reason=empty_answer` 和原题，会话不变；某领域的题已展示但仍缺信息时，会重新询问该领域。
  - `progress` 为已有信息的必需领域占比，未完成时最高 0.95；完成后 turn 与 `/assessment/state` 都固定返回 1.0。
  - 完成后的会话只读：再次提交（非空、空白或重复）返回已存结果和 `accepted=false`，不改画像、轮数或完成时间。
  - 同一服务内的 turn 请求串行处理，避免迟到的重复请求绕过完成检查。

### 配置与密钥

- `.env`（被 Git 忽略）统一由 `core.env.load_project_env` 加载。居民服务只让 `DEEPSEEK_API_KEY/BASE_URL/MODEL` 强制覆盖进程环境；关怀服务以 `.env` 为准。这些规则与重建前一致，只是改为集中实现。
- 测试固定设置 `AOCIETY_SKIP_DOTENV=1` 并阻断外网；`unittest` 已加载时模型客户端自动禁用。
- Launcher 的开发 AI 配置与生产网关要求见第 7 节，本次未改变。

### 错误处理

- 居民模型调用失败时一律返回 `source=error` 与 `error_code`，不伪装成模型生成的内容。
- 关怀模型失败时回退到规则台词；TTS 失败时返回空音频和时长估计；本地视觉/ASR 失败时回退为中性信号。
- 库代码使用 `logging`，不再使用 `print`。
- 旧引擎异常只影响旧端点；后台脉冲异常会被吞掉，并且在旧引擎首次使用前不运行。

### 测试与运行边界

| 层 | 命令 | 覆盖 |
| --- | --- | --- |
| Python 单元/契约 | `python -m pytest -q` | 居民服务与关怀服务的全部路由、评估全流程、AOCI-4 回归，以及懒加载、`.env`、非 UTF-8 控制台等边界 |
| Launcher | `pnpm check` | 类型检查、账户/AI/契约/游戏集成/资产/密钥测试、生产构建 |
| UE | `AocietyEditor Win64 Development` 编译 + PIE 清单（HANDOVER §5） | 本次未改 UE 代码 |

## 4. 迁移结果

| 重建前 | 重建后 |
| --- | --- |
| `services/app.py` 导入并实例化 `WorldEngine`，启动即 `reset()` 并开始脉冲 | 由 `services/legacy_world.LegacyWorld` 懒加载：首个旧端点请求时才构建，此前脉冲为空操作；`/health` 新增 `legacy_world_started` |
| `backend/main.py` 为 795 行单体，依赖模块级全局变量 | `backend/main.py` 只做组合根，另有 `backend/runtime.py`（`CareRuntime`）和 `backend/routes/{emotion,tts,assessment,memory,legacy_world}.py` |
| `backend/main.py` 内联 OpenCV/MediaPipe/ONNX/ASR，每帧重新加载模型 | 移到 `backend/local_affect.py`，模型每个进程只加载并缓存一次 |
| 两份 `.env` 加载器 | 合并为 `core/env.py` |
| `/emotion/care*` 从旧引擎获取 NPC 档案 | 优先使用森林居民目录，未知 ID 才回退到旧引擎 |
| `SimpleMemoryStore`、`_rule_based_care`、`EmotionOut` 等位于 `backend.main` | 分别移到 `backend/runtime.py` 与 `backend/routes/emotion.py`（`rule_based_care`） |
| `requirements-test.txt` 需要 `cryptography` | 测试只需居民服务依赖；未接线模块的依赖改列在 `requirements-legacy.txt`；`requirements.txt` 引用居民服务依赖并声明 `edge-tts` |

所有 HTTP 路径、方法和既有响应字段保持兼容。新增字段只有：`/health` 的 `legacy_world_started`，`/assessment/start` 的 `question`/`dimension`，`/assessment/turn` 的 `accepted`、`reason`（空白回答或已完成）及完成时的 `progress`/`profile_preview`，以及 `/assessment/state` 的 `finished`。`/assessment/state.progress` 的计算从“已问题数/16”改为“已覆盖领域占比，完成为 1.0”（基线中 turn 接口无法使用，没有依赖旧算法的调用方）。直接运行 `backend.main` 时的监听地址从 `0.0.0.0` 改为 `127.0.0.1`，与启动脚本保持一致。

### 旧模块与未接线模块

以下旧模块保留但不再扩展：`services/engine.py`、`services/npc_story_overrides.py`、`game/data/*`（旧世界数据），统一通过 `LegacyWorld` 访问。

第 2 节第 9 条列出的 `backend/*` 未接线模块和 `engine/` 本次未删除。是否删除需要先确认硬件端是否仍在仓库外使用 `engine/`，见第 6 节。

## 5. 启动、扩展与回滚

启动方式与重建前相同：

```powershell
python -m pip install -r requirements.txt          # 关怀服务 + 硬件管线；只运行居民服务时用 requirements-resident.txt
python -m uvicorn services.app:app --host 127.0.0.1 --port 8000
python -m uvicorn backend.main:app --host 127.0.0.1 --port 8010
# 或使用 start_backend.bat / start_full.bat；Launcher 通过 config/game.local.json 启动居民服务
```

扩展：

- 硬件关怀服务新增领域：新建 `backend/routes/<domain>.py` 并实现 `build_router(rt)`；共享状态放到 `CareRuntime`；在 `backend/main.py` 的路由元组中注册；在 `tests/` 中补充契约测试。
- 居民服务：居民档案只在 `services/forest_residents.RESIDENTS` 中维护，关怀服务会自动复用。
- 不要向 `services/engine.py` 或任何 `legacy_world` 路由添加功能。

回滚：本次改动只涉及 Python 服务与文档，没有数据迁移，契约版本也未变化。回滚只需 `git revert` 对应提交，Launcher、UE、`.env` 和本地数据都无需处理。

## 6. 待决事项与剩余风险

- 旧世界端点是 UE `BlueprintCallable` 方法对应的公开契约，继续保留。未接线模块（`engine/`、`backend/auth.py` 等，约 1 万行）也保留；将来如需清理，应先确认硬件端和外部脚本不依赖它们，并作为独立变更处理。
- 两个服务的状态都只保存在内存中，重启后居民短期记忆和评估会话都会丢失。这对当前 Demo 可以接受，但不是持久化方案。
- `backend/main.py` 的 CORS 仍为 `*`。服务只监听本机回环地址，风险有限。
- 本次 UE 侧没有代码改动，未在本机执行 UE 编译与 PIE。
- Launcher 的生产化风险（客户端持有密钥、本地账户、原型 ticket）没有变化，见 [工程审计](ENGINEERING_AUDIT.md)。

---

## 7. Launcher（Electron）详细架构

本文描述当前 Windows 启动器原型的运行边界，并给出向生产平台演进时必须保留的接口边界。当前实现是 Electron + React 单机应用，不是完整的平台后端。

### 当前运行结构

```mermaid
flowchart LR
  UI["React / Vite 渲染层"] -->|"window.launcher"| PRELOAD["Electron preload"]
  PRELOAD -->|"受控 IPC"| MAIN["Electron 主进程"]
  MAIN --> AUTH["AccountStore"]
  MAIN --> AI["AiChatService"]
  MAIN --> GAME["游戏启动服务"]
  MAIN --> WINDOWS["主窗口 / 伴生窗口"]
  AUTH --> ACCOUNTS["userData/accounts.json"]
  AI --> AICONFIG["userData/ai.json（仅开发）"]
  AI --> PROVIDER["模型供应商 HTTPS API"]
  GAME --> SESSION["userData/sessions/*.json"]
  GAME --> UE5["UE5 可执行程序"]
```

#### 进程责任

| 边界 | 责任 | 禁止事项 |
| --- | --- | --- |
| React 渲染层 | 页面、表单、本地交互状态、3D 展示、用户可见错误 | 不直接访问 Node.js、文件系统、密钥或启动外部进程 |
| Preload | 暴露最小、类型明确的 `window.launcher` API | 不暴露通用 `ipcRenderer`、文件系统或任意通道调用 |
| Electron 主进程 | 窗口生命周期、IPC 校验、账户/AI/游戏服务编排 | 不信任渲染层输入，不把密钥或密码返回给渲染层 |
| AccountStore | 输入规范化、密码哈希、资料不可变规则、本地持久化 | 不承担生产身份认证或多设备同步 |
| AiChatService | 人格提示构造、历史截断、供应商请求、超时与状态 | 不在日志或错误中输出密钥；生产版不应直连供应商 |
| 游戏启动服务 | 读取配置、创建短时会话文件、启动 UE5、清理文件 | 不向 UE5 传递密码或模型密钥 |

### 源码结构

```text
electron/
  main.ts            Electron 生命周期、IPC、窗口与游戏启动
  preload.ts         渲染层允许调用的最小 API
  auth-service.ts    本地账户和 AI Agent 档案
  ai-service.ts      人格提示与模型供应商适配
src/
  App.tsx            根流程：普通窗口或伴生窗口
  components/        标题栏、通用 UI、错误边界与 3D 场景边界
  pages/             账户、主页、世界、社交、分身、聊天和个人主页
  dev/               仅开发环境使用的预览账户
  AvatarViewport.tsx Three.js / GLB 虚拟分身渲染
  auth.ts / ai.ts    渲染层类型化业务客户端
  styles.css         当前全局界面样式
contracts/
  launcher-session.schema.json  启动器到 UE5 的版本化契约
scripts/
  test-*.cjs         账户、AI、契约和资产门禁
docs/
  UE5_GAME_HANDOFF.md 游戏端接入要求
public/models/
  ecy-avatar.glb     临时虚拟分身资产
```

根应用已按产品领域拆分，`App.tsx` 只负责顶层流程。`styles.css` 仍是较大的全局样式入口；后续应按 shell、account、world、social、avatar、profile 和 chat 拆分，并为页面状态保留、组件测试与可访问性建立统一规范。IPC 仍只允许通过类型化客户端模块访问。

### 关键流程

#### 注册与首次资料

1. 渲染层提交昵称、邮箱和密码。
2. 主进程验证 IPC 来自主窗口的顶层可信页面。
3. `AccountStore` 规范化邮箱、校验输入并串行执行账户写操作。
4. 密码使用随机盐和 `scrypt` 生成哈希；新账户同时获得唯一 Agent ID。
5. 首次资料保存后，非空字段成为不可修改字段；后续只能补充原本为空的字段和剩余爱好槽位。
6. 结构化资料同步到 Agent 档案，Agent 状态从 `WAITING_FOR_PROFILE` 变为 `READY`。

单实例内的账户操作由队列串行化，避免并发注册基于同一旧快照覆盖数据。该保证不适用于多个进程或多台设备；生产版必须由数据库唯一约束和事务提供一致性。

#### 本地账户持久化

- 主文件：`app.getPath('userData')/accounts.json`
- 上一次有效副本：`accounts.json.bak`
- 写入：先写同目录临时文件，再原子替换主文件
- 数据库版本：`1`

账户文件包含个人资料和密码哈希，仍属于敏感数据。备份不是完整的灾难恢复方案，也不提供加密、跨设备同步或密钥轮换。

#### AI 人格对话

1. 渲染层只提交当前消息和最近会话历史。
2. 主进程根据当前登录用户获取 Agent 档案。
3. 服务将显示名、性别、职业、人格和非敏感偏好转换为系统人格提示；真实姓名、精确生日、居住地和信仰默认保持本地。
4. 历史条数和单条长度受限，请求有超时控制。
5. 开发配置选择 DeepSeek Chat Completions 或 OpenAI Responses 适配器；每账户 Agent 档案独立，基础模型可以共享。
6. 供应商响应被转换成统一的 `{ text, responseId, model }` 结果。

当前开发配置位于用户数据目录，客户端仍能读取供应商密钥。生产架构中此步骤必须改为调用 EchoVerse AI 网关，并只向网关发送完成当前功能所需的最少字段。

#### UE5 游戏启动

1. 主进程读取开发游戏配置。
2. 创建符合 `contracts/launcher-session.schema.json` 的会话文件。
3. 通过命令行参数传递会话文件路径、契约版本和 Launch ID。
4. 以隐藏控制台、分离进程方式启动 UE5。
5. 游戏退出、启动失败或会话过期后清理文件。

当前 `prototype-local` ticket 只用于 Development 联调。完整字段与游戏端验收规则见 `docs/UE5_GAME_HANDOFF.md`。

#### 伴生模式

主窗口和透明伴生窗口属于同一个 Electron 主进程。主进程持有当前登录用户，并向伴生窗口返回显示名、Agent 状态和强调色的最小状态。伴生窗口不应获得账户邮箱、完整资料、聊天历史或密钥。

### 信任边界与不变量

- 渲染层始终视为不可信输入源，即使页面来自本地构建。
- 所有敏感 IPC 必须验证窗口、顶层 Frame 和可信 Origin/文件 URL。
- `contextIsolation` 与 `sandbox` 保持开启，`nodeIntegration` 保持关闭。
- 禁止新窗口、非预期导航、WebView 和默认权限请求。
- 密码、密码哈希、盐、API Key 和游戏 ticket 不得进入 React 状态或遥测。
- 已完成的现实资料非空字段不可被覆盖；任何新写路径都必须复用同一领域规则。
- Agent 必须属于当前账户，游戏会话中的 `account` 与 `agent` 不得从渲染层自由拼装。
- 生产构建不得包含 `config/*.local.json`、账户文件、会话文件或聊天数据。
- Launcher Session 的不兼容变更必须升级 `contractVersion`，不能静默改变 `1.0` 语义。

### 目标生产架构

```mermaid
flowchart LR
  LAUNCHER["签名的 EchoVerse Launcher"] -->|"OAuth/OIDC + HTTPS"| BFF["Launcher API / BFF"]
  BFF --> ID["账户与身份服务"]
  BFF --> PROFILE["玩家资料服务"]
  BFF --> AIGW["AI 网关"]
  AIGW --> MODEL["模型供应商"]
  BFF --> TICKET["一次性游戏票据服务"]
  UE5["UE5 Shipping Client"] -->|"交换一次性 ticket"| TICKET
  BFF --> AUDIT["脱敏审计 / 指标 / 追踪"]
```

生产演进应保持桌面客户端为“受限展示与启动外壳”：

- 身份服务负责注册、验证、密码重置、MFA、会话撤销和风控。
- 资料服务负责字段权限、版本、导出、删除和保留策略。
- AI 网关负责供应商密钥、模型路由、限流、内容安全、字段最小化和费用控制。
- ticket 服务签发短时一次性凭证，并由 UE5 通过后端交换游戏会话。
- 桌面端只保存可撤销的短期令牌，优先使用 Windows Credential Manager 等系统凭据存储。

### 架构变更规则

以下变更必须同时更新测试和文档：

- 新增或改变 IPC 通道：更新 preload 类型、来源校验和负向测试。
- 改变账户/Agent 字段：提供数据库迁移、回滚和旧数据夹具。
- 改变 Launcher Session：更新 JSON Schema、契约测试和 UE5 交接文档。
- 新增外部网络服务：记录发送字段、超时、重试、限流、隐私与故障降级。
- 替换 3D 资产：通过资产门禁，并记录来源、许可、版本和性能预算。
- 新增本地文件：明确位置、敏感级别、权限、清理和迁移策略。
