/* ============================================================
 *  render.c：OpenGL 1.1 固定管线渲染
 *  · 头灯 = GL 聚光灯（锥角/衰减与网页版一致）
 *  · 雾 = GL_LINEAR 雾，颜色取自地表夜色
 *  · 纹理 = 启动时程序化生成的 256×256 图集（8×8 张 32px 贴图，岩石族各 4 变体）
 *  · 文字 = GDI 渲染到纹理并缓存（支持中文）
 *
 *  从 C++ 迁到 C 的三处改动：
 *   1. 原来的 lambda（put / rockBase / oreBlob / rock / rockFamily）
 *      全部提升为文件级 static 函数，图集缓冲放到文件级变量里传参。
 *   2. std::map<std::string, TextTex> 换成定长数组 + 线性查找（最多 480 条）。
 *   3. hudText 的默认参数用 common.h 里的宏模拟，函数本体改名 hudTextEx。
 * ============================================================ */
#include "common.h"

unsigned g_atlasTex = 0;
static GLuint g_fontTex = 0;
static int    g_fontW = 0, g_fontH = 0;

static float g_proj[16], g_view[16];
static int   g_vw = 0, g_vh = 0;
static Vec3  g_eye;

/* ---------------- 程序化图集 ---------------- */
static unsigned texRand(unsigned* s) { *s = *s * 1664525u + 1013904223u; return *s; }

static void putPx(unsigned char* px, int S, int x, int y, int r, int g, int b)
{
    unsigned char* p;
    if (x < 0 || y < 0 || x >= S || y >= S) return;
    p = px + (y * S + x) * 4;
    p[0] = (unsigned char)CMAX(0, CMIN(255, r));
    p[1] = (unsigned char)CMAX(0, CMIN(255, g));
    p[2] = (unsigned char)CMAX(0, CMIN(255, b));
    p[3] = 255;
}

/* 图集缓冲：buildAtlas 期间有效（等价于原 lambda 捕获的 px / S） */
static unsigned char* g_atlasPx = NULL;
static int            g_atlasS = 0;

/* tile → 8×8 网格中的一格 */
static void put(int tile, int x, int y, int r, int g, int b)
{
    putPx(g_atlasPx, g_atlasS, (tile % ATLAS_N) * ATLAS_TP + x,
          (tile / ATLAS_N) * ATLAS_TP + y, r, g, b);
}

/* 岩石底：细颗粒 + 低频斑驳 + 两三条细裂纹
 * 旧版在 32px 的 tile 里画 14 个半径 2~5 的圆形暗斑，结果整面墙都是规则的"花斑"，
 * 一眼就是程序生成的。 */
static void rockBase(int tile, int lum, unsigned seed)
{
    unsigned st = seed;
    float grid[5][5];
    int gz, gx, y, x, c;

    /* 低频斑驳：4×4 网格插值，避免"棋盘感" */
    for (gz = 0; gz < 5; gz++)
        for (gx = 0; gx < 5; gx++)
            grid[gz][gx] = (float)(texRand(&st) % 100) / 100.0f - 0.5f;
    for (y = 0; y < 32; y++)
        for (x = 0; x < 32; x++) {
            float fx = (float)x / 8.0f, fy = (float)y / 8.0f;
            int ix = (int)fx, iy = (int)fy;
            float tx = fx - ix, ty = fy - iy;
            float a, b, mott;
            int v;
            tx = tx * tx * (3 - 2 * tx); ty = ty * ty * (3 - 2 * ty);
            a = grid[iy][ix] * (1 - tx) + grid[iy][ix + 1] * tx;
            b = grid[iy + 1][ix] * (1 - tx) + grid[iy + 1][ix + 1] * tx;
            mott = (a * (1 - ty) + b * ty) * 16.0f;
            v = lum + (int)mott + (int)(texRand(&st) % 13) - 6;
            put(tile, x, y, v, v, v);
        }
    /* 细裂纹（压低对比度，别变成"黑色勾勾"图案） */
    {
        int nCr = 2 + (int)(texRand(&st) % 2);
        for (c = 0; c < nCr; c++) {
            float x2 = (float)(texRand(&st) % 32), y2 = (float)(texRand(&st) % 32);
            float ang = (float)(texRand(&st) % 628) * 0.01f;
            int steps = 9 + (int)(texRand(&st) % 5);
            int k;
            for (k = 0; k < steps; k++) {
                int px2, py2, d;
                ang += ((float)(texRand(&st) % 100) - 50.0f) * 0.025f;
                x2 += cosf(ang) * 0.95f; y2 += sinf(ang) * 0.95f;
                px2 = (int)x2 & 31; py2 = (int)y2 & 31;
                d = (k % 3 == 0) ? 16 : 10;
                put(tile, px2, py2, lum - d, lum - d, lum - d + 2);
            }
        }
    }
}

