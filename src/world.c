/* ============================================================
 *  world.c：方块表 / 噪声 / 世界生成 / 体素射线
 * ============================================================ */
#include "common.h"

unsigned char g_world[WX * WY * WZ];
short         g_surface[WX * WZ];
int           g_campY = 47;
int           g_entrX = 17, g_entrY = 32, g_entrZ = 2, g_entrTopY = 39;
int           g_labY = 30;
unsigned      g_seed = 12345;

/* ---------------- 方块表 ---------------- */
static const unsigned BASE_COL[NTYPES] = {
    0x000000, 0x4e7a3d, 0x79512f, 0x7d8794, 0x2c2d34, 0xc07a2b,
    0xf2c14e, 0x57e0e6, 0x33d97a, 0xff5a1f, 0x202028, 0x36e3ff,
    0xff46e0, 0x7d8a99, 0x6ef0ff, 0xa07a48
};
static const float HARD[NTYPES] = {
    9e9f, 0.40f, 0.40f, 0.80f, 1.00f, 1.40f, 1.80f, 2.40f, 2.60f,
    9e9f, 9e9f, 0.50f, 3.00f, 2.20f, 0.70f, 0.50f
};
static const int VAL[NTYPES] = {
    0, 1, 1, 2, 5, 12, 30, 80, 110, 0, 0, 0, 500, 0, 0, 0
};
static const char* LABELS[NTYPES] = {
    "空气", "草", "泥土", "石头", "煤炭", "铁", "金", "钻石", "绿宝石",
    "岩浆", "基岩", "能量晶体", "源体核心", "实验舱壁", "数据终端", "木支护"
};

unsigned baseColor(int t) { return (t >= 0 && t < NTYPES) ? BASE_COL[t] : 0; }
float hardnessOf(int t) { return (t >= 0 && t < NTYPES) ? HARD[t] : 9e9f; }
int   valueOf(int t) { return (t >= 0 && t < NTYPES) ? VAL[t] : 0; }
const char* blockLabel(int t) { return (t >= 0 && t < NTYPES) ? LABELS[t] : "?"; }
bool  breakable(int t) { return t != AIR && t != BEDROCK && t != LAVA; }
bool  isOre(int t) { return t == COAL || t == IRON || t == GOLD || t == DIAMOND || t == EMERALD || t == ENERGY || t == CORE; }
bool  isGlow(int t) { return t == LAVA || t == TERM || isOre(t); }

unsigned char blockAt(int x, int y, int z)
{
    if (!inWorld(x, y, z)) return y < 0 ? BEDROCK : AIR;
    return g_world[widx(x, y, z)];
}
bool solidAt(int x, int y, int z)
{
    unsigned char t = blockAt(x, y, z);
    return t != AIR && t != LAVA;
}

/* ---------------- 随机 / 噪声 ---------------- */
static unsigned g_rngState = 1;
static inline unsigned rngNext(void)
{
    g_rngState = g_rngState * 1664525u + 1013904223u;
    return g_rngState;
}
static inline float rnd01(void) { return (float)(rngNext() >> 8) / 16777216.0f; }

