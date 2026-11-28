/* ============================================================
 *  mesh.c：区块网格（逐面剔除 + 顶点 AO），只重建脏区块
 *  —— 对应网页版 v11 的"局部网格刷新"，避免每挖一块就重建整个世界
 *
 *  C 语言没有 std::vector，这里用一个很小的动态数组（data/count/cap）
 *  替代，接口仍是 push / clear / reserve。
 * ============================================================ */
#include "common.h"

extern unsigned g_atlasTex;

#define CH 8                                   /* 区块边长（x/z） */
#define NCX ((WX + CH - 1) / CH)               /* 5 */
#define NCZ ((WZ + CH - 1) / CH)               /* 5 */
#define NCHUNK (NCX * NCZ)

typedef struct {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
    float r, g, b;
} Vtx;

/* ---------- 极简动态数组 ---------- */
typedef struct {
    Vtx* data;
    int  count;
    int  cap;
} VtxVec;

static void vecClear(VtxVec* v) { v->count = 0; }

static void vecReserve(VtxVec* v, int n)
{
    if (v->cap < n) {
        Vtx* p = (Vtx*)realloc(v->data, (size_t)n * sizeof(Vtx));
        if (!p) { fprintf(stderr, "out of memory\n"); exit(1); }
        v->data = p;
        v->cap = n;
    }
}

static Vtx* vecPush(VtxVec* v)
{
    if (v->count >= v->cap) {
        int nc = v->cap ? v->cap * 2 : 2048;
        Vtx* p = (Vtx*)realloc(v->data, (size_t)nc * sizeof(Vtx));
        if (!p) { fprintf(stderr, "out of memory\n"); exit(1); }
        v->data = p;
        v->cap = nc;
    }
    return &v->data[v->count++];
}

typedef struct {
    VtxVec lit;
    VtxVec glow;
    bool   dirty;
} Chunk;

static Chunk g_chunks[NCHUNK];
int g_meshQuads = 0;

/* 面定义：法线 + 原点角 + 两个切向 */
typedef struct {
    int nx, ny, nz;
    int ox, oy, oz;
    int t1x, t1y, t1z;
    int t2x, t2y, t2z;
} FaceDef;

static const FaceDef FACES[6] = {
    {  1, 0, 0,   1,0,0,   0,0,1,   0,1,0 },
    { -1, 0, 0,   0,0,1,   0,0,-1,  0,1,0 },
    {  0, 1, 0,   0,1,0,   1,0,0,   0,0,1 },
    {  0,-1, 0,   0,0,1,   1,0,0,   0,0,-1 },
    {  0, 0, 1,   1,0,1,  -1,0,0,   0,1,0 },
    {  0, 0,-1,   0,0,0,   1,0,0,   0,1,0 }
};

static inline bool transp(int t) { return t == AIR || t == LAVA; }

/* 整数哈希：同一个方块坐标恒定，但相邻方块各不相同 */
static inline unsigned hash3(int x, int y, int z, unsigned salt)
{
    unsigned h = (unsigned)x * 73856093u ^ (unsigned)y * 19349663u ^ (unsigned)z * 83492791u ^ salt * 2654435761u;
    h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
    return h;
}

static inline int variantOf(int x, int y, int z) { return (int)(hash3(x, y, z, 11u) & 3u); }

/* 方块 → 岩石族编号（0 石头 / 1 煤 / 2 铁 / 3 金 / 4 钻石 / 5 绿宝石 / 6 能量 / 7 核心） */
static inline int familyOf(int t)
{
    switch (t) {
        case COAL: return 1;   case IRON: return 2;   case GOLD: return 3;
        case DIAMOND: return 4;case EMERALD: return 5;case ENERGY: return 6;
        case CORE: return 7;
        default: return 0;
    }
}

/* 方块 → 图集 tile；岩石族按坐标在 4 个变体里挑一个，避免整面墙同花纹 */
static inline int tileOf(int t, int x, int y, int z)
{
    switch (t) {
        case GRASS: return TILE_GRASS;
        case DIRT:  return TILE_DIRT;
        case LAVA:  return TILE_LAVA;
        case BEDROCK: return TILE_BEDROCK;
        case LAB:   return TILE_LAB;
        case TERM:  return TILE_TERM;
        case WOOD:  return TILE_WOOD;
        default:    return rockTile(familyOf(t), variantOf(x, y, z));
    }
}

