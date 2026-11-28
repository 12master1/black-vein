/* ============================================================
 *  main.c：Win32 窗口 + OpenGL 上下文 + 主循环
 * ============================================================ */
#include "common.h"

static HWND   g_hwnd = NULL;
static HDC    g_hdc = NULL;
static HGLRC  g_hrc = NULL;
static bool   g_captured = false;
static POINT  g_center = { 0, 0 };

static LARGE_INTEGER g_freq, g_prev;

static void enableGL(HWND hwnd)
{
    PIXELFORMATDESCRIPTOR pfd;
    int pf;
    g_hdc = GetDC(hwnd);
    memset(&pfd, 0, sizeof(pfd));
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.iLayerType = PFD_MAIN_PLANE;
    pf = ChoosePixelFormat(g_hdc, &pfd);
    SetPixelFormat(g_hdc, pf, &pfd);
    g_hrc = wglCreateContext(g_hdc);
    wglMakeCurrent(g_hdc, g_hrc);
}

static void updateCapture(void)
{
    bool want = gameWantsMouseCapture();
    if (want == g_captured) return;
    g_captured = want;
    if (want) {
        RECT r;
        POINT c;
        ShowCursor(FALSE);
        GetClientRect(g_hwnd, &r);
        c.x = (r.right - r.left) / 2;
        c.y = (r.bottom - r.top) / 2;
        ClientToScreen(g_hwnd, &c);
        g_center = c;
        SetCursorPos(c.x, c.y);
    } else {
        ShowCursor(TRUE);
    }
}

static void pollMouse(void)
{
    POINT p;
    int dx, dy;
    if (!g_captured) return;
    if (!GetCursorPos(&p)) return;
    dx = p.x - g_center.x;
    dy = p.y - g_center.y;
    if (dx || dy) {
        inputMouseMove((float)dx, (float)dy);
        SetCursorPos(g_center.x, g_center.y);
    }
}

static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_SIZE:
            g_winW = LOWORD(lp);
            g_winH = HIWORD(lp);
            return 0;
        case WM_KEYDOWN:
            if ((lp & (1 << 30)) == 0) inputKey((int)wp, true);
            return 0;
        case WM_KEYUP:
            inputKey((int)wp, false);
            return 0;
        case WM_LBUTTONDOWN:
            SetFocus(hwnd);
            inputMouseDown(0, true);
            if (g_state == 0) inputKey(VK_RETURN, true);
            return 0;
        case WM_LBUTTONUP:
            inputMouseDown(0, false);
            return 0;
        case WM_KILLFOCUS:
            inputFocusLost();
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && g_captured) { SetCursor(NULL); return TRUE; }
            break;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

static void writeBMP(const char* path, int w, int h)
{
    unsigned char* px = (unsigned char*)malloc((size_t)w * h * 3);
    int rowSize, dataSize, fileSize, offset, hs, y, x;
    unsigned char header[54];
    FILE* f;
    unsigned char* row;

    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px);
    rowSize = (w * 3 + 3) & ~3;
    dataSize = rowSize * h;
    memset(header, 0, sizeof(header));
    header[0] = 'B'; header[1] = 'M';
    fileSize = 54 + dataSize;
    memcpy(header + 2, &fileSize, 4);
    offset = 54;
    memcpy(header + 10, &offset, 4);
    hs = 40;
    memcpy(header + 14, &hs, 4);
    memcpy(header + 18, &w, 4);
    memcpy(header + 22, &h, 4);
    {
        short planes = 1, bpp = 24;
        memcpy(header + 26, &planes, 2);
        memcpy(header + 28, &bpp, 2);
    }
    memcpy(header + 34, &dataSize, 4);
    f = fopen(path, "wb");
    if (!f) { free(px); return; }
    fwrite(header, 1, 54, f);
    row = (unsigned char*)malloc((size_t)rowSize);
    for (y = 0; y < h; y++) {
        memset(row, 0, (size_t)rowSize);
        for (x = 0; x < w; x++) {
            unsigned char* s = px + ((size_t)y * w + x) * 3;
            row[x * 3 + 0] = s[2];
            row[x * 3 + 1] = s[1];
            row[x * 3 + 2] = s[0];
        }
        fwrite(row, 1, (size_t)rowSize, f);
    }
    free(row);
    fclose(f);
    free(px);
}

