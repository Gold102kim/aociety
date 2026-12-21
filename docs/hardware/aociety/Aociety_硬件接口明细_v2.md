# Aociety 硬件接口明细 v2

2026-12-21 · 以硬件板为参照 · 软件接口按 HTTP 方法和路径计数。

依据 [集成分支 1f8cdf3](https://github.com/Gold102kim/aociety/commit/1f8cdf307a85eee7085275bbf5b735be406b695f) 的静态核对记录。H01 为现有 PC 读取协议，H02–H05 为新增提案，H06–H07 为可选语音服务。板型、接线和真机测试仍待确认。

## 1. 硬件组要做几个接口？

首轮联调只需 H01。板端自己渲染并接按键时，建议共做 5 个。再启用板端语音合成，共 7 个。电脑端已有的 5 个 /forest/hardware 接口不计入硬件工作量。

| 联调场景 | 编号 | 输入 | 输出 | 双向 | 合计 |
|---|---|---|---|---|---|
| 电脑渲染、播放，板端提供事件 | H01 | 0 | 1 | 0 | 1 个 |
| 板端渲染、接收动作，无按键 | H01–04 | 1 | 3 | 0 | 4 个 |
| 板端渲染，另接实体按键或触摸 | H01–05 | 1 | 4 | 0 | 5 个 |
| 上述方案另加板端语音合成 | H01–07 | 1 | 5 | 1 | 7 个 |

以板端为准，输入指电脑发来控制数据，输出指板端提供业务数据。文字进、音频出的合成服务记为双向。查询参数与确认回执不另算接口。所有请求均由电脑发起。

### 硬件组接口表   /   每行计 1 个

| 编号 / 方向 | 方法与路径 | 电脑发给板端 | 板端返回电脑 |
|---|---|---|---|
| H01  输出 现有读取协议 | GET /events?limit=50 | limit=50，无请求体 | JSON 对象，events 数组含状态或提醒决策 |
| H02  输出 拟新增 | GET /device/v1/status | 无请求体 | JSON 设备编号、版本、动作、静音与忙闲 |
| H03  输入 拟新增 | POST /device/v1/commands | JSON 指令编号、动作、过期时间等 | JSON 确认受理或拒绝，完成结果另查 H04 |
| H04  输出 拟新增 | GET /device/v1/commands/{id} | 路径参数 id 为字符串 | JSON 指令编号、执行状态与可选错误码 |
| H05  输出 有按键再加 | GET /device/v1/inputs?after=42 | 整数 after 为上次已处理序号 | JSON 按键或触摸事件，按 seq 递增返回 |
| H06  输出 语音选配 | GET /healthz | 无请求体 | 服务健康响应。先判 HTTP 状态，再看所选脚本 |
| H07  双向 语音选配 | POST /synthesize | JSON 文本 text | WAV 二进制音频，由接收方播放 |

**接口数与插座数分别统计**

一条网络连接可承载全部接口。屏幕接电脑、按键接板端时，可只选 H01 和 H05。

仓库依据　[PC 桥接](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/services/hardware_bridge.py) · [PC 路由](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/services/app.py) · [语音示例](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/scripts/jetson_qwen_tts_service.py)

## 2. 首轮联调只交付 H01

板端提供电脑能访问的基础地址和启动命令。电脑把基础地址写入 AOCIETY_HARDWARE_URL，自动追加 /events?limit=50。电脑自己的 127.0.0.1 只能用于本机模拟。

### GET /events?limit=50    /    HTTP 200    /    application/json，UTF-8

```json
{
  "events": [
    {"type":"CarePlanReady", "timestamp_ms":1797753600101,
     "payload":{"care_plan":{"decision":"SKIP"}}},
    {"type":"RiskUpdate", "timestamp_ms":1797753600100,
     "payload":{"A":0.2}}
  ]
}
```

空闲时返回 {"events":[]}。新事件用当前 Unix 毫秒数，示例为虚构值。电脑读取上限为 512 KiB，网络超时配置为 2.5 秒。建议按时间倒序返回最近 50 条以内。

| 字段 | 格式 | 板端填写要求 |
|---|---|---|
| events | 对象数组 | 始终返回数组。空数组不会撤销已缓存的提醒。 |
| events[].type | 字符串 | 新接入使用 RiskUpdate 或 CarePlanReady。 |
| timestamp_ms | 正整数，建议 int64 | 同类新事件严格递增。同一事件被重复拉取时，时间戳必须保持不变。 |
| RiskUpdate 的 payload | 对象，可选 V、A、S、T | 前三项为有限数值，T 为短字符串，电脑最多取 40 字符。各字段含义与量纲由双方另定。 |
| CarePlanReady 的 payload.care_plan.decision | 字符串，明确填写 CARE 或 SKIP | CARE 允许请求一句回复，SKIP 表示跳过。当前电脑端缺失此字段时按 CARE 处理。 |

### 联调验收   /   先用调试命令产生事件

- [ ] 空闲时查询能拿到空数组。发送 RiskUpdate 后电脑状态更新，角色不主动说话。
- [ ] 发送 SKIP 后，电脑调用 /forest/hardware/care 应得到 triggered=false。
- [ ] 允许调用模型后再发 CARE。同一进程重复读同一事件，最多处理一次，不重复播放。
- [ ] 断开网络时电脑报告不可用，恢复后能读新事件。板端重启后清理过期提醒，避免重播。

提醒通道只保留最新一条，无法保证连续按键逐条送达。若要记录每次点击，使用 H05。

仓库依据　[PC 桥接](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/services/hardware_bridge.py) · [集成测试](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/tests/test_grove_integration.py) · [启动脚本](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/scripts/start_hardware_game_bridge.cmd)

## 3. 动作、按键和声音怎样传

H02–H05 是建议约定，双方需共同实现。H06–H07 仅在选用板端语音脚本时启用。下列时间戳均为示例，真机需校时并生成有效到期时间。

### H02–H05   /   建议的 JSON 格式

| 接口 | 请求或响应样例 |
|---|---|
| H02 返回 | {"device_id":"prism-01","protocol_version":"1","actions":["count_seven","stop"], "muted":false,"busy":false,"session_id":"boot-7"} |
| H03 接收 | {"command_id":"c8","action":"count_seven","period_ms":500, "expires_at_ms":1797753610000} |
| H03 确认 | {"command_id":"c8","status":"accepted"} |
| H04 返回 | {"command_id":"c8","status":"done"} |
| H05 返回 | {"inputs":[{"seq":43,"type":"tap","timestamp_ms":1797753603600, "command_id":"c8"}],"session_id":"boot-7"} |

同一 command_id 只执行一次。accepted 只表示已接收，用 H04 查询 done、failed 或 expired。按键按 session_id 和 seq 去重，重启后切换会话。设备静音时禁止出声。

**H06–H07   /   可选板端语音**

先请求 GET /healthz。再向 POST /synthesize 发 {"text":"我来数前七拍。"}。建议单次 1 至 400 字符，接收 WAV 字节并按文件头解码。合成完成不代表扬声器已经播放。

### 接线参考   /   按板端独立运行的配置估算

| 类型 | 建议数量 | 信号格式或需要回填的参数 |
|---|---|---|
| 输入 | 2 路 | 按键或触摸 1 路，驱动输出 tap。麦克风 1 路，建议交给识别模块的格式为 16 kHz、16 位、单声道 PCM。 |
| 输出 | 2 路 | 棱镜屏幕 1 路，确认分辨率、方向、镜像与有效区域。扬声器 1 路，按实际音频设备播放。 |
| 双向 | 1 条链路 | 局域网通过网线或 Wi-Fi 连接。回填板端地址、服务端口与启动方式。 |

摄像头另加 1 路输入。插座、针脚和电平按板卡型号确认。H01 不传原始音视频。若麦克风、扬声器接板端，需另定识别文本回传和本地播放方式。

仓库依据　[PC 路由](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/services/app.py) · [语音示例](https://github.com/Gold102kim/aociety/blob/1f8cdf307a85eee7085275bbf5b735be406b695f/scripts/jetson_qwen_tts_service.py)

## 4. 给两端开发的补充约定

这些格式与样例可在同目录的 [OpenAPI 文件](./aociety-hardware.openapi.json) 中查看。导入调试工具后，把板端服务和语音服务的地址分别改为实机地址。为了展示完整格式，文件中包含尚未实现的提案。不要向真实设备直接重放文中的动作时间戳。

### H01 的三种测试输入

三条均为同一个接口内的事件。按行分别测试，每次用新的毫秒时间戳替换示例值。

```json
{"events":[{"type":"RiskUpdate","timestamp_ms":1797753600100,"payload":{"A":0.2}}]}
```

```json
{"events":[{"type":"CarePlanReady","timestamp_ms":1797753600101,"payload":{"care_plan":{"decision":"SKIP"}}}]}
```

```json
{"events":[{"type":"CarePlanReady","timestamp_ms":1797753600102,"payload":{"care_plan":{"decision":"CARE"}}}]}
```

对 H01 的一次请求不等于触发一次对话。PC 的 `GET /forest/hardware/status` 读取事件，`POST /forest/hardware/care` 读取并消费最新提醒。只有 `ok=true`、`triggered=true`、`source="llm"` 且 `npc_line` 非空时才考虑播放。模型调用可能收费，失败后不保证自动重试。

### H02–H05 提案的字段与异常

| 编号 | 必填字段与类型 | 约束及结果 |
|---|---|---|
| H02 | `device_id`、`protocol_version`、`session_id` 为非空字符串，`actions` 为字符串数组，`muted`、`busy` 为布尔值 | 协议版本初定为字符串 `"1"`。每次重启换 `session_id`。只下发设备声明支持的动作。 |
| H03 | `command_id`、`action` 是非空字符串，`expires_at_ms` 是正整数毫秒时间戳。`count_seven` 另传正整数 `period_ms` | 同一编号同一请求返回已有确认，不重复执行。复用编号但内容不同返回 409。建议 202 表示已受理，422 表示拒绝。可选动作包括 `count_seven`、`light_on`、`stop`。过期拒绝，`stop` 优先。 |
| H04 | 路径中的 `id` 等于 `command_id`。返回 `command_id`、`status` 及可选字符串 `error` | 已受理指令可处于 `accepted`、`running`、`done`、`failed`、`expired`。未知编号返回 404。仅 `done` 表示执行成功。 |
| H05 | `after` 为非负整数，首次用 0。返回非空字符串 `session_id` 及数组 `inputs`。事件含正整数 `seq`、`timestamp_ms` 和字符串 `type`。有关联动作时附字符串 `command_id` | 首版约定 `type="tap"`。只返回 `seq > after` 的事件，升序。没有事件时返回空数组。检测到新会话时从 0 重读，再按会话与序号去重。 |

H03 拒绝响应示例

```json
{"command_id":"c8","status":"rejected","error":"unsupported_action"}
```

H05 空闲响应示例

```json
{"session_id":"boot-7","inputs":[]}
```

### H06–H07 语音选项

- H06 由选定的语音脚本提供。调用方检查 HTTP 状态与该实现的就绪含义。不要设定多个脚本都一定返回某个固定字段。
- H07 的请求体示例为 `{"text":"我来数前七拍。"}`。去掉前后空白，统一建议 1 至 400 字符。成功接收 WAV 二进制文件，按 WAV 文件头解析采样率、位深和声道。合成失败时不要播放错误响应。
- 电脑本地播放可直接走 `POST /forest/hardware/tts`。如音箱接在板上，另行约定播放控制和音频来源。H07 只合成并返回音频。若麦克风接在板上，需明确谁做识别、结果怎样交给电脑。当前七条未定义跨机传送录音、识别文本或向板端推送播放音频的专用接口。
- 电脑端已有 `GET /forest/hardware/status`，以及 `POST` 的 `game_context`、`care`、`wake_chat`、`tts`，均使用 `/forest/hardware` 前缀。硬件组无需重复实现。

### 交付时回填

| 确认项 | 硬件同学填写 |
|---|---|
| 板卡型号、系统、各外设实际接在哪端 | |
| 要实现的接口编号及数量 | |
| 板端基础地址、可选语音地址、服务启动和重启命令 | |
| 手动产生状态更新、跳过、允许三类事件的方法 | |
| 屏幕接口、分辨率、方向、镜像和有效区域 | |
| 麦克风、识别、播放和静音分别由谁负责 | |
| 按键或触摸方案、信号格式、实际接线和电平 | |
| 选配摄像头的接法、格式、分辨率、帧率与关闭方式 | |
| 首次通过的用例、失败用例和待确认项 | |

当前验收范围为静态协议与模拟事件。仍需在真实设备上确认连通性、断网恢复、按键去重、音频和棱镜显示。