/* 自发光方块的固定亮度（不参与灯光，只做一次暗化，避免全屏过曝） */
static inline float glowBright(int t)
{
    switch (t) {
        case LAVA: return 1.00f;
        case TERM: return 0.85f;
        case CORE: return 1.00f;
        case ENERGY: return 0.62f;
        case DIAMOND: return 0.55f;
        case EMERALD: return 0.52f;
        case GOLD: return 0.50f;
        case IRON: return 0.44f;
        case COAL: return 0.38f;
        default: return 0.5f;
    }
}

static const float AO_LUT[4] = { 0.42f, 0.60f, 0.79f, 1.00f };

static inline int aoFor(int x, int y, int z, const FaceDef* f, int a, int b)
{
    int nx = x + f->nx, ny = y + f->ny, nz = z + f->nz;
    int s1x = nx + f->t1x * (a ? 1 : -1), s1y = ny + f->t1y * (a ? 1 : -1), s1z = nz + f->t1z * (a ? 1 : -1);
    int s2x = nx + f->t2x * (b ? 1 : -1), s2y = ny + f->t2y * (b ? 1 : -1), s2z = nz + f->t2z * (b ? 1 : -1);
    int ccx = s1x + f->t2x * (b ? 1 : -1), ccy = s1y + f->t2y * (b ? 1 : -1), ccz = s1z + f->t2z * (b ? 1 : -1);
    int s1 = solidAt(s1x, s1y, s1z) ? 1 : 0;
    int s2 = solidAt(s2x, s2y, s2z) ? 1 : 0;
    int cr = solidAt(ccx, ccy, ccz) ? 1 : 0;
    if (s1 && s2) return 0;
    return 3 - (s1 + s2 + cr);
}

/* a,b ∈ [0,1] 是面内参数；rot 低 2 位旋转 90°×n，第 3 位镜像。
 * 图集是 8×8 格，每格向内缩 1 像素，避免 GL_LINEAR 采到隔壁格的颜色（会出现暖色接缝）。 */
static inline void atlasUV(int tile, float a, float b, int rot, float* u, float* v)
{
    float ta = a, tb = b;
    const float cell = 1.0f / (float)ATLAS_N;
    const float eps  = 1.0f / (float)ATLAS_S;
    int tx, ty;

    if (rot & 4) ta = 1.0f - ta;
    switch (rot & 3) {
        case 1: { float n = 1.0f - tb; tb = ta; ta = n; break; }
        case 2: ta = 1.0f - ta; tb = 1.0f - tb; break;
        case 3: { float n = tb; tb = 1.0f - ta; ta = n; break; }
        default: break;
    }
    tx = tile % ATLAS_N; ty = tile / ATLAS_N;
    *u = (float)tx * cell + eps + ta * (cell - eps * 2.0f);
    *v = (float)ty * cell + eps + (1.0f - tb) * (cell - eps * 2.0f);
}

static void emitQuad(VtxVec* out, int x, int y, int z, const FaceDef* f,
                     int tile, float bright, bool ao, int rot)
{
    static const int CA[4] = { 0, 1, 1, 0 };
    static const int CB[4] = { 0, 0, 1, 1 };
    float nx = (float)f->nx, ny = (float)f->ny, nz = (float)f->nz;
    int k;
    for (k = 0; k < 4; k++) {
        int a = CA[k], b = CB[k];
        Vtx* v = vecPush(out);
        v->x = (float)(x + f->ox + f->t1x * a + f->t2x * b);
        v->y = (float)(y + f->oy + f->t1y * a + f->t2y * b);
        v->z = (float)(z + f->oz + f->t1z * a + f->t2z * b);
        v->nx = nx; v->ny = ny; v->nz = nz;
        atlasUV(tile, (float)a, (float)b, rot, &v->u, &v->v);
        v->r = v->g = v->b = ao ? (AO_LUT[aoFor(x, y, z, f, a, b)] * bright) : bright;
    }
}