/* 矿簇：小的、不规则的、数量克制 */
static void oreBlob(int tile, unsigned* st, int R, int G, int B, int rad)
{
    int dx = (int)(texRand(st) % 32), dy = (int)(texRand(st) % 32);
    int y, x;
    for (y = -rad; y <= rad; y++)
        for (x = -rad; x <= rad; x++) {
            int sh;
            if (x * x + y * y > rad * rad) continue;
            if (rad > 0 && (texRand(st) % 10) < 3) continue;   /* 打碎边缘，别成圆点 */
            sh = (int)(texRand(st) % 22) - 11;
            put(tile, (dx + x) & 31, (dy + y) & 31, R + sh, G + sh, B + sh);
        }
    /* 高光只有一颗，且偏暗：整片亮点的矿石看起来像 LED */
    put(tile, dx, (dy - rad - 1) & 31, CMIN(255, R + 45), CMIN(255, G + 45), CMIN(255, B + 45));
}

static void rock(int tile, int lum, unsigned seed, int R, int G, int B, bool speck, bool ore)
{
    unsigned st;
    rockBase(tile, lum, seed);
    if (!ore) return;
    st = seed * 7919u + 13u;
    if (speck) {
        int n = 16 + (int)(texRand(&st) % 8);          /* 煤/钻石：密而小 */
        int k;
        for (k = 0; k < n; k++) oreBlob(tile, &st, R, G, B, (int)(texRand(&st) % 2));
    } else {
        int n = 5 + (int)(texRand(&st) % 3);           /* 金属：少而聚 */
        int k;
        float x, y, a2;
        for (k = 0; k < n; k++) oreBlob(tile, &st, R, G, B, 1 + (int)(texRand(&st) % 2));
        /* 一条矿脉，把散点连起来 */
        x = (float)(texRand(&st) % 32); y = (float)(texRand(&st) % 32); a2 = (float)(texRand(&st) % 628) * 0.01f;
        for (k = 0; k < 9; k++) {
            a2 += ((float)(texRand(&st) % 100) - 50.0f) * 0.03f;
            x += cosf(a2) * 1.6f; y += sinf(a2) * 1.6f;
            put(tile, (int)x & 31, (int)y & 31, R, G, B);
        }
    }
}

/* 岩石族：每种 4 个变体（石头 + 7 种矿石），由网格阶段按坐标随机取用 */
static void rockFamily(int fam, int lum, unsigned seed, int R, int G, int B, bool speck, bool ore)
{
    int v;
    for (v = 0; v < 4; v++)
        rock(rockTile(fam, v), lum, seed + (unsigned)v * 977u, R, G, B, speck, ore);
}

