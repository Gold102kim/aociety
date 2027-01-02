# 暮光湾 · UE 5.8 试玩样区

在 UE 中打开 `/Game/Aociety/Maps/Aociety_TwilightBay` 并按 Play。从镇口转身可返回森林雪镇的木屋和居民区，沿路灯下坡约 155 米，经两处弯道到栈桥和灯塔。原始关卡及默认地图保持不变。

在仓库根目录用 PowerShell 单独运行地图。

```powershell
& "E:/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe" "$PWD/ue5_project/Aociety.uproject" /Game/Aociety/Maps/Aociety_TwilightBay -game -windowed -ResX=1600 -ResY=900 -NoSplash
```

## 海边小屋和移动

在暮光湾按 G 切换步行和快跑。第一座小屋在石路旁，另一座从栈桥侧面的开口沿短栈道进入。靠近门按 F 开门，走出门扇范围后可按 F 关门。日落后极光随太阳高度渐显。

## 观察光线

- 默认为傍晚，现实 30 分钟对应游戏内一天。可追加 `-AocietyStartHour=8 -BayDaySeconds=0` 固定观察上午，改成 12、17.5、21 对比正午、黄昏和夜间。设为 `-BayDaySeconds=120` 可以在两分钟内看一整天。
- 日月、灯光和曝光由 AocietyGameMode 按地图名和场景标签控制。Sky Atmosphere、Volumetric Cloud、实时捕获的 Sky Light、指数高度雾与局部雾共同形成远景。沿用项目的 Lumen 软件追踪配置。海面 M_SeaGlass 采用 Single Layer Water，波浪由世界位置偏移和动态法线驱动，包含吸收与散射。反射表现受画质、可见范围与视角影响。
- 近景使用蓝花楹网格、花叶遮罩、实例化草木及岩岸。花簇使用生成的透明纹理。路面、灯塔灰泥和木板使用法线与粗糙度贴图。路灯玻璃 M_LanternGlass 使用半透明表面着色和菲涅耳响应。路灯和 wild_rooibos_bush 的网格关闭 Nanite 以保留透光材质。雪镇保留 Niagara 的 NS_SnowStorm。花瓣由材质偏移驱动。
- 远山和灯塔内部仅为景观。没有游泳，落水后返回栈桥入口附近。小屋使用现有 Modular_Rural_Cabin 模块和 LivingRoom/sofa2 等道具，海边露台从石路末段的木栈道进入。调整地形后应同步检查边界、落水返回点、居民路线和测试路线。
- 六名居民中，npc_04 在坡道活动，npc_06 在栈桥活动。其余四人留在镇里。Bay_Promenade 和 Bay_PierKeeper 标签在 AAocietyNPCCharacter 中选择相应路线。移动前逐段检查落脚点和净空，对话时暂停，接近和离开使用不同距离阈值，转身时限制角速度。模型缩放以导入高度为准，脚底偏移按各自骨骼网格原点计算。

## 近景材质和网格

- 路面 M_HarbourSetts 按道路中心线铺设旧石块，在路肩混入泥土、法线和粗糙度。SM_Kerbstones 的高度沿坡度变化。VillageGrade 由旧镇五块地表的高程合成，只在暮光湾替代原地面。M_Heather 在土坡混合两组不同方向和尺度的地表采样。
- 栈桥使用 SM_Harbour/Decking。M_Salvage 按每块 25 厘米宽的木板错开纹理，粗糙度限制在 0.69 至 0.96。扶手、立柱、柱脚、索具和桥灯分开建模。若移动栈桥或调整朝向，同时更新木材中的世界坐标原点、方向和 NPC 路点。
- 海面 SM_BayShelf 使用 M_SeaGlass。五组重力波控制几何起伏，Tide 目录下的三对波谱纹理控制不同尺度的波面斜率。远处根据像素覆盖范围逐步滤掉细纹。TidalLedge 将礁石扫描边缘收至水面下，M_Intertidal 按水线高度改变颜色和粗糙度。当前水面基准为世界坐标 Z = -1060 厘米。湿痕与基础水位关联，未模拟逐浪冲滩、船尾迹和流体碰撞。
- 花树使用 Haven/Boughs 下的 BayJacaranda。枝叶、花簇和树干分槽。Haven/Botany 下的草本、灌木独立使用色彩、法线与遮罩，风动由材质驱动。草坡保留疏密变化和少量露土。

