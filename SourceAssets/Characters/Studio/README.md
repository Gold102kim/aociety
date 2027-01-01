# 创建角色 · 初雪与蔷薇

本版贡献者为 [@Heavensent520](https://github.com/Heavensent520)，负责初雪与蔷薇的角色建模、捏脸页面、小镇玩家替换和移动动画。素材来源与使用范围见文末。

[两套模型的 360° 转台](StudioOrbit.mp4) · [正面定稿](IvoryFront.png) · [可编辑的 Blender 源文件](Ivory.blend) · [UE 捏脸实拍](IvoryUEAngle.png)

初雪沿用定稿的奶茶棕低马尾、琥珀眸、象牙白针织衫、刺绣翻领和雾蓝百褶裙。头顶到下巴约占身高的 15%，含鞋高约 158 cm，脚底在地面，默认放松 A 姿势。侧面和背面按正面设定补全。后续预设沿用这套比例、面部风格和低饱和配色。

| 预设 | 独立模型 | 头部细节 | 全身四视图 | UE 页面 |
| --- | --- | --- | --- | --- |
| 初雪 · 低马尾、鹅蛋脸、琥珀眸、雾蓝百褶裙 | [Ivory.glb](Ivory.glb) | [近景](IvoryHead.png) | [四视图](IvoryViews.png) | [全身](IvoryUE.png) · [正脸](IvoryUEHead.png) |
| 蔷薇 · 花饰盘发、圆脸、蓝眸、蔷薇花边裙 | [Rose.glb](Rose.glb) | [近景](RoseHead.png) | [四视图](RoseViews.png) | [全身](RoseUE.png) |

![初雪头部三视图](IvoryHead.png)

## 在小镇里试用

双击 [OpenTown.cmd](../../../ue5_project/Tools/OpenTown.cmd) 启动小镇，默认操控初雪。WASD 移动，鼠标转动视角，空格跳跃，E 与附近居民互动。[查看小镇实机录像](IvoryTown.mp4)。

在游戏中按 **P → 创建角色**，也可以在 Windows 下双击 [OpenCharacterStudio.cmd](../../../ue5_project/Tools/OpenCharacterStudio.cmd) 直接进入。左键拖动旋转，滚轮缩放，左右箭头每次转 15°。在「视角」里切换面部、半身和全身。

「预设」里的发型、脸型、瞳色和服装可以独立混搭。切换预设时保留六项微调。「捏脸」中的「还原五官」只把六项微调归零。按 P 返回菜单，再按 P 回小镇。离开创建页会释放本次预览，捏脸修改暂不写入存档或同步到小镇玩家。

启动脚本使用 UE 5.8 的 Development 游戏模式，首次缺少项目 DLL 时编译 AocietyEditor。可通过环境变量 `UE_5_8_ROOT` 指向含有 Engine 文件夹的安装目录。修改 C++ 后可运行 `OpenCharacterStudio.cmd /build`。本地 Tripo3DUEBridge 缺少 IXWebSocket.lib，脚本仅在本次编译和启动时跳过该插件，不改项目配置。正常游戏不传 `-CharacterStudio` 时仍从小镇开始。

## 在 Blender 修改

用 Blender 4.5 LTS 打开 [Ivory.blend](Ivory.blend)。贴图已打包，按 F12 可以渲染全身。选中 `Face_Tint` 后编辑以下参数。眼睑、瞳孔、嘴唇、耳朵与刘海通过驱动器联动。骨架在视口中默认隐藏，可在大纲视图里显示 `Armature`。

| 位置 | 参数 | 用途 |
| --- | --- | --- |
| 物体数据 → 形态键 | `FaceWidth`、`ChinLength` | 脸部宽度、下巴长度 |
| 物体数据 → 形态键 | `EyeSize`、`EyeDistance` | 眼睛大小、眼间距 |
| 物体数据 → 形态键 | `NoseTip`、`MouthWidth` | 鼻尖高度、嘴巴宽度 |
| 物体数据 → 形态键 | `RoundFace` | 0 为鹅蛋脸，1 为圆脸 |
| 物体 → 自定义属性 | `Pinned hair`、`Blue eyes`、`Rose skirt` | 切换盘发、蓝眸、花边裙与配套蝴蝶结 |

六项微调在 Blender 里取值为 −1 到 1，对应游戏中的 −100 到 100。两个 GLB 分别包含选定的发型与服装、贴图、顶点色、蒙皮和形态键。GLB 的形态键跟随各自网格，跨物体联动由 Blender 源文件或 UE 负责。

## 交给 UE 美术

游戏资产位于 [Content/Aociety/Characters/Studio](../../../ue5_project/Content/Aociety/Characters/Studio)。[SK_Ivory.fbx](SK_Ivory.fbx) 同时带两套发型和裙子，单独打开会看到部件重叠。检查单套造型请用上面的 GLB。UE 的默认网格用 `M_IvoryHidden` 隐藏备用部件，创建页在自己的实例上切换材质与分段。

在本目录运行下列命令，可把保存后的场景重新导出到项目的 Saved 目录。脚本在独立后台进程中合并网格、清零形态键并导出两套部件，不回写源文件。此命令要求 `blender` 在 PATH 中，也可以替换为 Blender 可执行文件路径。

```powershell
blender --background Ivory.blend --python-exit-code 1 --python export_studio_fbx.py -- ../../../ue5_project/Saved/StudioExport
```

- 使用 UE 5.8 的 FBX 骨骼网格导入流程，保留原骨架、法线和材质槽名，启用 Import Morph Targets，顶点色选 Replace，关闭自动生成材质和动画。此版本使用的是传统 FBX 导入器。
- 针织衫正面、发丝和针织纹理分别使用 [T_IvoryDesign](T_IvoryDesign.png)、[T_IvoryStrands](T_IvoryStrands.png) 和 [T_IvoryCable](T_IvoryCable.png)。修改纹理后分别重新导入对应贴图。
- 重新导入后，在 UE 的 Python 环境中执行 [audit_character_studio.py](../../../ue5_project/Content/Python/audit_character_studio.py)，只读核对身高、地面、骨架、7 项形态键、12 个材质槽和 3 张贴图。再进页面检查换装与六个滑杆的两端。

小镇与创建页共用 SK_Ivory。初雪约 41.4 万三角面，蔷薇约 43.9 万，合并的 UE 网格约 48.5 万。小镇使用 25 根骨骼和 AocietyIvoryAnimInstance 驱动待机、行走、跑动、转弯、跳跃与落地。裙摆由骨盆和左右大腿共同驱动。小镇使用 M_IvoryTown 及其材质实例。尚未做独立手指控制或游戏用 LOD。

## 素材来源与使用范围

以项目提供的 [定稿图](IvoryFront.png) 为美术基准。[Tripo H2.5 任务](https://studio.tripo3d.ai/zh/workspace/generate/e5ccdde1-40ca-48ff-bf5e-0a6a1724fc16) 的免费 4K 导出提供了上衣和袖子的部分基础网格。头脸、眼睛、发型、手、领饰、裙子、袜鞋和变形在本地重新制作。根据 [Tripo 免费方案说明](https://www.tripo3d.ai/help/billing/free-plan-features-and-trial-information)，免费方案生成的模型公开且不可商用。含这部分网格的版本仅作非商业原型，商业发布前需替换相关部分或另行确认授权。