static void buildAtlas(void)
{
    const int S = ATLAS_S;
    unsigned char* px = (unsigned char*)malloc((size_t)S * S * 4);
    int i;

    for (i = 0; i < S * S; i++) { px[i*4] = 0; px[i*4+1] = 0; px[i*4+2] = 0; px[i*4+3] = 255; }

    g_atlasPx = px;
    g_atlasS = S;

    /* ---- 岩石族：石头 + 7 种矿石 ---- */
    rockFamily(0, 112, 13, 0, 0, 0, false, false);      /* 石头 */
    rockFamily(1, 74, 101, 26, 27, 34, true,  true);    /* 煤 */
    rockFamily(2, 96, 103, 168, 112, 62, false, true);  /* 铁 */
    rockFamily(3, 100, 107, 212, 172, 78, false, true); /* 金 */
    rockFamily(4, 104, 109, 92, 190, 200, true, true);  /* 钻石 */
    rockFamily(5, 98, 113, 66, 186, 112, false, true);  /* 绿宝石 */
    rockFamily(6, 84, 121, 58, 176, 198, false, true);  /* 能量晶体 */
    rockFamily(7, 86, 127, 224, 86, 196, true, true);   /* 源体核心 */

    /* 草 */
    {
        unsigned st = 7;
        int y, x, k;
        for (y = 0; y < 32; y++)
            for (x = 0; x < 32; x++) {
                int v = (int)(texRand(&st) % 24) - 12;
                put(TILE_GRASS, x, y, 70 + v, 118 + v, 58 + v);
            }
        for (k = 0; k < 46; k++) {
            int gx = (int)(texRand(&st) % 32), gy = (int)(texRand(&st) % 12);
            put(TILE_GRASS, gx, gy, 96, 150, 76);
        }
    }
    /* 泥土 */
    {
        unsigned st = 11;
        int y, x;
        for (y = 0; y < 32; y++)
            for (x = 0; x < 32; x++) {
                int v = (int)(texRand(&st) % 30) - 15;
                put(TILE_DIRT, x, y, 116 + v, 78 + v, 46 + v);
            }
    }
    /* 岩浆 */
    {
        unsigned st = 17;
        int y, x, k;
        for (y = 0; y < 32; y++)
            for (x = 0; x < 32; x++) {
                float n = noise2(x * 0.22f, y * 0.22f);
                put(TILE_LAVA, x, y, (int)(196 + n * 55), (int)(58 + n * 78), (int)(18 + n * 30));
            }
        for (k = 0; k < 36; k++) {
            int cx = (int)(texRand(&st) % 32), cy = (int)(texRand(&st) % 32);
            put(TILE_LAVA, cx, cy, 255, 224, 130);
            put(TILE_LAVA, (cx + 1) & 31, cy, 255, 180, 70);
        }
    }
    /* 基岩 */
    {
        unsigned st = 19;
        int y, x;
        for (y = 0; y < 32; y++)
            for (x = 0; x < 32; x++) {
                int v = (int)(texRand(&st) % 18);
                put(TILE_BEDROCK, x, y, 20 + v, 20 + v, 26 + v);
            }
    }
    /* 实验舱壁 */
    {
        unsigned st = 23;
        int y, x;
        for (y = 0; y < 32; y++)
            for (x = 0; x < 32; x++) {
                int v = (int)(texRand(&st) % 16) - 8;
                int g2 = (y % 16 == 0) ? -24 : 0;
                put(TILE_LAB, x, y, 116 + v + g2, 128 + v + g2, 146 + v + g2);
            }
    }
    /* 数据终端 */
    {
        unsigned st = 29;
        int y, x;
        for (y = 0; y < 32; y++)
            for (x = 0; x < 32; x++) {
                int v = (int)(texRand(&st) % 8);
                put(TILE_TERM, x, y, 10 + v, 30 + v, 42 + v);
            }
        for (y = 2; y < 30; y += 4)
            for (x = 2; x < 30; x++)
                if ((x + y) % 7 != 0) put(TILE_TERM, x, y, 110, 240, 255);
    }
    /* 木支护 */
    {
        unsigned st = 31;
        int y, x;
        for (y = 0; y < 32; y++)
            for (x = 0; x < 32; x++) {
                int v = (int)(texRand(&st) % 18) - 9;
                int g2 = (y % 8 == 0) ? -20 : 0;
                put(TILE_WOOD, x, y, 158 + v + g2, 120 + v + g2, 70 + v + g2);
            }
    }

    glGenTextures(1, &g_atlasTex);
    glBindTexture(GL_TEXTURE_2D, g_atlasTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    free(px);
    g_atlasPx = NULL;
}

void gfxInit(void)
{
    printf("[GL] vendor=%s\n[GL] renderer=%s\n[GL] version=%s\n",
           (const char*)glGetString(GL_VENDOR), (const char*)glGetString(GL_RENDERER),
           (const char*)glGetString(GL_VERSION));
    fflush(stdout);
    buildAtlas();
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);            /* 体素内部面已在网格阶段剔除，省掉绕序风险 */
    glShadeModel(GL_SMOOTH);
    glClearColor(0.015f, 0.022f, 0.035f, 1.0f);
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 9.0f);
    glFogf(GL_FOG_END, 38.0f);
    {
        GLfloat fc[4] = { 0.045f, 0.070f, 0.105f, 1.0f };
        glFogfv(GL_FOG_COLOR, fc);
    }
    glHint(GL_FOG_HINT, GL_NICEST);
}

