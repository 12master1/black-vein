// ============================================================
//  render.cpp：OpenGL 1.1 固定管线渲染
//  · 头灯 = GL 聚光灯（锥角/衰减与网页版一致）
//  · 雾 = GL_LINEAR 雾，颜色取自地表夜色
//  · 纹理 = 启动时程序化生成的 256×256 图集（8×8 张 32px 贴图，岩石族各 4 变体）
//  · 文字 = GDI 渲染到纹理并缓存（支持中文）
// ============================================================
#include "common.h"

unsigned g_atlasTex = 0;
static GLuint g_fontTex = 0;
static int    g_fontW = 0, g_fontH = 0;

static float g_proj[16], g_view[16];
static int   g_vw = 0, g_vh = 0;
static Vec3  g_eye;

// ---------------- 程序化图集 ----------------
static unsigned texRand(unsigned& s) { s = s * 1664525u + 1013904223u; return s; }

static void putPx(unsigned char* px, int S, int x, int y, int r, int g, int b) {
    if (x < 0 || y < 0 || x >= S || y >= S) return;
    unsigned char* p = px + (y * S + x) * 4;
    p[0] = (unsigned char)std::max(0, std::min(255, r));
    p[1] = (unsigned char)std::max(0, std::min(255, g));
    p[2] = (unsigned char)std::max(0, std::min(255, b));
    p[3] = 255;
}

// 岩石底：灰阶颗粒 + 暗斑
static void tileRock(unsigned char* px, int S, int tile, int lum, unsigned seed, int oreR, int oreG, int oreB, bool speckHeavy) {
    int tx = (tile & 3) * 32, ty = (tile >> 2) * 32;
    unsigned s = seed;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            int v = lum + (int)(texRand(s) % 40) - 20;
            putPx(px, S, tx + x, ty + y, v, v, v);
        }
    // 暗斑
    for (int k = 0; k < 14; k++) {
        int cx = (int)(texRand(s) % 32), cy = (int)(texRand(s) % 32);
        int rad = 2 + (int)(texRand(s) % 5);
        for (int y = -rad; y <= rad; y++)
            for (int x = -rad; x <= rad; x++) {
                if (x * x + y * y > rad * rad) continue;
                unsigned char* p = px + (((ty + cy + y + 32) % 32 + ty) * S + ((tx + cx + x + 32) % 32 + tx)) * 4;
                int d = 10 + (rad - (int)sqrtf((float)(x * x + y * y))) * 4;
                p[0] = (unsigned char)std::max(0, p[0] - d);
                p[1] = (unsigned char)std::max(0, p[1] - d);
                p[2] = (unsigned char)std::max(0, p[2] - d);
            }
    }
    // 矿点
    int nDot = speckHeavy ? 46 : 26;
    for (int k = 0; k < nDot; k++) {
        int dx = (int)(texRand(s) % 32), dy = (int)(texRand(s) % 32);
        int rad = (int)(texRand(s) % 3);
        for (int y = -rad; y <= rad; y++)
            for (int x = -rad; x <= rad; x++) {
                if (x * x + y * y > rad * rad + 1) continue;
                putPx(px, S, tx + dx + x, ty + dy + y, oreR, oreG, oreB);
            }
        // 高光
        putPx(px, S, tx + dx, ty + dy - 1, std::min(255, oreR + 80), std::min(255, oreG + 80), std::min(255, oreB + 80));
    }
    // 矿脉：几条蜿蜒亮线
    if (!speckHeavy) {
        int nv = 2 + (int)(texRand(s) % 2);
        for (int v = 0; v < nv; v++) {
            float x = (float)(texRand(s) % 32), y = (float)(texRand(s) % 32), a = (float)(texRand(s) % 628) * 0.01f;
            for (int st = 0; st < 8; st++) {
                a += ((float)(texRand(s) % 100) - 50) * 0.02f;
                x += cosf(a) * 2.2f; y += sinf(a) * 2.2f;
                putPx(px, S, tx + (int)x, ty + (int)y, oreR, oreG, oreB);
            }
        }
    }
}