static void buildChunk(int ci)
{
    Chunk* c = &g_chunks[ci];
    int cx, cz, x0, x1, z0, z1, x, y, z;
    vecClear(&c->lit);
    vecClear(&c->glow);
    vecReserve(&c->lit, 6000);
    vecReserve(&c->glow, 1200);

    cx = ci % NCX; cz = ci / NCX;
    x0 = cx * CH; x1 = CMIN(x0 + CH, WX);
    z0 = cz * CH; z1 = CMIN(z0 + CH, WZ);

    for (z = z0; z < z1; z++)
        for (x = x0; x < x1; x++)
            for (y = 0; y < WY; y++) {
                int t = g_world[widx(x, y, z)];
                bool glow;
                VtxVec* arr;
                int tile, fi;
                float bright;
                if (t == AIR) continue;
                glow = isGlow(t);
                arr = glow ? &c->glow : &c->lit;
                tile = tileOf(t, x, y, z);
                bright = glow ? glowBright(t) : 1.0f;
                for (fi = 0; fi < 6; fi++) {
                    const FaceDef* f = &FACES[fi];
                    int tx = x + f->nx, ty = y + f->ny, tz = z + f->nz;
                    int nt = blockAt(tx, ty, tz);
                    int rot;
                    if (!transp(nt)) continue;              /* 被挡住的内部面不生成 */
                    if (glow && nt == LAVA && t == LAVA) continue;
                    /* 每个面独立旋转/镜像，同一变体贴图也不会看出重复 */
                    rot = (int)(hash3(x, y, z, 101u + (unsigned)fi) & 7u);
                    emitQuad(arr, x, y, z, f, tile, bright, !glow, rot);
                }
            }
    c->dirty = false;
}

void meshInit(void)
{
    int i;
    for (i = 0; i < NCHUNK; i++) g_chunks[i].dirty = true;
}

void meshRebuildAll(void)
{
    int i;
    for (i = 0; i < NCHUNK; i++) buildChunk(i);
}

void meshTouch(int x, int y, int z)
{
    int dz, dx;
    for (dz = -1; dz <= 1; dz++)
        for (dx = -1; dx <= 1; dx++) {
            int cx = (x + dx) / CH, cz = (z + dz) / CH;
            if (x + dx < 0 || x + dx >= WX || z + dz < 0 || z + dz >= WZ) continue;
            if (cx < 0 || cx >= NCX || cz < 0 || cz >= NCZ) continue;
            g_chunks[cz * NCX + cx].dirty = true;
        }
}

void meshFlush(void)
{
    int i;
    for (i = 0; i < NCHUNK; i++)
        if (g_chunks[i].dirty) buildChunk(i);
}

static void drawArrays(bool glowPass)
{
    int i;
    g_meshQuads = 0;
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);

    glBindTexture(GL_TEXTURE_2D, g_atlasTex);
    for (i = 0; i < NCHUNK; i++) {
        Chunk* c = &g_chunks[i];
        const VtxVec* a = glowPass ? &c->glow : &c->lit;
        const Vtx* p;
        if (a->count <= 0) continue;
        p = a->data;
        glVertexPointer(3, GL_FLOAT, sizeof(Vtx), &p[0].x);
        glNormalPointer(GL_FLOAT, sizeof(Vtx), &p[0].nx);
        glTexCoordPointer(2, GL_FLOAT, sizeof(Vtx), &p[0].u);
        glColorPointer(3, GL_FLOAT, sizeof(Vtx), &p[0].r);
        glDrawArrays(GL_QUADS, 0, (GLsizei)a->count);
        g_meshQuads += a->count / 4;
    }

    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

void meshDrawLit(void) { drawArrays(false); }
void meshDrawGlow(void) { drawArrays(true); }

void meshShutdown(void)
{
    int i;
    for (i = 0; i < NCHUNK; i++) {
        free(g_chunks[i].lit.data);
        free(g_chunks[i].glow.data);
        g_chunks[i].lit.data = NULL; g_chunks[i].lit.count = g_chunks[i].lit.cap = 0;
        g_chunks[i].glow.data = NULL; g_chunks[i].glow.count = g_chunks[i].glow.cap = 0;
    }
}