/* ---------------- 矩阵 ---------------- */
static void matIdentity(float* m)
{
    int i;
    for (i = 0; i < 16; i++) m[i] = 0;
    m[0] = m[5] = m[10] = m[15] = 1;
}
static void matMul(const float* a, const float* b, float* out)
{
    float t[16];
    int c, r, k;
    for (c = 0; c < 4; c++)
        for (r = 0; r < 4; r++) {
            float s = 0;
            for (k = 0; k < 4; k++) s += a[k * 4 + r] * b[c * 4 + k];
            t[c * 4 + r] = s;
        }
    memcpy(out, t, sizeof(t));
}

void gfxBeginWorld(int w, int h, Vec3 camPos, float yaw, float pitch)
{
    float aspect, fov, nearZ, farZ, f;
    Vec3 fwd, right, up;
    GLfloat amb[4] = { 0.085f, 0.095f, 0.115f, 1.0f };
    GLfloat dif[4] = { 1.05f, 1.02f, 0.94f, 1.0f };
    GLfloat spec[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    GLfloat pos[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    GLfloat dir[3] = { 0.0f, 0.0f, -1.0f };

    g_vw = w; g_vh = h; g_eye = camPos;
    glViewport(0, 0, w, h);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    aspect = (float)w / (float)(h ? h : 1);
    fov = 68.0f * PI_F / 180.0f;
    nearZ = 0.08f; farZ = 160.0f;
    f = 1.0f / tanf(fov * 0.5f);
    matIdentity(g_proj);
    g_proj[0] = f / aspect;
    g_proj[5] = f;
    g_proj[10] = (farZ + nearZ) / (nearZ - farZ);
    g_proj[11] = -1.0f;
    g_proj[14] = (2.0f * farZ * nearZ) / (nearZ - farZ);
    g_proj[15] = 0.0f;

    fwd = camForward(yaw, pitch);
    right = v3(cosf(yaw), 0, -sinf(yaw));
    up = crossv(right, fwd);

    matIdentity(g_view);
    g_view[0] = right.x; g_view[4] = right.y; g_view[8] = right.z;
    g_view[1] = up.x;    g_view[5] = up.y;    g_view[9] = up.z;
    g_view[2] = -fwd.x;  g_view[6] = -fwd.y;  g_view[10] = -fwd.z;
    g_view[12] = -dot(right, camPos);
    g_view[13] = -dot(up, camPos);
    g_view[14] = dot(fwd, camPos);

    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(g_proj);

    /* 头灯：先在单位模型矩阵（即眼空间）里设定光源，
     * 否则 GL 会用当前 modelview 再变换一次 position/direction，光锥会指偏。 */
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glDisable(GL_LIGHT1);
    glDisable(GL_LIGHT2);
    glDisable(GL_LIGHT3);
    glDisable(GL_LIGHT4);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, dif);
    glLightfv(GL_LIGHT0, GL_SPECULAR, spec);
    glLightfv(GL_LIGHT0, GL_POSITION, pos);
    glLightfv(GL_LIGHT0, GL_SPOT_DIRECTION, dir);
    glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, 33.0f);
    glLightf(GL_LIGHT0, GL_SPOT_EXPONENT, 4.0f);
    glLightf(GL_LIGHT0, GL_CONSTANT_ATTENUATION, 0.55f);
    glLightf(GL_LIGHT0, GL_LINEAR_ATTENUATION, 0.060f);
    glLightf(GL_LIGHT0, GL_QUADRATIC_ATTENUATION, 0.0055f);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, 0);
    glDisable(GL_BLEND);

    /* 光源配置完毕后再加载视图矩阵 */
    glLoadMatrixf(g_view);
}

/* 世界空间点光源（营地灯 / 巷道应急灯）。
 * 必须在 gfxBeginWorld 之后调用：那时 modelview 已是 g_view，
 * 这里给的坐标就会被当成世界坐标直接变换到眼空间。
 * slot 0/1/2/3 → GL_LIGHT1/2/3/4；gfxBeginWorld 每帧先把它们全关掉。 */
