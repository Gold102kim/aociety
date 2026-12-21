# Aociety 软硬件接口与联调清单

联调参考分支 [codex/grove-town-integration](https://github.com/Gold102kim/aociety/tree/codex/grove-town-integration) · [固定版本 1f8cdf3](https://github.com/Gold102kim/aociety/commit/1f8cdf307a85eee7085275bbf5b735be406b695f) · 2026-12-20

适用范围为 Windows PC、UE5、Jetson 和棱镜显示原型。现有行为来自代码静态核对。新增接口为建议，未接入项目或真机。

## 1. 硬件端先交付一个事件接口

按集成分支 1f8cdf3，电脑主动向 Jetson 取事件。硬件同学先把 GET /events?limit=50 跑通。即使没有摄像头、麦克风或模型，也能用手动事件完成首轮联调。

### 01   第一次联调前，硬件同学准备这五项

- [ ] 给软件组一个电脑能访问的板端基础地址，写明协议、IP 或主机名、端口、启动方式。地址里不要重复写 /events。
- [ ] 实现或确认 GET /events?limit=50，返回 UTF-8 JSON。空闲时返回 {"events":[]}，重复读取保留原时间戳。
- [ ] 提供生成测试事件的办法，至少能发一次 RiskUpdate、一次明确跳过的 SKIP 和一次 CARE。用按键或调试命令均可。
- [ ] 交代棱镜怎么显示。电脑直连显示屏时给分辨率、方向、镜像、有效画面区域。板端自己渲染时再对齐第 4 节的动作接口。
- [ ] 写明声音从哪里播、输入来自哪里、怎么静音与停止。未接设备直接标明。首测用电脑点击代替实体按键即可。

### 02   谁提供、谁调用

| 负责人 | 调用方向 | 应交付的内容 |
|---|---|---|
| 硬件组 / 先做 | 电脑读取 Jetson | 一个事件接口、固定样例、空闲与断网表现。首测不需要上传原始画面和音频。 |
| 软件组 / 先做 | UE 或桌面程序调用电脑本机服务 | 配置板端地址，提供状态、场景、提醒、唤醒聊天、语音合成五个接口。只让一个程序处理提醒。 |
| 双方 / 选做 | 电脑控制独立渲染端 | 若棱镜独立运行，补动作与回执。有按键再加输入接口。电脑直连屏幕可省去动作接口。 |

**先确认部署方式**

PC 服务默认只监听 127.0.0.1:8000。Jetson 访问自身的 127.0.0.1 到不了电脑。第一轮让电脑去读板端，电脑本机负责调用模型和播放。无需把 PC 服务开放到公网。

> 本文静态核对了集成分支源码和测试。第 4 节为新增设计，尚未接入项目。示例端口 18765 仅用于附带的本机模拟器。

对应源码与文档 · [联调指南](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/docs/grove-town.md) · [硬件桥接](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/services/hardware_bridge.py) · [PC 路由](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/services/app.py) · [启动脚本](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/scripts/start_hardware_game_bridge.cmd)

---

## 2. 板端怎样返回事件

电脑向板端基础地址追加 /events?limit=50 并发出 GET 请求。成功返回 HTTP 200，Content-Type 为 application/json，根对象必须包含 events 数组。

### 01   可直接用于对照的响应样例

```json
{
  "events": [
    {
      "type": "CarePlanReady",
      "timestamp_ms": 1797753600101,
      "payload": {"care_plan": {"decision": "CARE"}}
    },
    {
      "type": "RiskUpdate",
      "timestamp_ms": 1797753600100,
      "payload": {"A": 0.2}
    }
  ]
}
```

> 示例时间和值均为虚构。真机新事件使用当前 Unix 毫秒时间戳，不要把固定样例当作连续新事件。建议返回最近 50 条以内，控制整个响应小于 512 KiB。PC 读取上限是 512 KiB，网络超时配置为 2.5 秒。

| 字段 / 类型 | 板端填写规则 | PC 端处理 |
|---|---|---|
| timestamp_ms | 正整数，建议用 64 位。同一通道新事件严格递增。 | 状态、提醒各有一个时间记录。相同或更早的时间会被忽略。不要每次读取都改时间。 |
| RiskUpdate | payload 为对象。V、A、S 可选，填有限数值。T 为可选短字符串。 | 只更新状态，不触发说话。T 最多取 40 个字符。量纲与取值范围需双方约定，不猜测含义。 |
| CarePlanReady | payload.care_plan.decision 显式填 CARE 或 SKIP。reason 可选。 | CARE 允许请求回复。其他值会跳过。当前代码缺失 decision 时默认 CARE，勿用空对象表示静默。 |

**哪些事件会丢失或重放**

同一进程只保留最新一条待处理提醒，连续两条不会排队。PC 进程重启后可能重读旧事件。建议板端过滤过期提醒，软件端持久化已消费编号。按键连击另走第 4 节输入接口。

> 兼容旧格式时，event_type 为 trigger、manual 或 care，会按允许提醒处理。新接入统一使用 type 与 payload。空数组只代表没有新消息，不能撤销 PC 已缓存的提醒。

对应源码与文档 · [硬件桥接](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/services/hardware_bridge.py) · [集成测试](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/tests/test_grove_integration.py)

---

## 3. 软件组已有的五个本机接口

下表路径都要加前缀 `/forest/hardware`。默认地址为 http://127.0.0.1:8000。由 PC 上的程序调用。Jetson 不需要重复实现这五个接口。

| 方法与路径尾段 | 请求内容 | 响应和用途 |
|---|---|---|
| GET /status | 不传请求体。调用时会去 Jetson 拉取事件。 | 读 ok、last_error、risk 和 care_pending 等。只查状态，不调用大模型。 |
| POST /game_context | 发送世界时间、天气和附近居民。示例见下。 | 返回 ok、context。桥接层只保留时间、天气和前 5 个候选中已知的居民 ID。 |
| POST /care | 无需请求体。先拉取事件，再消费最新一条提醒。 | 读 ok、triggered、source、npc_line。事件编号 event_id 可用于避免重复播放。 |
| POST /wake_chat | player_input 为 1 至 600 字符的非空文本。scene_context 可选。 | 成功时 source 为 llm，回复字段为 message。接收已识别的文字，不接收录音文件。 |
| POST /tts | text 为 1 至 600 字符的非空朗读文本。 | 成功返回 audio/wav 音频字节。接收方负责播放。空白文本返回 422，合成不可用返回 503。 |

### 场景请求示例   /   POST /forest/hardware/game_context

```json
{
  "world_time": "19:12", "weather": "rain",
  "nearby_residents": [{"npc_id": "npc_03"}]
}
```

玩家主动说话后，语音识别模块先产出文字。PC 调用 wake_chat 得到 message，再把文字作为 text 发给 tts。PC 默认走 Windows SAPI。角色说话时只选一个扬声器播放。

**不要只看 HTTP 200 或 triggered**

care 只有在 ok、triggered 都为 true，source 为 llm 且 npc_line 非空时才播放。模型失败可能返回 triggered=true 和 ok=false。无可用结果时结束本轮，不能假设下次请求会补发。

> status 和 care 都会轮询板端。不要让多个客户端争抢 care。关怀和唤醒调用可能产生模型费用。

对应源码与文档 · [PC 路由](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/services/app.py) · [硬件桥接](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/services/hardware_bridge.py) · [集成测试](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/tests/test_grove_integration.py)

---

## 4. 棱镜如何收到游戏动作

如果电脑直接驱动显示屏，软件组可用本地渲染和鼠标完成演示。只有在 Jetson 自己渲染角色、接实体按键或控制灯效时，才需要考虑以下控制协议。

### 01   下面四条是建议新增的板端接口，仓库尚未接通

| PC 调用 Jetson | 约定与验收 |
|---|---|
| GET /device/v1/status | 返回设备编号、协议版本、支持动作、静音和忙闲状态。用于决定能否显示、播放或接收指令。 |
| POST /device/v1/commands | 接收动作，返回 command_id 和 accepted 或 rejected。重发同一编号不重复执行，不支持的动作应明确拒绝。 |
| GET /device/v1/commands/{id} | 按指令编号读执行结果。区分 accepted、running、done、failed、expired。只有 done 代表设备完成动作。 |
| GET /device/v1/inputs?after=42 | 有实体按键再做。返回按序排列的输入事件，每项包含 seq、type、timestamp_ms 和关联 command_id。PC 按 seq 去重。 |

### 02   《第八拍》演示动作样例

```json
{
  "command_id": "demo-008-01", "action": "count_seven",
  "period_ms": 500, "expires_at_ms": 1797753610000
}
```

PC 发一次 count_seven，板端按本地时钟完成七拍并回报 done。玩家按下按钮后，板端回传 tap。软件组接住第八拍，更新小镇，并下发 light_on。无需按每一拍分别发网络请求。

样例时间仅示意。真机要校时并生成新的到期时间。约定断线后回到 idle，过期动作不补播。stop 优先打断播放，静音时不发声。设备重启后需使用新的会话标识或持久保存序号。

**板端语音是独立选项**

仓库的 Jetson 语音脚本提供 GET /healthz 和 POST /synthesize，输入 text，返回 WAV。为兼容四个候选实现，建议单段不超过 400 字符。端口、模型和播放设备另行确定。

对应源码与文档 · [Qwen 合成](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/scripts/jetson_qwen_tts_service.py) · [Melo 合成](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/scripts/jetson_melo_tts_service.py) · [Fanchen 合成](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/scripts/jetson_fanchen_tts_service.py) · [Xiaoya 合成](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/scripts/jetson_xiaoya_tts_service.py)

---

## 5. 先在一台电脑上走完联调

模拟器使用 Python 3.7 及以上版本的标准库，只监听本机 127.0.0.1，不连接传感器或大模型。请先安装项目依赖，用独立进程测试，避免接入真实提醒队列。

### 01   打开三个 PowerShell 窗口

窗口 A 在 [mock_jetson.py](./mock_jetson.py) 所在目录运行。保持窗口打开，键入命令后按回车。

```powershell
python mock_jetson.py
```

窗口 B 在项目根目录运行。配置作用于当前窗口启动的服务，若已有服务占用此端口，先避免重复启动。

```powershell
$env:AOCIETY_HARDWARE_URL = "http://127.0.0.1:18765"
.\scripts\start_hardware_game_bridge.cmd
```

窗口 C 执行查询。真机联调时将窗口 B 的基础地址和下面第一条 URL 换成真实板端地址，然后重启 PC 桥接服务。

```powershell
Invoke-RestMethod "http://127.0.0.1:18765/events?limit=50"
$h = "http://127.0.0.1:8000/forest/hardware"
Invoke-RestMethod "$h/status"
```

### 02   按顺序测试，记录结果

- [ ] 空闲时窗口 C 先看到空列表。A 输入 risk，C 重查 status，应出现 risk.A = 0.2。
- [ ] A 输入 quiet，C 先重查 status，care_pending 可为 true。再执行下方命令，预期 triggered=false，且不调用模型。

```powershell
Invoke-RestMethod -Method Post -Uri "$h/care"
```

- [ ] 仅在允许调用模型时，A 输入 care，C 调一次 care。成功后 A 输入 repeat，C 再调一次，同一条应不再触发。pair 可检查两条提醒只取最新一条。
- [ ] A 输入 bad，C 查 status 应返回 hardware_unavailable。A 输入 empty 后重新检查应恢复。未设置板端地址时会返回 hardware_not_configured。
- [ ] 最后接上真机。验证实际地址、重复读取、断网、恢复、静音和声音输出。若选用独立渲染，另测动作去重、停止及断线后不补播。

> 验证边界。已测试附带模拟器的本机 HTTP 返回行为和七种输入。PC 服务预期依据源码与仓库测试，未在本次运行实际 UE、Jetson、模型或音频设备。A 输入 quit 停止模拟器。

对应源码与文档 · [启动脚本](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/scripts/start_hardware_game_bridge.cmd) · [联调指南](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/docs/grove-town.md) · [集成测试](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/tests/test_grove_integration.py)

---

## 附录 A　语音请求与板端回填表

### 电脑端语音请求示例

先单独测试朗读。在电脑向 `POST /forest/hardware/tts` 发送以下 JSON。成功时应保存或播放 WAV 音频，不要按 JSON 解析。选择板端合成时，可将相同请求体发给已启动的 Jetson 语音服务 `POST /synthesize`，使用该服务自己配置的地址和端口。

```json
{"text": "我数了七拍，最后一下留给你。"}
```

接着测试对话。此步骤可能调用付费模型。向 `POST /forest/hardware/wake_chat` 提交识别好的文字。

```json
{"player_input": "你刚才在数什么？"}
```

成功后将返回的 `message` 放入上一条请求的 `text`。若使用板载麦克风，先约定谁做语音识别，识别后的文本怎么送到 PC。上面两个接口都不直接接收麦克风音频。

### 硬件组联调前回填

可直接复制到项目讨论区。未接入的项目标注暂未接入，勿填写密钥。

| 需要确认 | 硬件组填写 |
|---|---|
| 板型、系统版本、网络连接方式 |  |
| 电脑可访问的板端基础地址、服务启动及重启命令 |  |
| 生成 RiskUpdate、SKIP、CARE 的方法和时间同步方式 |  |
| V、A、S、T 已使用字段的含义、量纲与范围 |  |
| 显示屏接电脑还是接板端，谁渲染，分辨率、方向、镜像、有效显示区域 |  |
| 按键或触摸接在哪端，如何读取，是否需要输入回传 |  |
| 麦克风、语音识别和扬声器分别在哪端，静音与停止方式 |  |
| 如有独立渲染，首批动作、回执、掉线和重启行为 |  |
| 如有板端语音合成，所用脚本、端口及可用音色 |  |
| 首次联调时间、负责人、通过项和待解决问题 |  |
