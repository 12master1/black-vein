/* ============================================================
 *  黑脉 · 感染区 / BLACK VEIN  ——  C 语言版
 *  common.h：全局常量、方块表、数学工具、游戏数据、模块接口
 *  编译：gcc -std=c11（只用 Win32 + OpenGL 1.1，无第三方库）
 * ============================================================ */
#ifndef BV_COMMON_H
#define BV_COMMON_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <stdbool.h>
#include <wchar.h>

/* ---------------- 世界尺寸（与网页版 v11 完全一致） ---------------- */
/* C 语言的数组维度必须是常量表达式，所以这里用宏而不是 const 变量 */
#define WX 34
#define WY 62
#define WZ 34
#define PI_F 3.14159265358979f

/* 容器上限：C 没有 std::vector，用定长数组 + 计数 */
#define MAX_ENEMIES   64
#define MAX_PARTICLES 768
#define MAX_TEXT_TEX  480

/* ---------------- 方块类型 ---------------- */
enum {
    AIR = 0, GRASS, DIRT, STONE, COAL, IRON, GOLD, DIAMOND, EMERALD, LAVA,
    BEDROCK, ENERGY, CORE, LAB, TERM, WOOD, NTYPES
};

/* ---------------- 图集布局（render.c 生成，mesh.c 取 UV） ---------------- */
/* 256×256，8×8 格，每格 32px。岩石族（石头 + 7 种矿石）各占 4 个连续 tile
 * 作为变体，网格阶段再按方块坐标随机取变体并旋转/镜像 UV，
 * 避免整面墙出现"同一块花纹按格重复"的观感。 */
#define ATLAS_S  256
#define ATLAS_N  8
#define ATLAS_TP 32          /* 单格像素 */
#define TILE_GRASS   1
#define TILE_DIRT    2
#define TILE_ROCK0   3       /* 3..34：8 族 × 4 变体 */
#define TILE_LAVA    35
#define TILE_BEDROCK 36
#define TILE_LAB     37
#define TILE_TERM    38
#define TILE_WOOD    39

/* fam: 0 石头 / 1 煤 / 2 铁 / 3 金 / 4 钻石 / 5 绿宝石 / 6 能量 / 7 核心 */
static inline int rockTile(int fam, int variant) { return TILE_ROCK0 + fam * 4 + (variant & 3); }

/* C 里没有 std::min / std::max，用宏代替 */
#define CMIN(a, b) ((a) < (b) ? (a) : (b))
#define CMAX(a, b) ((a) > (b) ? (a) : (b))

extern unsigned char g_world[WX * WY * WZ];
extern short         g_surface[WX * WZ];
extern int           g_campY;
extern int           g_labY;
extern unsigned      g_seed;

/* 井口集散厅中心（含顶部出口），供传送 / 应急灯 / 目标提示使用 */
extern int g_entrX, g_entrY, g_entrZ, g_entrTopY;

static inline int widx(int x, int y, int z) { return x + WX * (y + WY * z); }
static inline bool inWorld(int x, int y, int z)
{
    return x >= 0 && x < WX && y >= 0 && y < WY && z >= 0 && z < WZ;
}

unsigned char blockAt(int x, int y, int z);
bool  solidAt(int x, int y, int z);
bool  breakable(int t);
float hardnessOf(int t);
int   valueOf(int t);
const char* blockLabel(int t);
unsigned baseColor(int t);
bool  isOre(int t);
bool  isGlow(int t);

float noise2(float x, float z);

void  worldGenerate(unsigned seed);

/* ---------------- 向量（C 里没有成员函数，全部写成普通函数） ---------------- */
typedef struct { float x, y, z; } Vec3;

