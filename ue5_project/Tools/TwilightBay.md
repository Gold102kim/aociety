# 暮光湾 · UE 5.8 试玩样区

在 UE 中打开 `/Game/Aociety/Maps/Aociety_TwilightBay` 并按 Play。从镇口转身可返回森林雪镇的木屋和居民区，沿路灯下坡约 155 米，经两处弯道到栈桥和灯塔。原始关卡及默认地图保持不变。

在仓库根目录用 PowerShell 单独运行地图。

```powershell
& "E:/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe" "$PWD/ue5_project/Aociety.uproject" /Game/Aociety/Maps/Aociety_TwilightBay -game -windowed -ResX=1600 -ResY=900 -NoSplash
```

## 观察光线

- 默认为傍晚，现实 30 分钟对应游戏内一天。可追加 `-AocietyStartHour=8 -BayDaySeconds=0` 固定观察上午，改成 12、17.5、21 对比正午、黄昏和夜间。设为 `-BayDaySeconds=120` 可以在两分钟内看一整天。
- 日月、灯光和曝光由 AocietyGameMode 按地图名和场景标签控制。Sky Atmosphere、Volumetric Cloud、实时捕获的 Sky Light、指数高度雾与局部雾共同形成远景。沿用项目的 Lumen 软件追踪配置。海面 M_SeaGlass 采用 Single Layer Water，波浪由世界位置偏移和动态法线驱动，包含吸收与散射。反射表现受画质、可见范围与视角影响。
- 近景使用蓝花楹网格、花叶遮罩、实例化草木及岩岸。花簇使用生成的透明纹理。路面、灯塔灰泥和木板使用法线与粗糙度贴图。路灯玻璃 M_LanternGlass 使用半透明表面着色和菲涅耳响应。路灯和 wild_rooibos_bush 的网格关闭 Nanite 以保留透光材质。雪镇保留 Niagara 的 NS_SnowStorm。花瓣由材质偏移驱动。
- 远山和灯塔内部仅为景观。没有游泳，落水后返回栈桥入口附近。没有新增 NPC 陪走。调整地形后应同步检查边界、落水返回点以及测试路线。

## 新增素材

资产保存在 Content/Aociety/TwilightBay。Poly Haven 素材按 [CC0](https://polyhaven.com/license) 使用，下面列出导入来源。原工程资产沿用各自的授权。

- [coast_rocks_03](https://polyhaven.com/a/coast_rocks_03)
- [coastal_cliff_02](https://polyhaven.com/a/coastal_cliff_02)
- [concrete_pavement_02](https://polyhaven.com/a/concrete_pavement_02)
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

## 本机构建

已安装的 Tripo3DUEBridge 有编辑器二进制，但当前副本缺少 ThirdParty/IXWebSocket/Lib/Win64/IXWebSocket.lib。重新编译时可在本地临时关闭该编辑器插件，编译后恢复项目配置。正式构建机器应补齐对应插件开发依赖。仅发布地图无法更新原代码中设定的地图边界，需同时构建本版 AocietyGameMode。
