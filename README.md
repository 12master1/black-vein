# 黑脉 · 感染区 / BLACK VEIN —— C 语言版

一个用 **纯 C（C11）** 写的 3D 体素挖掘游戏。世界、噪声、网格、渲染、玩法逻辑全部自己实现，
**零第三方依赖**：只用 Win32 API + OpenGL 1.1 固定管线 + GDI 造字，
不用 GLFW / SDL / raylib / DirectX，也不需要任何图片、模型、字体资源文件
（所有贴图在启动时由代码程序化生成，中文文字用 GDI 实时渲染成纹理）。

![营地井口](shots/final-camp.png)

![地下集散厅](shots/final-hall.png)

## 编译

需要 MinGW-w64 的 **gcc**（GCC 9 以上，支持 `-std=c11`）。

在项目根目录执行：

```bat
gcc -std=c11 -O2 -ffast-math -static -o black_vein.exe ^
    src\main.c src\world.c src\mesh.c src\render.c src\game.c src\hud.c ^
    -lopengl32 -lgdi32 -luser32
```

也可以直接双击 `build.bat`，它会自动查找 `C:\bvtc\ucrt64` 或 `./_toolchain/msys/ucrt64`
下的 gcc；找不到就用 PATH 上的 `gcc`。

`-static` 让产物不依赖 libgcc / winpthread 等 DLL，编译出来是一个独立 exe。

## 运行

双击 `black_vein.exe`，或在命令行执行：

```bat
black_vein.exe
```

进入标题页后按 **回车** 开始。默认窗口 1280×720。

## 操作

| 按键 | 作用 |
| --- | --- |
| W A S D | 移动 |
| 鼠标 | 转动视角（头灯跟着转） |
| 按住鼠标左键 | 挖掘方块 / 钻击感染体 |
| 空格 | 跳跃 |
| Shift | 疾行 |
| E | 与 NPC 交谈 / 确认 / 在物资仓用晶体充能 |
| B | 打开物资仓 |
| 1 / 2 / 3 | 消耗模组点装配模组 |
| Esc | 暂停 |
| R | 结算后重开 |

## 玩法

从地表营地出发，沿木门架后的台阶下到检修巷，再进入地下集散厅。
一路向下挖：煤、铁、金、钻石、绿宝石、能量晶体分布在不同的深度区间。
头灯只有一盏、锥角 57°，锥外是真的黑；感染体会在黑暗里靠近，靠头灯里的两点绿光判断方向。
最终目标是挖到最底层、切断「源体核心」。

## 源码结构

| 文件 | 职责 |
| --- | --- |
| `src/common.h` | 全局常量、方块枚举、图集布局、Vec3 数学、GameData 结构、模块接口 |
| `src/main.c` | Win32 窗口 + 消息循环 + OpenGL 上下文 + 主循环 + 调试参数 |
| `src/world.c` | 方块表、值噪声 / fbm、地形与矿脉生成、井口台阶、体素射线（DDA） |
| `src/mesh.c` | 8×8 区块网格：逐面剔除 + 顶点 AO + 每面 UV 变体，只重建脏区块 |
| `src/render.c` | 256×256 程序化图集、头灯聚光灯、点光源、HUD 文字（GDI）、第一人称机械臂 |
| `src/game.c` | 玩法主循环：移动碰撞、挖掘、感染体 AI、NPC、剧情日志、升级 |
| `src/hud.c` | 标题页、HUD、对话框、物资仓、结算界面 |

一共 6 个 `.c` 文件 + 1 个头文件，约 3400 行。

## 几个实现细节

**1. 没有用任何 C++ 特性。** 项目全部是 `.c`，用 `gcc -std=c11` 编译。
`std::vector` 换成 `data/count/cap` 的动态数组（见 `mesh.c` 的 `VtxVec`），
`std::map` 换成定长数组 + 线性查找（见 `render.c` 的 `g_textCache`），
`std::min/std::max` 换成 `CMIN/CMAX` 宏，lambda 全部提升为 `static` 函数，
引用参数改成指针，`bool` 用 `<stdbool.h>`。

**2. 默认参数用宏模拟。** C 不支持默认参数，但 HUD 里 `hudText(...)` 有几十处调用
只想传 7 个参数。`common.h` 里用可变参数宏按个数分派到 `hudTextEx`，
调用写法不用改。

**3. 贴图不重复。** 图集 256×256、8×8 格，石头和 7 种矿石各生成 **4 个变体**；
网格阶段按方块坐标哈希选变体，再按「方块 + 面序号」哈希把 UV 做 4 向旋转或镜像，
一面墙有 32 种组合，肉眼看不出同花纹按格重复。UV 每格向内缩 1 像素，
避免 `GL_LINEAR` 采到隔壁格导致接缝出现暖色亮线。

**4. 只重建脏区块。** 世界切成 5×5 个 8×8 区块，挖掉一块只把受影响的区块标脏，
下一帧重算那几块，不是每挖一下就重建整个世界。

**5. 中文文字。** 用 GDI 把 UTF-8 串转成宽字符、`TextOutW` 画到 DIB、取亮度做 alpha，
再补成 2 的幂尺寸上传为纹理（GL 1.1 不支持非 2 次幂纹理），按「字号|粗体|文本」缓存复用。

## 调试参数

程序支持几个命令行参数，方便无人值守截图和地形检查：

```bat
black_vein.exe --shot out.bmp --frames 150 --autoplay
black_vein.exe --probe                       :: 打印出生点地表高度场
black_vein.exe --warp3 17.5 33.3 7.6 --yaw 0 --pitch -0.06
black_vein.exe --putenemy 1 6                :: 在正前方 6 m 放一只脉兽
```