static void buildAtlas() {
    const int S = ATLAS_S;
    unsigned char* px = (unsigned char*)malloc(S * S * 4);
    for (int i = 0; i < S * S; i++) { px[i*4]=0; px[i*4+1]=0; px[i*4+2]=0; px[i*4+3]=255; }

    // tile → 8×8 网格中的一格
    auto put = [&](int tile, int x, int y, int r, int g, int b) {
        putPx(px, S, (tile % ATLAS_N) * ATLAS_TP + x, (tile / ATLAS_N) * ATLAS_TP + y, r, g, b);
    };

    // ---- 岩石底 ----
    // 旧版在 32px 的 tile 里画 14 个半径 2~5 的圆形暗斑，结果整面墙都是规则的"花斑"，
    // 一眼就是程序生成的。这里改成：细颗粒 + 低频斑驳 + 两三条细裂纹。
    auto rockBase = [&](int tile, int lum, unsigned seed) {
        unsigned st = seed;
        // 低频斑驳：4×4 网格插值，避免"棋盘感"
        float grid[5][5];
        for (int gz = 0; gz < 5; gz++)
            for (int gx = 0; gx < 5; gx++)
                grid[gz][gx] = (float)(texRand(st) % 100) / 100.0f - 0.5f;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                float fx = x / 8.0f, fy = y / 8.0f;
                int ix = (int)fx, iy = (int)fy;
                float tx = fx - ix, ty = fy - iy;
                tx = tx * tx * (3 - 2 * tx); ty = ty * ty * (3 - 2 * ty);
                float a = grid[iy][ix] * (1 - tx) + grid[iy][ix + 1] * tx;
                float b = grid[iy + 1][ix] * (1 - tx) + grid[iy + 1][ix + 1] * tx;
                float mott = (a * (1 - ty) + b * ty) * 16.0f;
                int v = lum + (int)mott + (int)(texRand(st) % 13) - 6;
                put(tile, x, y, v, v, v);
            }
        // 细裂纹（压低对比度，别变成"黑色勾勾"图案）
        int nCr = 2 + (int)(texRand(st) % 2);
        for (int c = 0; c < nCr; c++) {
            float x = (float)(texRand(st) % 32), y = (float)(texRand(st) % 32);
            float ang = (float)(texRand(st) % 628) * 0.01f;
            int steps = 9 + (int)(texRand(st) % 5);
            for (int k = 0; k < steps; k++) {
                ang += ((float)(texRand(st) % 100) - 50.0f) * 0.025f;
                x += cosf(ang) * 0.95f; y += sinf(ang) * 0.95f;
                int px2 = (int)x & 31, py2 = (int)y & 31;
                int d = (k % 3 == 0) ? 16 : 10;
                put(tile, px2, py2, lum - d, lum - d, lum - d + 2);
            }
        }
    };

    // 矿簇：小的、不规则的、数量克制
    auto oreBlob = [&](int tile, unsigned& st, int R, int G, int B, int rad) {
        int dx = (int)(texRand(st) % 32), dy = (int)(texRand(st) % 32);
        for (int y = -rad; y <= rad; y++)
            for (int x = -rad; x <= rad; x++) {
                if (x * x + y * y > rad * rad) continue;
                if (rad > 0 && (texRand(st) % 10) < 3) continue;   // 打碎边缘，别成圆点
                int sh = (int)(texRand(st) % 22) - 11;
                put(tile, (dx + x) & 31, (dy + y) & 31, R + sh, G + sh, B + sh);
            }
        // 高光只有一颗，且偏暗：整片亮点的矿石看起来像 LED
        put(tile, dx, (dy - rad - 1) & 31, std::min(255, R + 45), std::min(255, G + 45), std::min(255, B + 45));
    };

    auto rock = [&](int tile, int lum, unsigned seed, int R, int G, int B, bool speck, bool ore) {
        rockBase(tile, lum, seed);
        if (!ore) return;
        unsigned st = seed * 7919u + 13u;
        if (speck) {
            int n = 16 + (int)(texRand(st) % 8);          // 煤/钻石：密而小
            for (int k = 0; k < n; k++) oreBlob(tile, st, R, G, B, (int)(texRand(st) % 2));
        } else {
            int n = 5 + (int)(texRand(st) % 3);           // 金属：少而聚
            for (int k = 0; k < n; k++) oreBlob(tile, st, R, G, B, 1 + (int)(texRand(st) % 2));
            // 一条矿脉，把散点连起来
            float x = (float)(texRand(st) % 32), y = (float)(texRand(st) % 32), a2 = (float)(texRand(st) % 628) * 0.01f;
            for (int k = 0; k < 9; k++) {
                a2 += ((float)(texRand(st) % 100) - 50.0f) * 0.03f;
                x += cosf(a2) * 1.6f; y += sinf(a2) * 1.6f;
                put(tile, (int)x & 31, (int)y & 31, R, G, B);
            }
        }
    };

    // 岩石族：每种 4 个变体（石头 + 7 种矿石），由网格阶段按坐标随机取用
    auto rockFamily = [&](int fam, int lum, unsigned seed, int R, int G, int B, bool speck, bool ore) {
        for (int v = 0; v < 4; v++)
            rock(rockTile(fam, v), lum, seed + (unsigned)v * 977u, R, G, B, speck, ore);
    };

    // 草
    {
        unsigned st = 7;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                int v = (int)(texRand(st) % 24) - 12;
                put(TILE_GRASS, x, y, 70 + v, 118 + v, 58 + v);
            }
        for (int k = 0; k < 46; k++) {
            int x = (int)(texRand(st) % 32), y = (int)(texRand(st) % 12);
            put(TILE_GRASS, x, y, 96, 150, 76);
        }
    }
    // 泥土
    {
        unsigned st = 11;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                int v = (int)(texRand(st) % 30) - 15;
                put(TILE_DIRT, x, y, 116 + v, 78 + v, 46 + v);
            }
    }
    // 石头 + 矿石
    rockFamily(0, 112, 13, 0, 0, 0, false, false);      // 石头
    rockFamily(1, 74, 101, 26, 27, 34, true,  true);    // 煤
    rockFamily(2, 96, 103, 168, 112, 62, false, true);  // 铁
    rockFamily(3, 100, 107, 212, 172, 78, false, true); // 金
    rockFamily(4, 104, 109, 92, 190, 200, true, true);  // 钻石
    rockFamily(5, 98, 113, 66, 186, 112, false, true);  // 绿宝石
    rockFamily(6, 84, 121, 58, 176, 198, false, true);  // 能量晶体
    rockFamily(7, 86, 127, 224, 86, 196, true, true);   // 源体核心
    // 岩浆
    {
        unsigned st = 17;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                float n = noise2(x * 0.22f, y * 0.22f);
                put(TILE_LAVA, x, y, (int)(196 + n * 55), (int)(58 + n * 78), (int)(18 + n * 30));
            }
        for (int k = 0; k < 36; k++) {
            int cx = (int)(texRand(st) % 32), cy = (int)(texRand(st) % 32);
            put(TILE_LAVA, cx, cy, 255, 224, 130);
            put(TILE_LAVA, (cx + 1) & 31, cy, 255, 180, 70);
        }
    }
    // 基岩
    {
        unsigned st = 19;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                int v = (int)(texRand(st) % 18);
                put(TILE_BEDROCK, x, y, 20 + v, 20 + v, 26 + v);
            }
    }
    // 实验舱壁
    {
        unsigned st = 23;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                int v = (int)(texRand(st) % 16) - 8;
                int g2 = (y % 16 == 0) ? -24 : 0;
                put(TILE_LAB, x, y, 116 + v + g2, 128 + v + g2, 146 + v + g2);
            }
    }
    // 数据终端
    {
        unsigned st = 29;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                int v = (int)(texRand(st) % 8);
                put(TILE_TERM, x, y, 10 + v, 30 + v, 42 + v);
            }
        for (int y = 2; y < 30; y += 4)
            for (int x = 2; x < 30; x++)
                if ((x + y) % 7 != 0) put(TILE_TERM, x, y, 110, 240, 255);
    }
    // 木支护
    {
        unsigned st = 31;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                int v = (int)(texRand(st) % 18) - 9;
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
}