static inline unsigned hashU(unsigned x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float hash2f(int i, int j)
{
    unsigned h = hashU((unsigned)i * 374761393u + (unsigned)j * 668265263u + g_seed * 1442695041u);
    return (float)(h & 0xffffff) / 16777216.0f;
}
static inline float hash3f(int i, int j, int k)
{
    unsigned h = hashU((unsigned)i * 374761393u + (unsigned)j * 668265263u + (unsigned)k * 1274126177u + g_seed * 2654435761u);
    return (float)(h & 0xffffff) / 16777216.0f;
}
static inline float smooth5(float t) { return t * t * (3.0f - 2.0f * t); }

static float vnoise2(float x, float z)
{
    int xi = (int)floorf(x), zi = (int)floorf(z);
    float xf = x - xi, zf = z - zi;
    float v00 = hash2f(xi, zi), v10 = hash2f(xi + 1, zi);
    float v01 = hash2f(xi, zi + 1), v11 = hash2f(xi + 1, zi + 1);
    float u = smooth5(xf), w = smooth5(zf);
    return (v00 * (1 - u) + v10 * u) * (1 - w) + (v01 * (1 - u) + v11 * u) * w;
}
static float vnoise3(float x, float y, float z)
{
    int xi = (int)floorf(x), yi = (int)floorf(y), zi = (int)floorf(z);
    float xf = x - xi, yf = y - yi, zf = z - zi;
    float u = smooth5(xf), v = smooth5(yf), w = smooth5(zf);
    float x00 = hash3f(xi, yi, zi) * (1 - u) + hash3f(xi + 1, yi, zi) * u;
    float x10 = hash3f(xi, yi, zi + 1) * (1 - u) + hash3f(xi + 1, yi, zi + 1) * u;
    float x01 = hash3f(xi, yi + 1, zi) * (1 - u) + hash3f(xi + 1, yi + 1, zi) * u;
    float x11 = hash3f(xi, yi + 1, zi + 1) * (1 - u) + hash3f(xi + 1, yi + 1, zi + 1) * u;
    float y0 = x00 * (1 - v) + x01 * v;
    float y1 = x10 * (1 - v) + x11 * v;
    return y0 * (1 - w) + y1 * w;
}
static float fbm2(float x, float z)
{
    float s = 0, a = 0.5f, f = 1;
    int o;
    for (o = 0; o < 4; o++) { s += a * vnoise2(x * f, z * f); f *= 2; a *= 0.5f; }
    return s;
}
static float fbm3(float x, float y, float z)
{
    float s = 0, a = 0.5f, f = 1;
    int o;
    for (o = 0; o < 4; o++) { s += a * vnoise3(x * f, y * f, z * f); f *= 2; a *= 0.5f; }
    return s;
}

/* 供贴图生成使用 */
float noise2(float x, float z) { return vnoise2(x, z); }

/* ---------------- 世界生成 ---------------- */
static void buildLab(int surfY)
{
    int cx = WX / 2, cz = WZ / 2;
    int y0, y1, y, z, x;
    g_labY = surfY - 18;
    if (g_labY < 10) g_labY = 10;
    y0 = g_labY - 3; y1 = g_labY + 3;
    for (y = y0; y <= y1; y++)
        for (z = cz - 4; z <= cz + 4; z++)
            for (x = cx - 4; x <= cx + 4; x++) {
                bool shell;
                if (!inWorld(x, y, z)) continue;
                shell = (x == cx - 4 || x == cx + 4 || z == cz - 4 || z == cz + 4 || y == y0 || y == y1);
                g_world[widx(x, y, z)] = shell ? LAB : AIR;
            }
    /* 内部：数据终端 + 支撑柱 */
    g_world[widx(cx, g_labY, cz - 3)] = TERM;
    g_world[widx(cx - 3, g_labY - 2, cz + 3)] = TERM;
    for (y = y0 + 1; y < y1; y++) {
        if (inWorld(cx + 2, y, cz + 2)) g_world[widx(cx + 2, y, cz + 2)] = LAB;
        if (inWorld(cx - 2, y, cz - 2)) g_world[widx(cx - 2, y, cz - 2)] = LAB;
    }
    /* 实验室顶板开一个 3×3 口，玩家从上面挖/掉下来就能进入 */
    for (z = cz - 1; z <= cz + 1; z++)
        for (x = cx - 1; x <= cx + 1; x++)
            if (inWorld(x, y1, z)) g_world[widx(x, y1, z)] = AIR;
}

/* ---- carveEntrance 用的小工具（原来用 C++ lambda，这里改成普通函数） ---- */
static bool bv_inB(int x, int y, int z)
{
    return x > 0 && x < WX - 1 && z > 0 && z < WZ - 1 && y > 1 && y < WY - 2;
}
static void bv_setA(int x, int y, int z)
{
    if (bv_inB(x, y, z)) g_world[widx(x, y, z)] = AIR;
}
static void bv_setT(int x, int y, int z, int t)
{
    if (bv_inB(x, y, z)) g_world[widx(x, y, z)] = (unsigned char)t;
}
static bool bv_solid(int x, int y, int z)
{
    return bv_inB(x, y, z) && g_world[widx(x, y, z)] != AIR;
}

/* 固定井口：从广场切一道台阶直下检修巷（对齐网页版 v11）
 * 设计目的：井口是地图上唯一显眼的人造入口，顺着台阶走下去就是矿洞第一层。
 * 台阶敞开朝天，从广场一眼就能看出"这里能下去"——之前做成竖直天井，
 * 站在井边往下看只有一片黑，玩家根本不知道自己该往哪走。 */
static void carveEntrance(void)
{
    int cx = WX / 2, cz = WZ / 2;
    int day = g_campY;
    int x0 = cx - 1, x1 = cx + 1;
    int zStart = cz - 3;      /* 沟口（广场北缘） */
    int steps = 7;            /* 7 级台阶 → 地下 7 格 */
    int i, x, y, z;
    int bottomZ, ft, hz0, hz1, k;
    const int termX[4] = { -3, -2, 2, 3 };
    int sxArr[2];

    /* 1) 敞开的天沟台阶：每前进 1 格下降 1 格 */
    for (i = 0; i < steps; i++) {
        z = zStart - i;
        ft = day - 1 - i;                       /* 该级台阶的站立面 */
        for (x = x0; x <= x1; x++) {
            for (y = ft; y <= day + 9; y++) bv_setA(x, y, z);
            bv_setT(x, ft - 1, z, WOOD);        /* 台阶面铺木板：一眼看出是人造楼梯 */
            for (y = ft - 4; y < ft - 1; y++) {
                int t = g_world[widx(x, y, z)];
                if (t == AIR || t == LAVA) bv_setT(x, y, z, STONE);
            }
        }
        /* 两侧留岩壁：不要挖宽，否则整片广场会被削掉 */
    }

    bottomZ = zStart - (steps - 1);
    ft = day - steps;                           /* 巷道 / 小厅的站立面 */

    /* 2) 检修巷：3 格宽、3 格高的有顶巷道，顶板补实防止漏天 */
    for (z = bottomZ - 1; z >= bottomZ - 2; z--)
        for (x = x0; x <= x1; x++)
            for (y = ft; y <= ft + 2; y++) bv_setA(x, y, z);
    for (z = bottomZ - 1; z >= bottomZ - 2; z--)
        for (x = x0 - 1; x <= x1 + 1; x++)
            if (!bv_solid(x, ft + 3, z)) bv_setT(x, ft + 3, z, STONE);
    /* 巷道口朝天开一个缺口：否则从广场往下看，正对的是巷道顶板上方 4 格厚的土层，
     * 整面墙被头灯照亮，观感就是"井口被砌死了"。开了口才看得出"下面是条巷子"。 */
    for (z = bottomZ - 1; z >= bottomZ - 2; z--)
        for (y = ft + 3; y <= day; y++)
            for (x = x0; x <= x1; x++) bv_setA(x, y, z);
    for (z = bottomZ - 2; z <= bottomZ - 1; z++)
        for (x = x0; x <= x1; x++) bv_setT(x, ft - 1, z, WOOD);
    /* 原来写的是 for (int sx : { x0 - 1, x1 + 1 })，C 里展开成数组 */
    sxArr[0] = x0 - 1; sxArr[1] = x1 + 1;
    for (k = 0; k < 2; k++)
        for (z = bottomZ - 2; z <= bottomZ - 1; z++)
            for (y = ft; y <= ft + 2; y++) bv_setT(sxArr[k], y, z, WOOD);

    /* 3) 集散厅：后墙做成发光的检修闸门，否则走到底正对一堵黑岩壁 */
    hz0 = 2; hz1 = 5;
    for (z = hz0; z <= hz1; z++)
        for (x = cx - 3; x <= cx + 3; x++)
            for (y = ft; y <= ft + 3; y++) bv_setA(x, y, z);
    for (z = hz0; z <= hz1; z++)
        for (x = cx - 3; x <= cx + 3; x++) {
            if (!bv_solid(x, ft - 1, z)) bv_setT(x, ft - 1, z, WOOD);
            if (!bv_solid(x, ft + 4, z)) bv_setT(x, ft + 4, z, STONE);
        }
    for (z = hz1 + 1; z <= bottomZ - 1; z++)
        for (x = cx - 4; x <= cx + 4; x++)
            if (!bv_solid(x, ft + 3, z)) bv_setT(x, ft + 3, z, STONE);

    for (x = cx - 4; x <= cx + 4; x++)
        for (y = ft - 1; y <= ft + 4; y++)
            if (g_world[widx(x, y, hz0 - 1)] == AIR) bv_setT(x, y, hz0 - 1, STONE);
    for (x = cx - 3; x <= cx + 3; x++)
        for (y = ft; y <= ft + 3; y++) bv_setT(x, y, hz0 - 1, LAB);

    for (k = 0; k < 4; k++) {
        bv_setT(cx + termX[k], ft + 1, hz0 - 1, TERM);
        bv_setT(cx + termX[k], ft + 2, hz0 - 1, TERM);
    }

    /* 厅中央的控制台：给空房间一个视觉焦点 */
    bv_setT(cx - 3, ft, hz0 + 1, WOOD);
    bv_setT(cx - 3, ft + 1, hz0 + 1, WOOD);
    bv_setT(cx - 2, ft, hz0 + 1, WOOD);
    bv_setT(cx + 3, ft, hz0 + 2, WOOD);

    /* 复检巷道净空：石笋 / 找平可能在这儿塞一格石头，卡住玩家 */
    for (z = bottomZ - 1; z >= bottomZ - 2; z--)
        for (x = x0; x <= x1; x++)
            for (y = ft; y <= ft + 2; y++) bv_setA(x, y, z);

    /* 4) 壁上嵌矿：站在厅里就能看见矿脉在墙上 */
    for (z = hz0; z <= hz1; z++)
        for (y = ft; y <= ft + 3; y++) {
            bv_setT(cx - 4, y, z, COAL);
            bv_setT(cx + 4, y, z, IRON);
        }
    bv_setT(cx - 1, ft - 1, hz0, ENERGY);
    bv_setT(cx, ft - 1, hz0, ENERGY);
    bv_setT(cx + 1, ft - 1, hz0, ENERGY);
    bv_setT(cx - 2, ft - 1, hz0 + 1, COAL);
    bv_setT(cx + 2, ft - 1, hz0 + 1, COAL);
    bv_setT(cx, ft - 1, hz1, IRON);

    g_entrX = cx; g_entrY = ft; g_entrZ = hz0;      /* 厅中心（应急灯 / 目标点） */
    g_entrTopY = day;
}

static void buildCoreChamber(void)
{
    int cx = WX / 2, cz = WZ / 2;
    int cy = 6;
    int x, y, z;
    for (y = cy - 3; y <= cy + 4; y++)
        for (z = cz - 3; z <= cz + 3; z++)
            for (x = cx - 3; x <= cx + 3; x++) {
                bool shell;
                if (!inWorld(x, y, z)) continue;
                shell = (x == cx - 3 || x == cx + 3 || z == cz - 3 || z == cz + 3 || y == cy - 3 || y == cy + 4);
                g_world[widx(x, y, z)] = shell ? BEDROCK : AIR;
            }
    g_world[widx(cx, cy, cz)] = CORE;
    /* 腔顶竖井：一直通到能挖到的深度 */
    for (y = cy + 4; y < cy + 16; y++)
        for (z = cz - 1; z <= cz + 1; z++)
            for (x = cx - 1; x <= cx + 1; x++)
                if (inWorld(x, y, z) && g_world[widx(x, y, z)] != BEDROCK)
                    g_world[widx(x, y, z)] = AIR;
}

void worldGenerate(unsigned seed)
{
    float ccx, ccz;
    int x, y, z;

    g_seed = seed ? seed : 12345;
    g_rngState = g_seed;
    memset(g_world, AIR, sizeof(g_world));

    ccx = (float)(WX - 1) * 0.5f;
    ccz = (float)(WZ - 1) * 0.5f;

    /* 1) 地表高度：fbm + 台地量化 + 中央盆地 */
    for (z = 0; z < WZ; z++)
        for (x = 0; x < WX; x++) {
            float h = (float)(WY - 15)
                + (fbm2(x * 0.045f, z * 0.045f) - 0.5f) * 17.0f
                + (fbm2(x * 0.115f + 10, z * 0.115f + 10) - 0.5f) * 7.0f;
            float terr = floorf(h / 2.8f + 0.5f) * 2.8f;
            float dc, dh;
            int hi;
            h = h * 0.52f + terr * 0.48f;
            dh = (float)((x - ccx) * (x - ccx) + (z - ccz) * (z - ccz));
            dc = sqrtf(dh) / (WX * 0.5f);
            if (dc > 1) dc = 1;
            h -= (1 - dc) * (1 - dc) * 3.2f;
            hi = (int)floorf(h + 0.5f);
            if (hi < WY - 30) hi = WY - 30;
            if (hi > WY - 6) hi = WY - 6;
            g_surface[z * WX + x] = (short)hi;
        }

    /* 2) 井口广场：中心半径 8.5 削平 */
    {
        int cxI = WX / 2, czI = WZ / 2;
        g_campY = g_surface[czI * WX + cxI];
        for (z = czI - 9; z <= czI + 9; z++)
            for (x = cxI - 9; x <= cxI + 9; x++) {
                float d, ramp;
                if (x < 1 || x >= WX - 1 || z < 1 || z >= WZ - 1) continue;
                d = sqrtf((float)((x - cxI) * (x - cxI) + (z - czI) * (z - czI)));
                if (d > 8.5f) continue;
                ramp = (d - 7.0f) * 1.4f;
                if (ramp < 0) ramp = 0;
                g_surface[z * WX + x] = (short)(g_campY + (int)(ramp + 0.5f));
            }
    }

    /* 3) 基础地层 */
    for (z = 0; z < WZ; z++)
        for (x = 0; x < WX; x++) {
            int sy = g_surface[z * WX + x];
            for (y = 0; y < WY; y++) {
                unsigned char t = AIR;
                if (y < sy) {
                    if (x == 0 || x == WX - 1 || z == 0 || z == WZ - 1) t = BEDROCK;
                    else if (y <= 1) t = BEDROCK;
                    else if (y == sy - 1) t = GRASS;
                    else if (y >= sy - 4) t = DIRT;
                    else t = STONE;
                }
                g_world[widx(x, y, z)] = t;
            }
        }

    /* 4) 隧道洞穴：两个 3D 噪声等值面相交 */
    for (z = 1; z < WZ - 1; z++)
        for (x = 1; x < WX - 1; x++)
            for (y = 3; y < WY - 10; y++) {
                int i = widx(x, y, z);
                float a, b, deep, w;
                if (g_world[i] != STONE) continue;
                a = fbm3(x * 0.052f, y * 0.080f, z * 0.052f);
                b = fbm3(x * 0.052f + 37.1f, y * 0.080f + 11.3f, z * 0.052f + 61.7f);
                deep = (float)(WY - 10 - y) / 30.0f;
                if (deep > 1) deep = 1;
                w = 0.024f + 0.030f * deep;
                if (fabsf(a - 0.5f) < w && fabsf(b - 0.5f) < w) { g_world[i] = AIR; continue; }
                if (fbm3(x * 0.040f + 90.3f, y * 0.052f + 90.3f, z * 0.040f + 90.3f) > 0.735f) g_world[i] = AIR;
            }

    /* 5) 洞穴装饰：石笋 / 钟乳石 */
    {
        int dcx = WX / 2, dcz = WZ / 2;
        for (z = 2; z < WZ - 2; z++)
            for (x = 2; x < WX - 2; x++)
                for (y = 4; y < WY - 12; y++) {
                    float dd;
                    int space;
                    unsigned char below, above;
                    if (g_world[widx(x, y, z)] != AIR) continue;
                    dd = sqrtf((float)((x - dcx) * (x - dcx) + (z - dcz) * (z - dcz)));
                    if (dd < 9.6f && y > g_campY - 4) continue;
                    space = 0;
                    while (space < 6 && y + space < WY - 2 && g_world[widx(x, y + space, z)] == AIR) space++;
                    below = (y > 0) ? g_world[widx(x, y - 1, z)] : BEDROCK;
                    if (space >= 4 && below != AIR && below != LAVA && below != BEDROCK) {
                        float h = hash3f(x * 3 + 11, y, z * 5 + 3);
                        if (h < 0.075f) {
                            int hh = 1 + ((int)(h * 100)) % 2;
                            int k;
                            for (k = 0; k < hh && k < space - 1; k++) g_world[widx(x, y + k, z)] = STONE;
                        }
                    }
                    if (y + 1 < WY) {
                        above = g_world[widx(x, y + 1, z)];
                        if (above != AIR && above != BEDROCK) {
                            float h2 = hash3f(x * 7 + 41, y, z * 3 + 91);
                            if (h2 < 0.05f && y > 6 && g_world[widx(x, y - 1, z)] == AIR)
                                g_world[widx(x, y, z)] = STONE;
                        }
                    }
                }
    }

    /* 6) 矿脉：管状延伸 */
    {
        typedef struct { int t, n; float yMin, yMax, lenA, lenB, rad; } Vein;
        static const Vein veins[6] = {
            { COAL,    10, 0.16f, 0.62f, 18, 36, 1.55f },
            { IRON,     8, 0.11f, 0.55f, 16, 32, 1.45f },
            { GOLD,     5, 0.06f, 0.40f, 13, 26, 1.25f },
            { DIAMOND,  4, 0.035f,0.22f, 11, 22, 1.15f },
            { EMERALD,  3, 0.03f, 0.18f, 10, 20, 1.05f },
            { ENERGY,   5, 0.02f, 0.32f,  9, 18, 1.05f }
        };
        int vi;
        for (vi = 0; vi < 6; vi++) {
            const Vein* d = &veins[vi];
            int k;
            for (k = 0; k < d->n; k++) {
                float x = 3 + rnd01() * (WX - 6);
                float z = 3 + rnd01() * (WZ - 6);
                float y = (float)WY * (d->yMin + rnd01() * (d->yMax - d->yMin));
                int sy = g_surface[(int)z * WX + (int)x];
                float dx, dy, dz, nl, lenL;
                int s;
                if (y > sy - 7) y = (float)(sy - 7);
                dx = rnd01() - 0.5f; dy = (rnd01() - 0.5f) * 0.45f; dz = rnd01() - 0.5f;
                nl = sqrtf(dx * dx + dy * dy + dz * dz); if (nl < 1e-5f) nl = 1;
                dx /= nl; dy /= nl; dz /= nl;
                lenL = d->lenA + rnd01() * (d->lenB - d->lenA);
                for (s = 0; s < (int)lenL; s++) {
                    float r = d->rad * (0.72f + rnd01() * 0.55f);
                    float R2 = r * r;
                    int rr = (int)ceilf(r);
                    int bx = (int)floorf(x + 0.5f), by = (int)floorf(y + 0.5f), bz = (int)floorf(z + 0.5f);
                    int ox, oy, oz;
                    for (oy = -rr; oy <= rr; oy++)
                        for (oz = -rr; oz <= rr; oz++)
                            for (ox = -rr; ox <= rr; ox++) {
                                float dd = (float)(ox * ox + oy * oy + oz * oz);
                                int X, Y, Z, idx;
                                if (dd > R2) continue;
                                X = bx + ox; Y = by + oy; Z = bz + oz;
                                if (X < 1 || X >= WX - 1 || Z < 1 || Z >= WZ - 1 || Y < 3 || Y >= WY - 2) continue;
                                idx = widx(X, Y, Z);
                                if (g_world[idx] != STONE) continue;
                                if (rnd01() < 0.20f * (1 - dd / R2)) continue;
                                g_world[idx] = (unsigned char)d->t;
                            }
                    x += dx; y += dy; z += dz;
                    dx += (rnd01() - 0.5f) * 0.30f;
                    dy += (rnd01() - 0.5f) * 0.22f;
                    dz += (rnd01() - 0.5f) * 0.30f;
                    nl = sqrtf(dx * dx + dy * dy + dz * dz); if (nl < 1e-5f) nl = 1;
                    dx = dx / nl * 0.92f; dy = dy / nl * 0.62f; dz = dz / nl * 0.92f;
                    if (y < 6) dy = fabsf(dy);
                    if (y > WY - 14) dy = -fabsf(dy);
                }
            }
        }
    }

    /* 7) 晶洞 */
    {
        typedef struct { int t, n; float rA, rB; } Geode;
        static const Geode geo[6] = {
            { ENERGY, 8, 2.0f, 3.2f }, { DIAMOND, 4, 1.8f, 2.7f }, { EMERALD, 3, 1.8f, 2.7f },
            { GOLD, 4, 2.0f, 3.0f }, { IRON, 5, 2.0f, 3.2f }, { COAL, 4, 2.2f, 3.4f }
        };
        int gi;
        for (gi = 0; gi < 6; gi++) {
            int k;
            for (k = 0; k < geo[gi].n; k++) {
                float r = geo[gi].rA + rnd01() * (geo[gi].rB - geo[gi].rA);
                int gx = (int)(4 + rnd01() * (WX - 8) + 0.5f);
                int gz = (int)(4 + rnd01() * (WZ - 8) + 0.5f);
                int gy = (int)(5 + rnd01() * (WY - 24) + 0.5f);
                int ri, ox, oy, oz;
                if (gy > g_surface[gz * WX + gx] - 9) continue;
                ri = (int)ceilf(r);
                for (oy = -ri; oy <= ri; oy++)
                    for (oz = -ri; oz <= ri; oz++)
                        for (ox = -ri; ox <= ri; ox++) {
                            float d = sqrtf((float)(ox * ox + oy * oy + oz * oz));
                            int X, Y, Z, idx;
                            if (d > r) continue;
                            X = gx + ox; Y = gy + oy; Z = gz + oz;
                            if (X < 1 || X >= WX - 1 || Z < 1 || Z >= WZ - 1 || Y < 3 || Y >= WY - 2) continue;
                            idx = widx(X, Y, Z);
                            if (g_world[idx] != STONE) continue;
                            g_world[idx] = (d < r * 0.52f) ? AIR : (unsigned char)geo[gi].t;
                        }
            }
        }
    }

    /* 8) 深层岩浆 */
    for (z = 1; z < WZ - 1; z++)
        for (x = 1; x < WX - 1; x++)
            for (y = 3; y < 11; y++) {
                int i = widx(x, y, z);
                unsigned char below;
                if (g_world[i] != AIR) continue;
                below = g_world[widx(x, y - 1, z)];
                if (below == AIR) continue;
                if (below == LAVA) { g_world[i] = LAVA; continue; }
                if (y <= 6 && fbm3(x * 0.085f, y * 0.22f, z * 0.085f) > 0.60f) g_world[i] = LAVA;
            }

    /* 9) 中央竖井不吃岩浆 */
    {
        int cx0 = WX / 2, cz0 = WZ / 2;
        for (y = 2; y < g_surface[cz0 * WX + cx0]; y++)
            for (z = cz0 - 1; z <= cz0 + 1; z++)
                for (x = cx0 - 1; x <= cx0 + 1; x++)
                    if (inWorld(x, y, z) && g_world[widx(x, y, z)] == LAVA)
                        g_world[widx(x, y, z)] = STONE;
    }

    buildLab(g_surface[(WZ / 2) * WX + WX / 2]);
    carveEntrance();
    buildCoreChamber();
}

/* ---------------- 体素射线（DDA） ---------------- */
bool raycastVoxel(Vec3 o, Vec3 d, float maxDist, int* hx, int* hy, int* hz, bool hitLava)
{
    int x = (int)floorf(o.x), y = (int)floorf(o.y), z = (int)floorf(o.z);
    int stepX = d.x > 0 ? 1 : -1, stepY = d.y > 0 ? 1 : -1, stepZ = d.z > 0 ? 1 : -1;
    float tMaxX = (d.x == 0) ? 1e30f : ((d.x > 0 ? (x + 1 - o.x) : (o.x - x)) / fabsf(d.x));
    float tMaxY = (d.y == 0) ? 1e30f : ((d.y > 0 ? (y + 1 - o.y) : (o.y - y)) / fabsf(d.y));
    float tMaxZ = (d.z == 0) ? 1e30f : ((d.z > 0 ? (z + 1 - o.z) : (o.z - z)) / fabsf(d.z));
    float tDeltaX = (d.x == 0) ? 1e30f : fabsf(1.0f / d.x);
    float tDeltaY = (d.y == 0) ? 1e30f : fabsf(1.0f / d.y);
    float tDeltaZ = (d.z == 0) ? 1e30f : fabsf(1.0f / d.z);
    float t = 0;
    int guard;
    for (guard = 0; guard < 512; guard++) {
        unsigned char b = blockAt(x, y, z);
        bool solid = (b != AIR) && (hitLava || b != LAVA);
        if (solid) { *hx = x; *hy = y; *hz = z; return true; }
        if (tMaxX < tMaxY && tMaxX < tMaxZ) { x += stepX; t = tMaxX; tMaxX += tDeltaX; }
        else if (tMaxY < tMaxZ) { y += stepY; t = tMaxY; tMaxY += tDeltaY; }
        else { z += stepZ; t = tMaxZ; tMaxZ += tDeltaZ; }
        if (t > maxDist) break;
    }
    return false;
}
