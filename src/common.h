// ============================================================
//  黑脉 · 感染区 / BLACK VEIN  ——  C++ 原生版
//  common.h：全局常量、方块表、数学工具、游戏数据、模块接口
//  依赖：只使用 Win32 + OpenGL 1.1，不引用任何第三方库
// ============================================================
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <GL/gl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <wchar.h>
#include <string>
#include <vector>
#include <map>
#include <algorithm>

// ---------------- 世界尺寸（与网页版 v11 完全一致） ----------------
static const int WX = 34, WY = 62, WZ = 34;
static const float PI_F = 3.14159265358979f;

// ---------------- 方块类型 ----------------
enum {
    AIR = 0, GRASS, DIRT, STONE, COAL, IRON, GOLD, DIAMOND, EMERALD, LAVA,
    BEDROCK, ENERGY, CORE, LAB, TERM, WOOD, NTYPES
};

// ---------------- 图集布局（render.cpp 生成，mesh.cpp 取 UV） ----------------
// 256×256，8×8 格，每格 32px。岩石族（石头 + 7 种矿石）各占 4 个连续 tile
// 作为变体，网格阶段再按方块坐标随机取变体并旋转/镜像 UV，
// 避免整面墙出现"同一块花纹按格重复"的观感。
static const int ATLAS_S  = 256;
static const int ATLAS_N  = 8;
static const int ATLAS_TP = 32;          // 单格像素
static const int TILE_GRASS = 1;
static const int TILE_DIRT  = 2;
static const int TILE_ROCK0 = 3;         // 3..34：8 族 × 4 变体
static const int TILE_LAVA    = 35;
static const int TILE_BEDROCK = 36;
static const int TILE_LAB     = 37;
static const int TILE_TERM    = 38;
static const int TILE_WOOD    = 39;
// fam: 0 石头 / 1 煤 / 2 铁 / 3 金 / 4 钻石 / 5 绿宝石 / 6 能量 / 7 核心
inline int rockTile(int fam, int variant) { return TILE_ROCK0 + fam * 4 + (variant & 3); }

extern unsigned char g_world[WX * WY * WZ];
extern short         g_surface[WX * WZ];
extern int           g_campY;
extern int           g_labY;
extern unsigned      g_seed;
// 井口集散厅中心（含顶部出口），供传送 / 应急灯 / 目标提示使用
extern int           g_entrX, g_entrY, g_entrZ, g_entrTopY;

inline int widx(int x, int y, int z) { return x + WX * (y + WY * z); }
inline bool inWorld(int x, int y, int z) { return x >= 0 && x < WX && y >= 0 && y < WY && z >= 0 && z < WZ; }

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

// ---------------- 向量 ----------------
struct Vec3 { float x, y, z; };
inline Vec3 v3(float x, float y, float z) { Vec3 v = { x, y, z }; return v; }
inline Vec3 add(Vec3 a, Vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline Vec3 sub(Vec3 a, Vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline Vec3 mul(Vec3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float vlen(Vec3 a) { return sqrtf(dot(a, a)); }
inline Vec3 norm(Vec3 a) { float l = vlen(a); return l > 1e-6f ? mul(a, 1.0f / l) : v3(0, 0, 0); }
inline Vec3 crossv(Vec3 a, Vec3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }

inline Vec3 camForward(float yaw, float pitch) {
    float cp = cosf(pitch), sp = sinf(pitch), sy = sinf(yaw), cy = cosf(yaw);
    return v3(-sy * cp, sp, -cy * cp);
}
inline Vec3 camRight(float yaw) { return v3(cosf(yaw), 0.0f, -sinf(yaw)); }

bool raycastVoxel(Vec3 o, Vec3 d, float maxDist, int& hx, int& hy, int& hz, bool hitLava);

// ---------------- 网格 ----------------
void meshInit();
void meshRebuildAll();
void meshTouch(int x, int y, int z);
void meshFlush();
void meshDrawLit();
void meshDrawGlow();
void meshShutdown();
extern int g_meshQuads;

// ---------------- 渲染 ----------------
void gfxInit();
void gfxBeginWorld(int w, int h, Vec3 camPos, float yaw, float pitch);
void gfxSetLamp(float range, float cutoffDeg);
void gfxPointLight(int slot, float x, float y, float z, float r, float g, float b, float range);
void gfxDrawSky();
void gfxDrawHighlight(int x, int y, int z, float a);
void gfxDrawBox(float cx, float cy, float cz, float sx, float sy, float sz,
                float r, float g, float b, bool glow);
// 第一人称机械臂（眼空间绘制，坐标与网页版 rig 对齐）
void gfxDrawArm(float digK, float anim);
int  gfxProject(float wx, float wy, float wz, float* sx, float* sy, float* sz);

void hudBegin(int w, int h);
void hudEnd();
void hudRect(float x, float y, float w, float h, float r, float g, float b, float a);
void hudRectOutline(float x, float y, float w, float h, float r, float g, float b, float a, float th);
void hudText(float x, float y, int size, float r, float g, float b, const char* utf8, bool bold = false, int align = 0);
float hudTextW(int size, const char* utf8, bool bold = false);
void hudTextCenter(float cx, float y, int size, float r, float g, float b, const char* utf8, bool bold = false);

// ---------------- 敌人 / 粒子 ----------------
struct Enemy {
    Vec3 pos;
    int kind;              // 0 爬行者  1 脉兽  2 潜伏者
    float hp, maxHp, speed, dmg, radius;
    float atkCd, anim, wander;
    bool alive, awake;
};

struct Particle {
    Vec3 p, v;
    float life, maxLife;
    float r, g, b;
    float size;
};

// ---------------- 游戏数据 ----------------
struct GameData {
    // 玩家
    Vec3 pos, vel;
    float yaw, pitch;
    bool onGround;
    float health, energy, maxHp, maxEnergy;
    float drill, absorb;
    int level, modulePoints;
    int inventory[NTYPES];
    float veinEnergy;
    int score, maxDepth;

    // 挖掘
    bool hasTarget;
    int tgtX, tgtY, tgtZ, tgtType;
    float tgtProg;
    float dmgMap[WX * WY * WZ];

    // 计时器
    float hurtT, shake, bobT, drillKick, lavaScanT, regenT, calmT;
    bool lavaNear;

    // 世界对象
    std::vector<Enemy> enemies;
    std::vector<Particle> particles;

    // 剧情
    bool npcDone;
    int  dlgIdx;
    bool npcNear;
    char logTitle[64];
    char logBody[512];
    float logTimer;
    bool logVisible;
    float hintTimer;
    char hint[192];

    // 统计
    float playTime;
    bool  ended;
    bool  won;
};

extern GameData G;
extern int  g_state;
// 截图 / 自动演示模式：窗口必然失焦，此时不触发"失焦即暂停"
extern bool g_shotMode;
extern bool g_running;
extern int  g_winW, g_winH;

// ---------------- 游戏接口 ----------------
void gameInit();
void gameUpdate(float dt);
void gameDraw();
void gameDrawHUD();
void gameDebugDump();

void inputKey(int vk, bool down);
void inputMouseDown(int button, bool down);
void inputMouseMove(float dx, float dy);
void inputMouseWheel(float d);
void inputFocusLost();
bool gameWantsMouseCapture();
const char* gameDialogLine(int idx);
int  gameDialogCount();
