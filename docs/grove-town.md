# Grove Town 联调指南

本分支基于启动器 0.6.3（77c9143），整合了 Polealpha 的 [森林小镇更新](https://github.com/Gold102kim/aociety/commit/ae0be6b6f3b054dc9658516d9e0992637bea1114)。两条 Git 历史独立，按 da65465 到 ae0be6b 的变更移入游戏逻辑、编辑器脚本、居民服务与 Jetson 工具。沿用原有 DeepSeek 客户端的超时、限流、错误脱敏和并发保护。启动与重置使用本地场景摘要。

## 在本机组合场景

仅限有权使用对应素材的成员。源码分支不附带 UE 资源、模型、第三方插件或密钥。先根据 [第三方资源说明](THIRD_PARTY_ASSETS.md) 准备本机 Ecy、动画和其他基础资源。需要 Python 3.11 以上、Git LFS、UE 5.8 和配套的 MSVC x64 工具链。

```powershell
$env:GIT_LFS_SKIP_SMUDGE = '1'
git fetch origin scene/aociety-grove-town
Remove-Item Env:GIT_LFS_SKIP_SMUDGE
$rev = 'ae0be6b6f3b054dc9658516d9e0992637bea1114'
git lfs fetch --include='ue5_project/Content/Aociety/Maps/Aociety_ForestSnowTown.umap,ue5_project/Content/TripoModels/**,ue5_project/Content/Modular_Rural_Cabin/**,ue5_project/Plugins/DynamicSkySystem/**' --exclude='' origin $rev
python -B scripts/prepare_grove_town.py
$project = (Resolve-Path 'artifacts/grove-town-local/ue5_project/Aociety.uproject').Path
& 'D:\UE_5.8\Engine\Build\BatchFiles\Build.bat' AocietyEditor Win64 Development "-Project=$project" -WaitMutex
```

脚本复制当前工作区的 Source、Config 和 Content，在独立副本中加入小镇地图、Tripo 居民、木屋资源和天气插件，逐个验证 LFS 大小及 SHA-256。副本已存在时会停止，原项目保持不变。源码更新后须同步副本或将旧副本改名再准备。所有第三方内容仅供按授权本机使用，禁止将副本整体上传。导入新角色时另见[资源库说明](../ue5_project/docs/ASSET_LIBRARY.md)。编辑器下的场景生成和修复脚本可能保存地图，仅在备份副本上按需运行。

编译成功后，可用 `node scripts/configure-local-game.cjs --grove-town` 切换启动器。该命令按现有流程将启动器 DeepSeek 配置写入本机 .env 并更新游戏路径，请先保留自定义配置。不带选项可切回原工程。单独调试居民服务时运行 `scripts\start_hardware_game_bridge.cmd`，默认监听 127.0.0.1 的 8000 端口。启动器已启动服务时无需重复运行。

## 验收路径

1. 进入带有 AocietyNightSky 标记和木屋资源的地图，确认保留地图出生点、夜空、路灯和雨效。基础工程缺少配套资源时走备用场景。
2. 按 I 切换林汐、小樱、夏音、绫音、露娜、悠璃。点击“模拟散步”应在对应会话中新增 Ecy 的本地模拟记录。已有草稿不应被发送。事件由用户触发，当前没有常驻离线模拟进程。
3. 按 E 与附近居民聊天。只有在场的居民可以被选作自动对话双方。模型异常应明确报错。配置真实密钥后，对话、邀请、追问和硬件关怀可能产生模型费用。
4. 硬件同学设置进程环境变量 AOCIETY_HARDWARE_URL 指向受信任的 Jetson 事件服务。先验证 /events?limit=50，再检查状态和关怀接口。支持 type/payload 与 event_type/summary 两种格式，要求毫秒时间戳。同一进程按时间保留最新提醒，重复轮询不能重复播报。未配置设备时不主动联网寻找设备。
5. 语音默认用 Windows SAPI。显式设置 AOCIETY_ENABLE_EDGE_TTS=1 后才会把朗读文本发给外部语音服务，需另装 edge_tts 和 ffmpeg。Jetson 本地 TTS 候选服务、扬声器探针在 scripts/jetson_*，需另外准备对应的运行时、授权模型和音频设备。

## 本地服务契约

所有路径均以 /forest 开头。单进程运行，存档默认位于用户本机 Aociety/autonomy 目录，可用 AOCIETY_AUTONOMY_DIR 重定向。自治、收件箱和邀请接口需要 32 位十六进制请求头 X-Aociety-Scope。它只区分存档，不提供身份认证。可选的 X-Aociety-Conversation-Scope 用于本次启动的追问和邀请短期记忆，省略时无历史。服务仅用于本机调试，不应暴露到公网。

| 请求 | 作用 |
| --- | --- |
| POST /autonomy/start、/autonomy/stop、/autonomy/tick | 启动、停止、推进一次。tick?once=true 可直接模拟并展示一次，保持原有模式 |
| GET /autonomy/status、/inbox | 查看模式、未读数和最近事件。最多保留 40 条 |
| POST /inbox/{event_id}/acknowledge、/inbox/{event_id}/follow_up | 标记已读或发起追问 |
| POST /social/invite | 根据兴趣及特征匹配居民，模型失败时保留错误来源 |
| GET /hardware/status、POST /hardware/game_context | 查看设备状态或提供天气、游戏时间和居民编号 |
| POST /hardware/care、/hardware/wake_chat、/hardware/tts | 消费关怀事件、唤醒对话、生成 WAV |

## 回归测试

```powershell
python -B -m unittest discover -s tests
pnpm check
pnpm audit --audit-level high
```

测试使用临时存档、本机 HTTP 事件服务和模拟模型回复。它们不覆盖 UE 渲染、导航效果、Jetson 真机音频输出或供应商在线可用性。
