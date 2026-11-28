# 黑脉 · 感染区 —— C++ 原生版

**技术栈：C++17 / Win32 API / OpenGL 1.1（固定管线）/ GDI**

![营地井口](shots/final-camp.png)

![地下集散厅](shots/final-hall.png)

网页版 v11 的 C++ 重制，**零第三方依赖**：只用 Win32 + OpenGL 1.1 固定管线 + GDI 造字，
不用 GLFW / SDL / raylib / DirectX，也不需要任何资源文件（贴图全部在启动时程序化生成）。

## 运行

双击 `black_vein.exe`（已静态链接，不依赖任何 DLL）。

## 构建

双击 `build.bat`，或手动：

```bat
"<mingw>\bin\g++.exe" -std=c++17 -O2 -ffast-math -static -o black_vein.exe ^
  src\main.cpp src\world.cpp src\mesh.cpp src\render.cpp src\game.cpp src\hud.cpp ^
  -lopengl32 -lgdi32 -luser32
```

要求 MinGW-w64 g++（GCC 13+）。`build.bat` 会依次找：工程内 `_toolchain\msys\ucrt64`、
`C:\bvtc\ucrt64`、PATH 上的 `g++`；找到后会把它的 `bin` 加进 PATH（g++ 需要能唤起
`cc1plus`，否则会静默失败）。

## 操作

| 键 | 作用 |
| --- | --- |
| WASD | 移动 |
| 鼠标 | 转视角（按住左键挖掘 / 攻击） |
| 空格 | 跳跃 |
| Shift | 疾行 |
| E | 交谈 / 确认 / 用能量晶体充能 |
| B | 物资仓 |
| 1 / 2 / 3 | 装配模组 |
| Esc | 暂停 |

## 源码结构

| 文件 | 职责 |
| --- | --- |
| `src/common.h` | 世界尺寸、方块表、图集布局、GameData、模块接口 |
| `src/main.cpp` | Win32 窗口与消息循环，以及 `--shot/--frames/--autoplay/--probe/--warp3/--carve` 等调试参数 |
| `src/world.cpp` | 噪声地形、矿脉、井口台阶、检修巷、集散厅、核心舱、体素射线 |
| `src/mesh.cpp` | 8×8 区块网格：逐面剔除 + 顶点 AO + 每面 UV 变体，只重建脏区块 |
| `src/render.cpp` | 256×256 程序化图集、头灯聚光、点光源、HUD 文字（GDI）、第一人称机械臂 |
| `src/game.cpp` | 游戏主循环、挖掘、敌人、NPC、灯光、日志、升级 |
| `src/hud.cpp` | 标题页、HUD、对话框、物资仓、结算 |

## 与网页版 v11 的对应

同一套世界尺寸（34×62×34）、同一套方块硬度 / 矿价 / 升级曲线、同一段剧情文本与数据日志。
差异只在实现层：网页版是 three.js 的实例化网格 + 烘焙 AO，这里是 CPU 端每面写顶点、
GL 固定管线逐帧上传（区块级缓存）；贴图为程序化生成而非 canvas 绘制。

## 贴图不重复的做法

- 图集 256×256 / 8×8 格，每格 32px；石头与 7 种矿石各生成 **4 个变体**。
- 网格阶段按方块坐标哈希取变体，并按「方块 + 面序号」哈希对 UV 做 4 向旋转 / 镜像，
  因此一面墙有 4×8 种组合，肉眼看不出同花纹按格重复。
- UV 每格向内缩 1 像素，避免 `GL_LINEAR` 采到隔壁格（否则接缝会出现暖色亮线）。