void gfxPointLight(int slot, float x, float y, float z, float r, float g, float b, float range)
{
    GLenum id;
    GLfloat dif[4], zero[4] = { 0, 0, 0, 1 }, pos[4];
    float rng;
    if (slot < 0 || slot > 3) return;
    id = GL_LIGHT1 + slot;
    glEnable(id);
    dif[0] = r; dif[1] = g; dif[2] = b; dif[3] = 1.0f;
    glLightfv(id, GL_DIFFUSE, dif);
    glLightfv(id, GL_AMBIENT, zero);
    glLightfv(id, GL_SPECULAR, zero);
    pos[0] = x; pos[1] = y; pos[2] = z; pos[3] = 1.0f;
    glLightfv(id, GL_POSITION, pos);
    rng = range > 0.1f ? range : 1.0f;
    glLightf(id, GL_CONSTANT_ATTENUATION, 0.55f);
    glLightf(id, GL_LINEAR_ATTENUATION, 1.5f / rng);
    glLightf(id, GL_QUADRATIC_ATTENUATION, 1.2f / (rng * rng));
}

void gfxSetLamp(float range, float cutoffDeg)
{
    float lin = 1.0f / (range * 0.55f);
    glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, cutoffDeg);
    glLightf(GL_LIGHT0, GL_LINEAR_ATTENUATION, lin * 0.35f);
    glLightf(GL_LIGHT0, GL_QUADRATIC_ATTENUATION, 0.012f);
}

void gfxDrawSky(void)
{
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, 1, 0, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    glColor3f(0.016f, 0.027f, 0.059f); glVertex2f(0, 1);
    glColor3f(0.016f, 0.027f, 0.059f); glVertex2f(1, 1);
    glColor3f(0.043f, 0.090f, 0.153f); glVertex2f(1, 0.55f);
    glColor3f(0.043f, 0.090f, 0.153f); glVertex2f(0, 0.55f);
    glColor3f(0.043f, 0.090f, 0.153f); glVertex2f(0, 0.55f);
    glColor3f(0.043f, 0.090f, 0.153f); glVertex2f(1, 0.55f);
    glColor3f(0.125f, 0.216f, 0.298f); glVertex2f(1, 0.18f);
    glColor3f(0.125f, 0.216f, 0.298f); glVertex2f(0, 0.18f);
    glColor3f(0.125f, 0.216f, 0.298f); glVertex2f(0, 0.18f);
    glColor3f(0.125f, 0.216f, 0.298f); glVertex2f(1, 0.18f);
    glColor3f(0.290f, 0.290f, 0.200f); glVertex2f(1, 0.0f);
    glColor3f(0.290f, 0.290f, 0.200f); glVertex2f(0, 0.0f);
    glEnd();
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_FOG);
    glEnable(GL_LIGHTING);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}

void gfxDrawHighlight(int x, int y, int z, float a)
{
    float e = 0.004f;
    int i, sy, axis;
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.85f, 0.95f, 1.0f, a);
    glLineWidth(1.6f);
    glBegin(GL_LINES);
    for (i = 0; i < 4; i++) {
        float x0 = x + ((i & 1) ? 1 + e : -e), z0 = z + ((i & 2) ? 1 + e : -e);
        glVertex3f(x0, y - e, z0); glVertex3f(x0, y + 1 + e, z0);
    }
    for (sy = 0; sy < 2; sy++)
        for (axis = 0; axis < 2; axis++) {
            float yy = y + (sy ? 1 + e : -e);
            if (axis == 0) {
                glVertex3f(x - e, yy, z - e); glVertex3f(x + 1 + e, yy, z - e);
                glVertex3f(x - e, yy, z + 1 + e); glVertex3f(x + 1 + e, yy, z + 1 + e);
            } else {
                glVertex3f(x - e, yy, z - e); glVertex3f(x - e, yy, z + 1 + e);
                glVertex3f(x + 1 + e, yy, z - e); glVertex3f(x + 1 + e, yy, z + 1 + e);
            }
        }
    glEnd();
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_LIGHTING);
}

