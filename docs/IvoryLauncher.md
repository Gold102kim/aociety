# 暮光湾角色联调

在 Windows 本机使用 Node 24、pnpm 11 和 UE 5.8 Development Editor。桌面端基于团队的 codex/grove-town-integration 分支，游戏使用 scene/aociety-grove-town 的暮光湾。

1. 拉取 Git LFS 模型后，运行 pnpm install --frozen-lockfile 和 pnpm build:compile。编译 AocietyEditor 时如无 Tripo 插件库，可使用 -DisablePlugin=Tripo3DUEBridge。
2. 将 config/game.twilight.example.json 复制到 config/game.local.json，按本机路径调整 UE 和 uproject 的位置。该示例仅启动游戏，不自动启动居民后端。
3. 双击 StartIvory.cmd，注册或登录本机账号。进入「虚拟分身 → 人格录入」，按需开启「使用本机画像」。直接选择偏好无需启用云端处理。关闭开关也会关闭 AI 对话的画像学习，重新开启默认只读。
4. 点击「捏脸并进入暮光湾」，修改预设与五官后保存。游戏内按 P 可再次编辑。取消会丢弃尚未保存的改动。普通启动首次进入捏脸页，之后直接读取保存的角色。

桌面端显示初雪基础模型。游戏按本机账号分别保存四个预设选项和六项脸部参数，位于 ue5_project/Saved/Ivory。直接运行 UE 使用 local.json。清理 Saved 前请备份角色。不同机器之间不会自动同步。

登录信息仅用于开发版本的本机存档选择。偏好字段限定为回复风格、音乐类型，不传递问卷、草稿、记忆原文。临时对话和画像关闭时不传偏好。游戏取启动时的快照，改动在下一次启动后生效。游戏内使用简洁或详细的对话记录排版和音乐话题提示，不修改 NPC 模型或发送画像给居民服务。

可运行 pnpm typecheck、pnpm test:representative、pnpm test:contracts 和 pnpm test:session 复查数据隔离和会话交接。