int main(int argc, char** argv)
{
    HINSTANCE inst;
    const char* shotPath = NULL;
    int shotFrame = 150;
    bool autoplay = false;
    bool probe = false;
    float warpY = 0.0f;
    float warpX = 0.0f, warpZ = 0.0f;
    bool doWarp3 = false;
    float lookYaw = 0.0f, lookPitch = 0.0f;
    bool doLook = false;
    int  carveBox[6] = { 0, 0, 0, 0, 0, 0 };
    bool doCarve = false;
    float enemyDist = -1.0f;
    int  enemyKind = 0;
    int  i;
    WNDCLASSA wc;
    RECT r;
    bool running;
    int frame;

    SetProcessDPIAware();
    inst = GetModuleHandle(NULL);

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--warp") && i + 1 < argc) warpY = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--warp3") && i + 3 < argc) {
            warpX = (float)atof(argv[++i]); warpY = (float)atof(argv[++i]); warpZ = (float)atof(argv[++i]);
            doWarp3 = true;
        }
        else if (!strcmp(argv[i], "--yaw") && i + 1 < argc) { lookYaw = (float)atof(argv[++i]); doLook = true; }
        else if (!strcmp(argv[i], "--pitch") && i + 1 < argc) { lookPitch = (float)atof(argv[++i]); doLook = true; }
        else if (!strcmp(argv[i], "--probe")) probe = true;
        else if (!strcmp(argv[i], "--carve") && i + 6 < argc) {
            int k;
            for (k = 0; k < 6; k++) carveBox[k] = atoi(argv[++i]);
            doCarve = true;
        }
        else if (!strcmp(argv[i], "--putenemy") && i + 2 < argc) {
            enemyKind = atoi(argv[++i]); enemyDist = (float)atof(argv[++i]);
        }
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc) shotPath = argv[++i];
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) shotFrame = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--autoplay")) autoplay = true;
    }

    g_shotMode = (shotPath != NULL);

    memset(&wc, 0, sizeof(wc));
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "BlackVeinC";
    RegisterClassA(&wc);

    g_winW = 1280;
    g_winH = 720;
    r.left = 0; r.top = 0; r.right = g_winW; r.bottom = g_winH;
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    g_hwnd = CreateWindowExA(0, "BlackVeinC", "黑脉 · 感染区 BLACK VEIN — C",
                             WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                             r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    enableGL(g_hwnd);
    ShowWindow(g_hwnd, SW_SHOW);
    SetForegroundWindow(g_hwnd);
    SetFocus(g_hwnd);

    gfxInit();
    gameInit();

    if (probe) {
        /* 出生点地形体检：直接打印地表高度场与前方视线上的第一块实体 */
        int px = (int)floorf(G.pos.x), pz = (int)floorf(G.pos.z);
        Vec3 d;
        int hx, hy, hz;
        printf("[PROBE] campY=%d labY=%d\n", g_campY, g_labY);
        printf("[PROBE] player=(%.2f, %.2f, %.2f) yaw=%.2f pitch=%.2f\n",
               G.pos.x, G.pos.y, G.pos.z, G.yaw, G.pitch);
        printf("[PROBE] surface heights (rows=z %d..%d, cols=x %d..%d)\n",
               pz - 6, pz + 6, px - 6, px + 6);
        {
            int z, x;
            for (z = pz - 6; z <= pz + 6; z++) {
                printf("[PROBE] z=%2d |", z);
                for (x = px - 6; x <= px + 6; x++) {
                    if (!inWorld(x, 0, z)) { printf("   -  "); continue; }
                    printf(" %3d%s", g_surface[z * WX + x], (x == px && z == pz) ? "*" : " ");
                }
                printf("\n");
            }
        }
        printf("[PROBE] column at player (bottom->top): ");
        {
            int y;
            for (y = g_campY - 2; y <= g_campY + 4; y++)
                printf("%d ", (int)blockAt(px, y, pz));
            printf("\n");
        }
        printf("[PROBE] stair profile x=17, y from %d down to %d\n", g_campY + 2, g_campY - 9);
        printf("[PROBE]        ");
        {
            int y;
            for (y = g_campY + 2; y >= g_campY - 9; y--) printf("%2d ", y);
            printf("\n");
        }
        {
            int x, z, y;
            for (x = 15; x <= 19; x++) {
                printf("[PROBE] --- x=%d ---\n", x);
                for (z = WZ / 2 - 5; z <= WZ / 2 - 1; z++) {
                    printf("[PROBE] z=%2d : ", z);
                    for (y = g_campY + 4; y >= g_campY - 9; y--) printf("%2d ", (int)blockAt(x, y, z));
                    printf("\n");
                }
            }
        }
        {
            int nx = (int)floorf((float)WX * 0.5f + 3.1f), nz = (int)floorf((float)WZ * 0.5f + 1.1f);
            int y;
            printf("[PROBE] NPC column (%d,*,%d): ", nx, nz);
            for (y = g_campY - 2; y <= g_campY + 3; y++) printf("%d ", (int)blockAt(nx, y, nz));
            printf("\n[PROBE] state=%d npcNear=%d drawGate=%d\n", g_state, (int)G.npcNear, (g_state == 1 || g_state == 3) ? 1 : 0);
        }
        d = camForward(G.yaw, G.pitch);
        {
            float t;
            for (t = 1.0f; t <= 12.0f; t += 1.0f) {
                if (raycastVoxel(add(v3(G.pos.x, G.pos.y + 1.62f, G.pos.z), mul(d, t)), d, 1.2f, &hx, &hy, &hz, false)) {
                    printf("[PROBE] first hit at t=%.0f -> block(%d,%d,%d)=%d\n", t, hx, hy, hz, (int)blockAt(hx, hy, hz));
                    break;
                }
            }
        }
        fflush(stdout);
    }

    if (doWarp3) { G.pos = v3(warpX, warpY, warpZ); G.vel = v3(0, 0, 0); }
    if (doLook)  { G.yaw = lookYaw; G.pitch = lookPitch; }
    if (doCarve) {
        int n = 0, y, z, x;
        for (y = carveBox[1]; y <= carveBox[4]; y++)
            for (z = carveBox[2]; z <= carveBox[5]; z++)
                for (x = carveBox[0]; x <= carveBox[3]; x++)
                    if (inWorld(x, y, z) && g_world[widx(x, y, z)] != BEDROCK) {
                        g_world[widx(x, y, z)] = AIR; n++;
                    }
        meshRebuildAll();
        printf("[CARVE] cleared %d blocks in [%d,%d,%d]-[%d,%d,%d]\n", n,
               carveBox[0], carveBox[1], carveBox[2], carveBox[3], carveBox[4], carveBox[5]);
    }
    if (enemyDist > 0.0f && G.enemyCount > 0) {
        Vec3 f = camForward(G.yaw, 0);
        Enemy* e = &G.enemies[0];
        e->kind = enemyKind;
        e->pos = v3(G.pos.x + f.x * enemyDist, G.pos.y, G.pos.z + f.z * enemyDist);
        e->alive = true; e->awake = true;
        e->hp = e->maxHp = enemyKind == 1 ? 150.0f : (enemyKind == 2 ? 44.0f : 26.0f);
        e->speed = enemyKind == 1 ? 1.25f : (enemyKind == 2 ? 1.70f : 2.30f);
        e->dmg = enemyKind == 1 ? 18.0f : (enemyKind == 2 ? 11.0f : 7.0f);
        e->radius = enemyKind == 1 ? 0.82f : (enemyKind == 2 ? 0.55f : 0.44f);
        printf("[ENEMY] placed kind=%d at (%.1f,%.1f,%.1f)\n", enemyKind, e->pos.x, e->pos.y, e->pos.z);
    }

    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_prev);

    running = true;
    frame = 0;
    while (running) {
        MSG msg;
        float dt;
        static LARGE_INTEGER last;
        static float playT = 0.0f;

        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { running = false; break; }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!running) break;

        QueryPerformanceCounter(&g_prev);
        if (frame == 0) last = g_prev;
        dt = (float)(g_prev.QuadPart - last.QuadPart) / (float)g_freq.QuadPart;
        last = g_prev;
        if (dt > 0.05f) dt = 0.05f;
        if (dt < 0.0f) dt = 0.0f;

        updateCapture();
        pollMouse();

        /* ---- 自动演示（用于无人工干预的画面验证）---- */
        if (autoplay) {
            playT += dt;
            if (playT > 0.15f && g_state == 0) g_state = 1;
            if (playT > 0.4f && playT < 0.45f && warpY > 0.0f && !doWarp3) {
                G.pos.y = warpY;
                G.vel.y = 0;
            }
            if (!doLook) {
                if (playT > 0.6f) { G.pitch = -0.06f; G.yaw = -0.18f; }
                if (playT > 2.2f) { G.pitch = -0.95f; }
            }
            /* 挖掘一律在 autoplay 里按住左键。必须每帧重申：
             * 窗口一旦失焦会触发 inputFocusLost() 把手持状态清掉，
             * 只按一次的话，切窗之后挖掘就永远停了。 */
            if (playT > 1.2f && playT < 5.0f) inputMouseDown(0, true);
            else if (playT >= 5.0f) inputMouseDown(0, false);
        }

        gameUpdate(dt);
        gameDraw();
        gameDrawHUD();
        SwapBuffers(g_hdc);

        frame++;
        if (shotPath && frame >= shotFrame) {
            int t, alive = 0;
            writeBMP(shotPath, g_winW, g_winH);
            printf("[STAT] pos=(%.2f,%.2f,%.2f) depth=%.0f hp=%.0f energy=%.0f score=%d lvl=%d mods=%d\n",
                   G.pos.x, G.pos.y, G.pos.z, (float)g_campY - G.pos.y,
                   G.health, G.energy, G.score, G.level, G.modulePoints);
            printf("[STAT] inventory:");
            for (t = COAL; t <= ENERGY; t++) if (G.inventory[t]) printf(" %s=%d", blockLabel(t), G.inventory[t]);
            gameDebugDump();
            for (t = 0; t < G.enemyCount; t++) if (G.enemies[t].alive) alive++;
            printf("\n[STAT] enemies=%d alive=%d particles=%d\n", G.enemyCount, alive, G.particleCount);
            fflush(stdout);
            running = false;
        }
    }

    meshShutdown();
    wglMakeCurrent(NULL, NULL);
    if (g_hrc) wglDeleteContext(g_hrc);
    if (g_hdc) ReleaseDC(g_hwnd, g_hdc);
    return 0;
}