void gfxDrawBox(float cx, float cy, float cz, float sx, float sy, float sz,
                float r, float g, float b, bool glow)
{
    float hx, hy, hz;
    if (glow) glDisable(GL_LIGHTING);
    /* 关键：关掉纹理。图集 (0,0) 处是纯黑，而这里不给 texcoord，
     * GL 会取当前 texcoord 采样到黑色 → 所有不贴图的方块都被乘成黑的。 */
    glDisable(GL_TEXTURE_2D);
    glColor3f(r, g, b);
    hx = sx * 0.5f; hy = sy * 0.5f; hz = sz * 0.5f;
    glBegin(GL_QUADS);
    /* +X */
    glNormal3f(1, 0, 0);
    glVertex3f(cx + hx, cy - hy, cz - hz); glVertex3f(cx + hx, cy - hy, cz + hz);
    glVertex3f(cx + hx, cy + hy, cz + hz); glVertex3f(cx + hx, cy + hy, cz - hz);
    /* -X */
    glNormal3f(-1, 0, 0);
    glVertex3f(cx - hx, cy - hy, cz + hz); glVertex3f(cx - hx, cy - hy, cz - hz);
    glVertex3f(cx - hx, cy + hy, cz - hz); glVertex3f(cx - hx, cy + hy, cz + hz);
    /* +Y */
    glNormal3f(0, 1, 0);
    glVertex3f(cx - hx, cy + hy, cz - hz); glVertex3f(cx + hx, cy + hy, cz - hz);
    glVertex3f(cx + hx, cy + hy, cz + hz); glVertex3f(cx - hx, cy + hy, cz + hz);
    /* -Y */
    glNormal3f(0, -1, 0);
    glVertex3f(cx - hx, cy - hy, cz + hz); glVertex3f(cx + hx, cy - hy, cz + hz);
    glVertex3f(cx + hx, cy - hy, cz - hz); glVertex3f(cx - hx, cy - hy, cz - hz);
    /* +Z */
    glNormal3f(0, 0, 1);
    glVertex3f(cx - hx, cy - hy, cz + hz); glVertex3f(cx + hx, cy - hy, cz + hz);
    glVertex3f(cx + hx, cy + hy, cz + hz); glVertex3f(cx - hx, cy + hy, cz + hz);
    /* -Z */
    glNormal3f(0, 0, -1);
    glVertex3f(cx + hx, cy - hy, cz - hz); glVertex3f(cx - hx, cy - hy, cz - hz);
    glVertex3f(cx - hx, cy + hy, cz - hz); glVertex3f(cx + hx, cy + hy, cz - hz);
    glEnd();
    glEnable(GL_TEXTURE_2D);
    if (glow) glEnable(GL_LIGHTING);
}

/* 无灯光环境（眼空间）下的立体盒子：六个面给固定明度差，
 * 否则纯平涂的盒子在画面上只剩一个剪影。 */
static void shadedBox(float cx, float cy, float cz, float sx, float sy, float sz,
                      float r, float g, float b)
{
    static const float K[6] = { 0.72f, 0.72f, 1.00f, 0.42f, 0.58f, 0.58f };
    static const float N[6][3] = { {1,0,0}, {-1,0,0}, {0,1,0},
                                   {0,-1,0}, {0,0,1}, {0,0,-1} };
    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    float x0 = cx - hx, x1 = cx + hx, y0 = cy - hy, y1 = cy + hy, z0 = cz - hz, z1 = cz + hz;
    int f;
    glDisable(GL_TEXTURE_2D);
    for (f = 0; f < 6; f++) {
        glColor3f(r * K[f], g * K[f], b * K[f]);
        glNormal3f(N[f][0], N[f][1], N[f][2]);
        glBegin(GL_QUADS);
        switch (f) {
            case 0: glVertex3f(x1,y0,z0); glVertex3f(x1,y0,z1); glVertex3f(x1,y1,z1); glVertex3f(x1,y1,z0); break;
            case 1: glVertex3f(x0,y0,z1); glVertex3f(x0,y0,z0); glVertex3f(x0,y1,z0); glVertex3f(x0,y1,z1); break;
            case 2: glVertex3f(x0,y1,z0); glVertex3f(x1,y1,z0); glVertex3f(x1,y1,z1); glVertex3f(x0,y1,z1); break;
            case 3: glVertex3f(x0,y0,z1); glVertex3f(x1,y0,z1); glVertex3f(x1,y0,z0); glVertex3f(x0,y0,z0); break;
            case 4: glVertex3f(x0,y0,z1); glVertex3f(x1,y0,z1); glVertex3f(x1,y1,z1); glVertex3f(x0,y1,z1); break;
            default:glVertex3f(x1,y0,z0); glVertex3f(x0,y0,z0); glVertex3f(x0,y1,z0); glVertex3f(x1,y1,z0); break;
        }
        glEnd();
    }
    glEnable(GL_TEXTURE_2D);
}