如需重建海面波谱，使用安装 NumPy 和 Pillow 的普通 Python 在仓库根目录执行 `python ue5_project/Tools/generate_bay_wave_maps.py ue5_project/Saved/BayWaves`。脚本只输出六张 PNG。重新导入 TwilightBay/Tide 同名资产时使用 Normalmap 压缩，关闭 sRGB 和绿色通道翻转。三个波段的物理尺寸、主波长、传播方向与幅度归一化系数须和 M_SeaGlass 保持同步。运行地图无需 Python。

## 新增素材

资产保存在 Content/Aociety/TwilightBay。Poly Haven 素材按 [CC0](https://polyhaven.com/license) 使用，下面列出导入来源。原工程资产沿用各自的授权。

- [coast_rocks_03](https://polyhaven.com/a/coast_rocks_03)
- [coastal_cliff_02](https://polyhaven.com/a/coastal_cliff_02)
- [concrete_pavement_02](https://polyhaven.com/a/concrete_pavement_02)
- [cobblestone_floor_08](https://polyhaven.com/a/cobblestone_floor_08)
- [flower_heliophila](https://polyhaven.com/a/flower_heliophila)
- [forest_ground_04](https://polyhaven.com/a/forest_ground_04)
- [grass_medium_01](https://polyhaven.com/a/grass_medium_01)
- [grass_medium_02](https://polyhaven.com/a/grass_medium_02)
- [jacaranda_tree](https://polyhaven.com/a/jacaranda_tree)
- [mountainside](https://polyhaven.com/a/mountainside)
- [shrub_02](https://polyhaven.com/a/shrub_02)
- [street_lamp_01](https://polyhaven.com/a/street_lamp_01)
- [weathered_planks](https://polyhaven.com/a/weathered_planks)
- [white_plaster_rough_01](https://polyhaven.com/a/white_plaster_rough_01)
- [wild_rooibos_bush](https://polyhaven.com/a/wild_rooibos_bush)

## 回归测试

仅在非 Shipping 的独立游戏进程中，追加 -AocietyBayWalkTest 可让角色按正常移动输入沿主路行走，记录五个检查点并在完成或超时后退出。以日志 BayWalk finished with 5 stations 为通过依据。检查点截图写到 Saved/BayWalk1.png 至 BayWalk5.png。

如需逐帧记录，在上述测试参数外追加 -BayCapture -benchmark -fps=24。先保留之前需要的素材并准备好空的 Saved/TwilightFrames 文件夹。测试会从 Bay_00000.png 起按序写入同名文件。固定步长录制不能用于报告实时帧率。

独立运行追加 `-BayTimeStudy -benchmark -fps=24` 可实录从清晨到夜间的固定机位延时。使用空的 Saved/BayStudy 目录。两种录制模式分别运行。重新导入资产后，在独立游戏的日志中搜索 missing usage flag、Invalid material 与 Failed to compile Material，确认材质仍支持对应的 Nanite 和实例化用途。

在独立游戏中单独追加 `-BaySurfaceStudy -benchmark -fps=24 -ExecCmds="r.MotionBlurQuality 0"` 可复拍 28 个固定机位。启动前在 Saved 下准备好 BaySurfaces 目录，保留需要的旧文件。各机位等候 38 帧再截图。追加 `-BaySurfaceFrames=72` 可为每个机位录制 72 帧，输出名如 Ocean_0000.bmp 到 Ocean_0071.bmp。全套 1080p 序列请预留 15 GB 空间。默认只输出单张 Ocean.png。此功能限非 Shipping 构建。首次编译材质后需核实没有棋盘格占位。

## 本机构建

已安装的 Tripo3DUEBridge 有编辑器二进制，但当前副本缺少 ThirdParty/IXWebSocket/Lib/Win64/IXWebSocket.lib。重新编译时可在本地临时关闭该编辑器插件，编译后恢复项目配置。正式构建机器应补齐对应插件开发依赖。仅发布地图无法更新原代码中设定的地图边界，需同时构建本版 AocietyGameMode。

## 暮光湾操作与检查

在场景中按 T 切换到下个时段，按 Y 轮换晴朗、海雾和松林飘雪。降雪集中在雪镇，地面积雪保留。G 切换跑步，F 在门前开关门。按 P 可查看时间、天气和音乐状态，并用鼠标操作。M 暂停或继续音乐，N 随机切歌。十首音乐打乱顺序，每轮播完再重新排列。

暮光湾默认关闭自动 AI 闲聊。如需恢复，启动时追加 -BayAmbientAI，会调用后端。手动交谈仍可能产生费用。

开发版使用 -BayReviewControls -benchmark -fps=24 进行操作和六栋雪屋入户测试。检查日志中的 Lodge depth，正数表示越过门槛。该模式会在 Saved 下写入 Inbox7、Pause7 和 Lodge1 至 Lodge6 的同名 PNG，完成后自动退出。