static inline Vec3 v3(float x, float y, float z) { Vec3 v; v.x = x; v.y = y; v.z = z; return v; }
static inline Vec3 add(Vec3 a, Vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline Vec3 sub(Vec3 a, Vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline Vec3 mul(Vec3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float vlen(Vec3 a) { return sqrtf(dot(a, a)); }
static inline Vec3 norm(Vec3 a)
{
    float l = vlen(a);
    return l > 1e-6f ? mul(a, 1.0f / l) : v3(0, 0, 0);
}
static inline Vec3 crossv(Vec3 a, Vec3 b)
{
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

static inline Vec3 camForward(float yaw, float pitch)
{
    float cp = cosf(pitch), sp = sinf(pitch), sy = sinf(yaw), cy = cosf(yaw);
    return v3(-sy * cp, sp, -cy * cp);
}
static inline Vec3 camRight(float yaw) { return v3(cosf(yaw), 0.0f, -sinf(yaw)); }

/* 原来的 int& 输出参数在 C 里改成指针 */
bool raycastVoxel(Vec3 o, Vec3 d, float maxDist, int* hx, int* hy, int* hz, bool hitLava);

/* ---------------- 网格 ---------------- */
void meshInit(void);
void meshRebuildAll(void);
void meshTouch(int x, int y, int z);
void meshFlush(void);
void meshDrawLit(void);
void meshDrawGlow(void);
void meshShutdown(void);
extern int g_meshQuads;

/* ---------------- 渲染 ---------------- */
void gfxInit(void);
void gfxBeginWorld(int w, int h, Vec3 camPos, float yaw, float pitch);
void gfxSetLamp(float range, float cutoffDeg);
void gfxPointLight(int slot, float x, float y, float z, float r, float g, float b, float range);
void gfxDrawSky(void);
void gfxDrawHighlight(int x, int y, int z, float a);
void gfxDrawBox(float cx, float cy, float cz, float sx, float sy, float sz,
                float r, float g, float b, bool glow);
/* 第一人称机械臂（眼空间绘制，坐标与网页版 rig 对齐） */
void gfxDrawArm(float digK, float anim);
int  gfxProject(float wx, float wy, float wz, float* sx, float* sy, float* sz);

void hudBegin(int w, int h);
void hudEnd(void);
void hudRect(float x, float y, float w, float h, float r, float g, float b, float a);
void hudRectOutline(float x, float y, float w, float h, float r, float g, float b, float a, float th);

/* C 不支持默认参数。这里用宏做"可选参数"：
 *   hudText(x,y,size,r,g,b,text)                   → bold=0 align=0
 *   hudText(x,y,size,r,g,b,text,bold)              → align=0
 *   hudText(x,y,size,r,g,b,text,bold,align)
 * 这样游戏里几十处调用一个都不用改。 */
void hudTextEx(float x, float y, int size, float r, float g, float b,
               const char* utf8, int bold, int align);
void hudTextCenterEx(float cx, float y, int size, float r, float g, float b,
                     const char* utf8, int bold);
float hudTextWEx(int size, const char* utf8, int bold);

#define BV_PICK(_1,_2,_3,_4,_5,_6,_7,_8,_9,NAME,...) NAME
#define bv_text9(x,y,s,r,g,b,t,bold,align) hudTextEx(x,y,s,r,g,b,t,bold,align)
#define bv_text8(x,y,s,r,g,b,t,bold)       hudTextEx(x,y,s,r,g,b,t,bold,0)
#define bv_text7(x,y,s,r,g,b,t)            hudTextEx(x,y,s,r,g,b,t,0,0)
#define hudText(...) BV_PICK(__VA_ARGS__, bv_text9, bv_text8, bv_text7, \
                             bv_text7, bv_text7, bv_text7, bv_text7, bv_text7, bv_text7)(__VA_ARGS__)

#define bv_center6(cx,y,s,r,g,b,t)            hudTextCenterEx(cx,y,s,r,g,b,t,0)
#define bv_center7(cx,y,s,r,g,b,t,bold)       hudTextCenterEx(cx,y,s,r,g,b,t,bold)
#define hudTextCenter(...) BV_PICK(__VA_ARGS__, bv_center7, bv_center7, bv_center6, \
                                   bv_center6, bv_center6, bv_center6, bv_center6, bv_center6)(__VA_ARGS__)

#define bv_tw2(s,t)      hudTextWEx(s,t,0)
#define bv_tw3(s,t,bold) hudTextWEx(s,t,bold)
#define hudTextW(...) BV_PICK(__VA_ARGS__, bv_tw3, bv_tw3, bv_tw2, \
                              bv_tw2, bv_tw2, bv_tw2, bv_tw2, bv_tw2)(__VA_ARGS__)

/* ---------------- 敌人 / 粒子 ---------------- */
typedef struct {
    Vec3 pos;
    int kind;              /* 0 爬行者  1 脉兽  2 潜伏者 */
    float hp, maxHp, speed, dmg, radius;
    float atkCd, anim, wander;
    bool alive, awake;
} Enemy;

typedef struct {
    Vec3 p, v;
    float life, maxLife;
    float r, g, b;
    float size;
} Particle;

/* ---------------- 游戏数据 ---------------- */
typedef struct {
    /* 玩家 */
    Vec3 pos, vel;
    float yaw, pitch;
    bool onGround;
    float health, energy, maxHp, maxEnergy;
    float drill, absorb;
    int level, modulePoints;
    int inventory[NTYPES];
    float veinEnergy;
    int score, maxDepth;

    /* 挖掘 */
    bool hasTarget;
    int tgtX, tgtY, tgtZ, tgtType;
    float tgtProg;
    float dmgMap[WX * WY * WZ];

    /* 计时器 */
    float hurtT, shake, bobT, drillKick, lavaScanT, regenT, calmT;
    bool lavaNear;

    /* 世界对象：定长数组 + 计数，替代 std::vector */
    Enemy    enemies[MAX_ENEMIES];
    int      enemyCount;
    Particle particles[MAX_PARTICLES];
    int      particleCount;

    /* 剧情 */
    bool npcDone;
    int  dlgIdx;
    bool npcNear;
    char logTitle[64];
    char logBody[512];
    float logTimer;
    bool logVisible;
    float hintTimer;
    char hint[192];

    /* 统计 */
    float playTime;
    bool  ended;
    bool  won;
} GameData;

extern GameData G;
extern int  g_state;
/* 截图 / 自动演示模式：窗口必然失焦，此时不触发"失焦即暂停" */
extern bool g_shotMode;
extern bool g_running;
extern int  g_winW, g_winH;

/* ---------------- 游戏接口 ---------------- */
void gameInit(void);
void gameUpdate(float dt);
void gameDraw(void);
void gameDrawHUD(void);
void gameDebugDump(void);

void inputKey(int vk, bool down);
void inputMouseDown(int button, bool down);
void inputMouseMove(float dx, float dy);
void inputMouseWheel(float d);
void inputFocusLost(void);
bool gameWantsMouseCapture(void);
const char* gameDialogLine(int idx);
int  gameDialogCount(void);
void flashHint(const char* s);

#endif /* BV_COMMON_H */