/* ---------------- 第一人称机械臂 ---------------- */
void gfxDrawArm(float digK, float anim)
{
    float by, bz, spin;
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glRotatef(-6.0f, 0.0f, 0.0f, 1.0f);      /* 整臂略向内倾，别像一根正对屏幕的管子 */
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);

    by = -0.40f + sinf(anim * 1.6f) * 0.006f + digK * 0.014f;    /* 呼吸 + 挖掘抖动 */
    bz = -digK * 0.045f;                                         /* 后坐 */

    shadedBox(0.34f, by, -0.62f + bz, 0.10f, 0.10f, 0.46f, 0.26f, 0.30f, 0.36f);   /* 上臂 */
    shadedBox(0.34f, by, -0.44f + bz, 0.135f, 0.135f, 0.13f, 0.34f, 0.39f, 0.47f); /* 关节 */

    /* 钻头：两片薄刃绕视线轴旋转，代替圆锥的"转动感" */
    spin = anim * (digK > 0.05f ? 26.0f : 2.5f);
    glPushMatrix();
    glTranslatef(0.34f, by, -0.86f + bz);
    glRotatef(spin * 57.29578f, 0.0f, 0.0f, 1.0f);
    shadedBox(0, 0, 0, 0.10f, 0.020f, 0.22f, 0.66f, 0.56f, 0.33f);
    glRotatef(90.0f, 0.0f, 0.0f, 1.0f);
    shadedBox(0, 0, 0, 0.10f, 0.020f, 0.22f, 0.55f, 0.46f, 0.27f);
    glPopMatrix();

    glEnable(GL_FOG);
    glEnable(GL_LIGHTING);
    glPopMatrix();
}

int gfxProject(float wx, float wy, float wz, float* sx, float* sy, float* sz)
{
    const float* mv = g_view;
    float x = mv[0] * wx + mv[4] * wy + mv[8] * wz + mv[12];
    float y = mv[1] * wx + mv[5] * wy + mv[9] * wz + mv[13];
    float z = mv[2] * wx + mv[6] * wy + mv[10] * wz + mv[14];
    float cx = g_proj[0] * x + g_proj[4] * y + g_proj[8] * z + g_proj[12];
    float cy = g_proj[1] * x + g_proj[5] * y + g_proj[9] * z + g_proj[13];
    float cz = g_proj[2] * x + g_proj[6] * y + g_proj[10] * z + g_proj[14];
    float cw = g_proj[3] * x + g_proj[7] * y + g_proj[11] * z + g_proj[15];
    if (cw < 0.001f) return 0;
    *sx = (cx / cw * 0.5f + 0.5f) * g_vw;
    *sy = (1.0f - (cy / cw * 0.5f + 0.5f)) * g_vh;
    *sz = cz / cw;
    return 1;
}

/* ---------------- HUD / 文字 ---------------- */
typedef struct { GLuint id; int w, h, texW, texH; } TextTex;
typedef struct { char key[512]; TextTex tex; } TextEntry;

/* 原来是 std::map<std::string, TextTex>；C 里用定长数组 + 线性查找。
 * HUD 每帧大约 40 次查表，480 条以内线性扫描完全够用（亚毫秒级）。 */
static TextEntry g_textCache[MAX_TEXT_TEX];
static int       g_textCacheN = 0;

static void freeTextCache(void)
{
    int i;
    for (i = 0; i < g_textCacheN; i++) glDeleteTextures(1, &g_textCache[i].tex.id);
    g_textCacheN = 0;
}

static int utf8ToWide(const char* s, wchar_t* out, int cap)
{
    return MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
}