void gfxInit() {
    printf("[GL] vendor=%s\n[GL] renderer=%s\n[GL] version=%s\n",
           (const char*)glGetString(GL_VENDOR), (const char*)glGetString(GL_RENDERER),
           (const char*)glGetString(GL_VERSION));
    fflush(stdout);
    buildAtlas();
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);            // 体素内部面已在网格阶段剔除，省掉绕序风险
    glShadeModel(GL_SMOOTH);
    glClearColor(0.015f, 0.022f, 0.035f, 1.0f);
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 9.0f);
    glFogf(GL_FOG_END, 38.0f);
    GLfloat fc[4] = { 0.045f, 0.070f, 0.105f, 1.0f };
    glFogfv(GL_FOG_COLOR, fc);
    glHint(GL_FOG_HINT, GL_NICEST);
}

// ---------------- 矩阵 ----------------
static void matIdentity(float* m) {
    for (int i = 0; i < 16; i++) m[i] = 0;
    m[0] = m[5] = m[10] = m[15] = 1;
}
static void matMul(const float* a, const float* b, float* out) {
    float t[16];
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a[k * 4 + r] * b[c * 4 + k];
            t[c * 4 + r] = s;
        }
    memcpy(out, t, sizeof(t));
}

void gfxBeginWorld(int w, int h, Vec3 camPos, float yaw, float pitch) {
    g_vw = w; g_vh = h; g_eye = camPos;
    glViewport(0, 0, w, h);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    float aspect = (float)w / (float)(h ? h : 1);
    float fov = 68.0f * PI_F / 180.0f;
    float nearZ = 0.08f, farZ = 160.0f;
    float f = 1.0f / tanf(fov * 0.5f);
    matIdentity(g_proj);
    g_proj[0] = f / aspect;
    g_proj[5] = f;
    g_proj[10] = (farZ + nearZ) / (nearZ - farZ);
    g_proj[11] = -1.0f;
    g_proj[14] = (2.0f * farZ * nearZ) / (nearZ - farZ);
    g_proj[15] = 0.0f;

    Vec3 fwd = camForward(yaw, pitch);
    Vec3 right = v3(cosf(yaw), 0, -sinf(yaw));
    Vec3 up = crossv(right, fwd);

    matIdentity(g_view);
    g_view[0] = right.x; g_view[4] = right.y; g_view[8] = right.z;
    g_view[1] = up.x;    g_view[5] = up.y;    g_view[9] = up.z;
    g_view[2] = -fwd.x;  g_view[6] = -fwd.y;  g_view[10] = -fwd.z;
    g_view[12] = -dot(right, camPos);
    g_view[13] = -dot(up, camPos);
    g_view[14] = dot(fwd, camPos);

    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(g_proj);

    // 头灯：先在单位模型矩阵（即眼空间）里设定光源，
    // 否则 GL 会用当前 modelview 再变换一次 position/direction，光锥会指偏。
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glDisable(GL_LIGHT1);
    glDisable(GL_LIGHT2);
    glDisable(GL_LIGHT3);
    glDisable(GL_LIGHT4);
    GLfloat amb[4] = { 0.085f, 0.095f, 0.115f, 1.0f };
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    GLfloat dif[4] = { 1.05f, 1.02f, 0.94f, 1.0f };
    glLightfv(GL_LIGHT0, GL_DIFFUSE, dif);
    GLfloat spec[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    glLightfv(GL_LIGHT0, GL_SPECULAR, spec);
    GLfloat pos[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    glLightfv(GL_LIGHT0, GL_POSITION, pos);
    GLfloat dir[3] = { 0.0f, 0.0f, -1.0f };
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

    // 光源配置完毕后再加载视图矩阵
    glLoadMatrixf(g_view);
}

// 世界空间点光源（营地灯 / 巷道应急灯）。
// 必须在 gfxBeginWorld 之后调用：那时 modelview 已是 g_view，
// 这里给的坐标就会被当成世界坐标直接变换到眼空间。
// slot 0/1/2 → GL_LIGHT1/2/3，最多三盏；gfxBeginWorld 每帧先把它们全关掉。
void gfxPointLight(int slot, float x, float y, float z, float r, float g, float b, float range) {
    if (slot < 0 || slot > 3) return;
    GLenum id = GL_LIGHT1 + slot;
    glEnable(id);
    GLfloat dif[4] = { r, g, b, 1.0f };
    GLfloat zero[4] = { 0, 0, 0, 1 };
    glLightfv(id, GL_DIFFUSE, dif);
    glLightfv(id, GL_AMBIENT, zero);
    glLightfv(id, GL_SPECULAR, zero);
    GLfloat pos[4] = { x, y, z, 1.0f };
    glLightfv(id, GL_POSITION, pos);
    float rng = range > 0.1f ? range : 1.0f;
    glLightf(id, GL_CONSTANT_ATTENUATION, 0.55f);
    glLightf(id, GL_LINEAR_ATTENUATION, 1.5f / rng);
    glLightf(id, GL_QUADRATIC_ATTENUATION, 1.2f / (rng * rng));
}

void gfxSetLamp(float range, float cutoffDeg) {
    glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, cutoffDeg);
    float lin = 1.0f / (range * 0.55f);
    glLightf(GL_LIGHT0, GL_LINEAR_ATTENUATION, lin * 0.35f);
    glLightf(GL_LIGHT0, GL_QUADRATIC_ATTENUATION, 0.012f);
}

void gfxDrawSky() {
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

void gfxDrawHighlight(int x, int y, int z, float a) {
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.85f, 0.95f, 1.0f, a);
    glLineWidth(1.6f);
    float e = 0.004f;
    glBegin(GL_LINES);
    for (int i = 0; i < 4; i++) {
        float x0 = x + (i & 1 ? 1 + e : -e), z0 = z + (i & 2 ? 1 + e : -e);
        glVertex3f(x0, y - e, z0); glVertex3f(x0, y + 1 + e, z0);
    }
    for (int sy = 0; sy < 2; sy++)
        for (int axis = 0; axis < 2; axis++) {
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
                float r, float g, float b, bool glow) {
    if (glow) glDisable(GL_LIGHTING);
    // 关键：关掉纹理。图集 (0,0) 处是纯黑，而这里不给 texcoord，
    // GL 会取当前 texcoord 采样到黑色 → 所有不贴图的方块都被乘成黑的。
    glDisable(GL_TEXTURE_2D);
    glColor3f(r, g, b);
    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    glBegin(GL_QUADS);
    // +X
    glNormal3f(1, 0, 0);
    glVertex3f(cx + hx, cy - hy, cz - hz); glVertex3f(cx + hx, cy - hy, cz + hz);
    glVertex3f(cx + hx, cy + hy, cz + hz); glVertex3f(cx + hx, cy + hy, cz - hz);
    // -X
    glNormal3f(-1, 0, 0);
    glVertex3f(cx - hx, cy - hy, cz + hz); glVertex3f(cx - hx, cy - hy, cz - hz);
    glVertex3f(cx - hx, cy + hy, cz - hz); glVertex3f(cx - hx, cy + hy, cz + hz);
    // +Y
    glNormal3f(0, 1, 0);
    glVertex3f(cx - hx, cy + hy, cz - hz); glVertex3f(cx + hx, cy + hy, cz - hz);
    glVertex3f(cx + hx, cy + hy, cz + hz); glVertex3f(cx - hx, cy + hy, cz + hz);
    // -Y
    glNormal3f(0, -1, 0);
    glVertex3f(cx - hx, cy - hy, cz + hz); glVertex3f(cx + hx, cy - hy, cz + hz);
    glVertex3f(cx + hx, cy - hy, cz - hz); glVertex3f(cx - hx, cy - hy, cz - hz);
    // +Z
    glNormal3f(0, 0, 1);
    glVertex3f(cx - hx, cy - hy, cz + hz); glVertex3f(cx + hx, cy - hy, cz + hz);
    glVertex3f(cx + hx, cy + hy, cz + hz); glVertex3f(cx - hx, cy + hy, cz + hz);
    // -Z
    glNormal3f(0, 0, -1);
    glVertex3f(cx + hx, cy - hy, cz - hz); glVertex3f(cx - hx, cy - hy, cz - hz);
    glVertex3f(cx - hx, cy + hy, cz - hz); glVertex3f(cx + hx, cy + hy, cz - hz);
    glEnd();
    glEnable(GL_TEXTURE_2D);
    if (glow) glEnable(GL_LIGHTING);
}

// 无灯光环境（眼空间）下的立体盒子：六个面给固定明度差，
// 否则纯平涂的盒子在画面上只剩一个剪影。
static void shadedBox(float cx, float cy, float cz, float sx, float sy, float sz,
                      float r, float g, float b) {
    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    static const float K[6] = { 0.72f, 0.72f, 1.00f, 0.42f, 0.58f, 0.58f };
    const float* n[6] = { (float[]){1,0,0}, (float[]){-1,0,0}, (float[]){0,1,0},
                          (float[]){0,-1,0}, (float[]){0,0,1}, (float[]){0,0,-1} };
    glDisable(GL_TEXTURE_2D);
    for (int f = 0; f < 6; f++) {
        glColor3f(r * K[f], g * K[f], b * K[f]);
        glNormal3f(n[f][0], n[f][1], n[f][2]);
        float x0 = cx - hx, x1 = cx + hx, y0 = cy - hy, y1 = cy + hy, z0 = cz - hz, z1 = cz + hz;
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

// ---------------- 第一人称机械臂 ----------------
// 直接在眼空间绘制（模型矩阵置为单位阵），坐标照搬网页版 rig：
// 上臂 + 关节 + 旋转钻头。
// 眼空间里没有灯光（头灯锥打不到自己身上），所以用固定明度差的平涂，
// 和网页版的低多边形质感一致。
void gfxDrawArm(float digK, float anim) {
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glRotatef(-6.0f, 0.0f, 0.0f, 1.0f);      // 整臂略向内倾，别像一根正对屏幕的管子
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);

    float by = -0.40f + sinf(anim * 1.6f) * 0.006f + digK * 0.014f;    // 呼吸 + 挖掘抖动
    float bz = -digK * 0.045f;                                         // 后坐

    shadedBox(0.34f, by, -0.62f + bz, 0.10f, 0.10f, 0.46f, 0.26f, 0.30f, 0.36f);   // 上臂
    shadedBox(0.34f, by, -0.44f + bz, 0.135f, 0.135f, 0.13f, 0.34f, 0.39f, 0.47f); // 关节

    // 钻头：两片薄刃绕视线轴旋转，代替圆锥的"转动感"
    float spin = anim * (digK > 0.05f ? 26.0f : 2.5f);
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

int gfxProject(float wx, float wy, float wz, float* sx, float* sy, float* sz) {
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

// ---------------- HUD / 文字 ----------------
struct TextTex { GLuint id; int w, h, texW, texH; };
static std::map<std::string, TextTex> g_textCache;

static void freeTextCache() {
    for (auto& kv : g_textCache) glDeleteTextures(1, &kv.second.id);
    g_textCache.clear();
}

static int utf8ToWide(const char* s, wchar_t* out, int cap) {
    return MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
}

static TextTex* getTextTex(const char* utf8, int size, bool bold) {
    char key[512];
    snprintf(key, sizeof(key), "%d|%d|%s", size, bold ? 1 : 0, utf8);
    auto it = g_textCache.find(key);
    if (it != g_textCache.end()) return &it->second;
    if (g_textCache.size() > 420) freeTextCache();

    wchar_t wtext[512];
    if (utf8ToWide(utf8, wtext, 511) <= 0) return nullptr;

    HDC screen = GetDC(NULL);
    HDC dc = CreateCompatibleDC(screen);
    ReleaseDC(NULL, screen);
    HFONT font = CreateFontW(-size, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei");
    HGDIOBJ oldFont = SelectObject(dc, font);

    SIZE sz;
    GetTextExtentPoint32W(dc, wtext, (int)wcslen(wtext), &sz);
    int w = sz.cx + 6, h = sz.cy + 6;
    if (w < 4) w = 4;
    if (h < 4) h = 4;

    BITMAPINFO bi;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;             // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    memset(bits, 0, (size_t)w * h * 4);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutW(dc, 3, 3, wtext, (int)wcslen(wtext));

    unsigned char* src = (unsigned char*)bits;
    unsigned char* rgba = (unsigned char*)malloc((size_t)w * h * 4);
    for (int i = 0; i < w * h; i++) {
        int lum = std::max(src[i * 4], std::max(src[i * 4 + 1], src[i * 4 + 2]));
        rgba[i * 4] = 255; rgba[i * 4 + 1] = 255; rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = (unsigned char)lum;
    }

    // 补成 2 的幂：GL 1.1 / 软件 OpenGL 不支持非 2 次幂纹理
    int pw = 4, ph = 4;
    while (pw < w) pw <<= 1;
    while (ph < h) ph <<= 1;
    unsigned char* pot = (unsigned char*)calloc((size_t)pw * ph * 4, 1);
    for (int y = 0; y < h; y++)
        memcpy(pot + (size_t)y * pw * 4, rgba + (size_t)y * w * 4, (size_t)w * 4);
    free(rgba);

    TextTex tt;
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

    g_textCache[key] = tt;
    return &g_textCache[key];
}

void hudBegin(int w, int h) {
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

void hudEnd() {
    glDisable(GL_BLEND);
    glEnable(GL_FOG);
    glEnable(GL_DEPTH_TEST);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}

void hudRect(float x, float y, float w, float h, float r, float g, float b, float a) {
    glDisable(GL_TEXTURE_2D);
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
    glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x, y + h);
    glEnd();
    glEnable(GL_TEXTURE_2D);
}

void hudRectOutline(float x, float y, float w, float h, float r, float g, float b, float a, float th) {
    hudRect(x, y, w, th, r, g, b, a);
    hudRect(x, y + h - th, w, th, r, g, b, a);
    hudRect(x, y, th, h, r, g, b, a);
    hudRect(x + w - th, y, th, h, r, g, b, a);
}

void hudText(float x, float y, int size, float r, float g, float b, const char* utf8, bool bold, int align) {
    TextTex* t = getTextTex(utf8, size, bold);
    if (!t) return;
    float w = (float)t->w - 6, h = (float)t->h - 6;
    float dx = x;
    if (align == 1) dx = x - w * 0.5f;
    else if (align == 2) dx = x - w;
    float uw = (float)t->w / (float)t->texW;
    float vh = (float)t->h / (float)t->texH;
    glBindTexture(GL_TEXTURE_2D, t->id);
    glColor4f(r, g, b, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(dx, y);
    glTexCoord2f(uw, 0); glVertex2f(dx + (float)t->w, y);
    glTexCoord2f(uw, vh); glVertex2f(dx + (float)t->w, y + (float)t->h);
    glTexCoord2f(0, vh); glVertex2f(dx, y + (float)t->h);
    glEnd();
}

float hudTextW(int size, const char* utf8, bool bold) {
    TextTex* t = getTextTex(utf8, size, bold);
    return t ? (float)t->w - 6 : 0.0f;
}

void hudTextCenter(float cx, float y, int size, float r, float g, float b, const char* utf8, bool bold) {
    hudText(cx, y, size, r, g, b, utf8, bold, 1);
}