static TextTex* getTextTex(const char* utf8, int size, int bold)
{
    char key[512];
    int i;
    wchar_t wtext[512];
    HDC screen, dc;
    HFONT font;
    HGDIOBJ oldFont, oldBmp;
    SIZE sz;
    BITMAPINFO bi;
    void* bits = NULL;
    HBITMAP bmp;
    unsigned char *src, *rgba, *pot;
    int w, h, pw, ph, y;
    TextTex tt;

    snprintf(key, sizeof(key), "%d|%d|%s", size, bold ? 1 : 0, utf8);
    for (i = 0; i < g_textCacheN; i++)
        if (strcmp(g_textCache[i].key, key) == 0) return &g_textCache[i].tex;
    if (g_textCacheN > 420) freeTextCache();
    if (g_textCacheN >= MAX_TEXT_TEX) return NULL;

    if (utf8ToWide(utf8, wtext, 511) <= 0) return NULL;

    screen = GetDC(NULL);
    dc = CreateCompatibleDC(screen);
    ReleaseDC(NULL, screen);
    font = CreateFontW(-size, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
    oldFont = SelectObject(dc, font);

    GetTextExtentPoint32W(dc, wtext, (int)wcslen(wtext), &sz);
    w = sz.cx + 6; h = sz.cy + 6;
    if (w < 4) w = 4;
    if (h < 4) h = 4;

    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;             /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    oldBmp = SelectObject(dc, bmp);
    memset(bits, 0, (size_t)w * h * 4);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutW(dc, 3, 3, wtext, (int)wcslen(wtext));

    src = (unsigned char*)bits;
    rgba = (unsigned char*)malloc((size_t)w * h * 4);
    for (i = 0; i < w * h; i++) {
        int lum = src[i * 4];
        if (src[i * 4 + 1] > lum) lum = src[i * 4 + 1];
        if (src[i * 4 + 2] > lum) lum = src[i * 4 + 2];
        rgba[i * 4] = 255; rgba[i * 4 + 1] = 255; rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = (unsigned char)lum;
    }

    /* 补成 2 的幂：GL 1.1 / 软件 OpenGL 不支持非 2 次幂纹理 */
    pw = 4; ph = 4;
    while (pw < w) pw <<= 1;
    while (ph < h) ph <<= 1;
    pot = (unsigned char*)calloc((size_t)pw * ph * 4, 1);
    for (y = 0; y < h; y++)
        memcpy(pot + (size_t)y * pw * 4, rgba + (size_t)y * w * 4, (size_t)w * 4);
    free(rgba);

    tt.w = w; tt.h = h; tt.texW = pw; tt.texH = ph;
    glGenTextures(1, &tt.id);
    glBindTexture(GL_TEXTURE_2D, tt.id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pw, ph, 0, GL_RGBA, GL_UNSIGNED_BYTE, pot);
    free(pot);

    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    SelectObject(dc, oldFont);
    DeleteObject(font);
    DeleteDC(dc);

    strncpy(g_textCache[g_textCacheN].key, key, sizeof(g_textCache[0].key) - 1);
    g_textCache[g_textCacheN].key[sizeof(g_textCache[0].key) - 1] = 0;
    g_textCache[g_textCacheN].tex = tt;
    g_textCacheN++;
    return &g_textCache[g_textCacheN - 1].tex;
}

void hudBegin(int w, int h)
{
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, w, h, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void hudEnd(void)
{
    glDisable(GL_BLEND);
    glEnable(GL_FOG);
    glEnable(GL_DEPTH_TEST);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}

void hudRect(float x, float y, float w, float h, float r, float g, float b, float a)
{
    glDisable(GL_TEXTURE_2D);
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
    glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x, y + h);
    glEnd();
    glEnable(GL_TEXTURE_2D);
}

void hudRectOutline(float x, float y, float w, float h, float r, float g, float b, float a, float th)
{
    hudRect(x, y, w, th, r, g, b, a);
    hudRect(x, y + h - th, w, th, r, g, b, a);
    hudRect(x, y, th, h, r, g, b, a);
    hudRect(x + w - th, y, th, h, r, g, b, a);
}

void hudTextEx(float x, float y, int size, float r, float g, float b,
               const char* utf8, int bold, int align)
{
    TextTex* t = getTextTex(utf8, size, bold);
    float w, h, dx, uw, vh;
    if (!t) return;
    w = (float)t->w - 6; h = (float)t->h - 6;
    dx = x;
    if (align == 1) dx = x - w * 0.5f;
    else if (align == 2) dx = x - w;
    uw = (float)t->w / (float)t->texW;
    vh = (float)t->h / (float)t->texH;
    glBindTexture(GL_TEXTURE_2D, t->id);
    glColor4f(r, g, b, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(dx, y);
    glTexCoord2f(uw, 0); glVertex2f(dx + (float)t->w, y);
    glTexCoord2f(uw, vh); glVertex2f(dx + (float)t->w, y + (float)t->h);
    glTexCoord2f(0, vh); glVertex2f(dx, y + (float)t->h);
    glEnd();
}

float hudTextWEx(int size, const char* utf8, int bold)
{
    TextTex* t = getTextTex(utf8, size, bold);
    return t ? (float)t->w - 6 : 0.0f;
}

void hudTextCenterEx(float cx, float y, int size, float r, float g, float b,
                     const char* utf8, int bold)
{
    hudTextEx(cx, y, size, r, g, b, utf8, bold, 1);
}
