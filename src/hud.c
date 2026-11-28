/* ============================================================
 *  hud.c：HUD / 标题页 / 对话框 / 物资仓 / 结算
 *
 *  注意：这里的 hudText / hudTextCenter / hudTextW 是 common.h 里的宏
 *  （用来模拟 C++ 的默认参数），最终都落到 hudTextEx 等函数上，
 *  所以调用写法和 C++ 版完全一致。
 * ============================================================ */
#include "common.h"

extern GameData G;

static float S = 1.0f;         /* UI 缩放（按 720p 基准） */

static void textML(float x, float y, int size, float r, float g, float b, const char* s, float lh)
{
    char buf[512];
    int n = 0;
    float yy = y;
    const char* p;
    for (p = s; ; p++) {
        if (*p == '\n' || *p == '\0') {
            buf[n] = 0;
            hudText(x, yy, size, r, g, b, buf, false, 0);
            n = 0;
            yy += lh;
            if (*p == '\0') break;
        } else if (n < 510) {
            buf[n++] = *p;
        }
    }
}

static void bar(float x, float y, float w, float h, float pct, float r, float g, float b,
                const char* label, const char* val)
{
    hudText(x, y - 18 * S, (int)(13 * S), 0.62f, 0.70f, 0.78f, label);
    hudRect(x, y, w, h, 0.06f, 0.08f, 0.11f, 0.75f);
    hudRect(x + 1, y + 1, (w - 2) * CMAX(0.0f, CMIN(1.0f, pct)), h - 2, r, g, b, 0.95f);
    hudRectOutline(x, y, w, h, 0.35f, 0.45f, 0.55f, 0.5f, 1.0f);
    if (val) hudText(x + w, y - 18 * S, (int)(13 * S), 0.75f, 0.82f, 0.88f, val, false, 2);
}

static const int HOTBAR[6] = { COAL, IRON, GOLD, DIAMOND, EMERALD, ENERGY };

void gameDrawHUD(void)
{
    float W, H;
    S = (float)g_winH / 720.0f;
    W = (float)g_winW; H = (float)g_winH;
    hudBegin(g_winW, g_winH);

    /* ---------- 标题页 ---------- */
    if (g_state == 0) {
        float bx, by, cy, pulse;
        hudRect(0, 0, W, H, 0.02f, 0.03f, 0.05f, 0.86f);
        hudTextCenter(W * 0.5f, H * 0.16f, (int)(54 * S), 0.92f, 0.96f, 1.0f, "黑脉 · 感染区", true);
        hudTextCenter(W * 0.5f, H * 0.16f + 66 * S, (int)(18 * S), 0.45f, 0.85f, 0.95f, "BLACK VEIN : QUARANTINE  ·  3D 地底挖掘生存", false);

        bx = W * 0.5f - 330 * S; by = H * 0.34f;
        hudText(bx, by, (int)(16 * S), 0.70f, 0.78f, 0.86f, "任务简报 / K-9 矿区 · 墨菲斯深层实验室 · 失联 72 小时");
        hudText(bx, by + 34 * S, (int)(15 * S), 0.62f, 0.70f, 0.78f, "实验室在钻穿「黑脉」时，把它当成了一次穿刺伤。矿脉启动了免疫反应：");
        hudText(bx, by + 60 * S, (int)(15 * S), 0.62f, 0.70f, 0.78f, "矿洞里所有活物都被矿化，变成往外爬的东西。人类已全部撤离。");
        hudText(bx, by + 96 * S, (int)(15 * S), 0.85f, 0.90f, 0.95f, "你是 ARC-7「鼹鼠」，唯一不需要呼吸的机器。");
        hudText(bx, by + 122 * S, (int)(15 * S), 0.55f, 0.90f, 0.80f, "任务：下井 → 找到墨菲斯实验室 → 切断源体核心");
        hudText(bx, by + 156 * S, (int)(14 * S), 0.80f, 0.62f, 0.35f, "⚠ 机体只有一盏前置探照灯：锥角约 57°，有效 13 m，锥外全黑。");
        hudText(bx, by + 180 * S, (int)(14 * S), 0.55f, 0.60f, 0.66f, "视野小是设定，不是黑屏——黑暗里那两点绿光，就是它正朝你过来。");

        cy = H * 0.72f;
        hudText(bx, cy, (int)(14 * S), 0.55f, 0.62f, 0.70f, "W A S D  移动        鼠标  转动灯锥        按住左键  挖掘 / 钻击感染体");
        hudText(bx, cy + 24 * S, (int)(14 * S), 0.55f, 0.62f, 0.70f, "空格  跳跃            Shift  疾行          E  交谈 / 确认          B  物资仓");
        hudText(bx, cy + 48 * S, (int)(14 * S), 0.55f, 0.62f, 0.70f, "1 / 2 / 3  装配模组    Esc  暂停");

        pulse = 0.6f + 0.4f * sinf((float)GetTickCount() * 0.004f);
        hudTextCenter(W * 0.5f, H * 0.88f, (int)(26 * S), 0.55f, 1.0f, 0.85f * pulse, "按 回车 进入矿洞", true);
        hudTextCenter(W * 0.5f, H * 0.93f, (int)(12 * S), 0.35f, 0.42f, 0.50f, "C 语言版 · 与网页版 v11 同一套世界与数值");
        hudEnd();
        return;
    }

    /* ---------- 准星 ---------- */
    if (g_state == 1 || g_state == 2) {
        float cx = W * 0.5f, cy = H * 0.5f;
        float a = G.hasTarget ? 0.95f : 0.55f;
        hudRect(cx - 9 * S, cy - 1 * S, 7 * S, 2 * S, 0.9f, 1.0f, 1.0f, a);
        hudRect(cx + 2 * S, cy - 1 * S, 7 * S, 2 * S, 0.9f, 1.0f, 1.0f, a);
        hudRect(cx - 1 * S, cy - 9 * S, 2 * S, 7 * S, 0.9f, 1.0f, 1.0f, a);
        hudRect(cx - 1 * S, cy + 2 * S, 2 * S, 7 * S, 0.9f, 1.0f, 1.0f, a);
        hudRect(cx - 1 * S, cy - 1 * S, 2 * S, 2 * S, 0.9f, 1.0f, 1.0f, 0.9f);
    }

    /* ---------- 左上：深度 / 分数 ---------- */
    {
        int depth = (int)floorf((float)g_campY - G.pos.y + 0.05f);   /* +0.05：站在恰好整数高度时不要少算 1 m */
        char buf[96];
        int mat = 0, t, score;
        if (depth < 0) depth = 0;
        snprintf(buf, sizeof(buf), "深度 %d m", depth);
        hudText(24 * S, 18 * S, (int)(26 * S), 0.88f, 0.94f, 1.0f, buf, true);
        for (t = 0; t < NTYPES; t++) mat += G.inventory[t] * valueOf(t);
        score = mat + G.maxDepth * 5;
        snprintf(buf, sizeof(buf), "分数 %d", score);
        hudText(24 * S, 52 * S, (int)(16 * S), 0.65f, 0.74f, 0.82f, buf);
        snprintf(buf, sizeof(buf), "LV.%d   模组点 %d", G.level, G.modulePoints);
        hudText(24 * S, 74 * S, (int)(14 * S), 0.55f, 0.85f, 0.80f, buf);
    }

    /* ---------- 左侧状态条 ---------- */
    {
        float x = 24 * S, y = 128 * S, w = 210 * S, h = 12 * S;
        char v[32];
        float need;
        snprintf(v, sizeof(v), "%d / %d", (int)G.energy, (int)G.maxEnergy);
        bar(x, y, w, h, G.energy / G.maxEnergy, 0.25f, 0.85f, 1.0f, "能量", v);
        snprintf(v, sizeof(v), "%d / %d", (int)G.health, (int)G.maxHp);
        bar(x, y + 42 * S, w, h, G.health / G.maxHp, 1.0f, 0.36f, 0.32f, "结构强度", v);
        need = 60.0f * powf((float)G.level, 1.32f);
        bar(x, y + 84 * S, w, h, G.veinEnergy / need, 0.72f, 0.45f, 1.0f, "脉能同调", NULL);
    }

    /* ---------- 右上：当前目标 ---------- */
    {
        const char* q = "沿台阶进入主竖井";
        int depth = (int)floorf((float)g_campY - G.pos.y + 0.05f);
        if (!G.npcDone) q = "走近陈铎 · 听他说完";
        else if (depth >= 40) q = "切断源体核心";
        else if (depth >= 15) q = "找到墨菲斯实验室";
        else if (depth >= 8) q = "继续下潜 · 挖穿岩层";
        else if (depth >= 1) q = "沿台阶走进检修巷";
        hudText(W - 24 * S, 20 * S, (int)(13 * S), 0.45f, 0.55f, 0.62f, "当前目标", false, 2);
        hudText(W - 24 * S, 38 * S, (int)(17 * S), 0.85f, 0.92f, 0.98f, q, false, 2);
    }

    /* ---------- 物资仓（底部槽位） ---------- */
    {
        float slot = 46 * S, gap = 8 * S;
        float total = 6 * slot + 5 * gap;
        float x0 = (W - total) * 0.5f, y0 = H - 74 * S;
        int i;
        hudTextCenter(W * 0.5f, y0 - 22 * S, (int)(12 * S), 0.42f, 0.50f, 0.58f, "按 B 打开物资仓");
        for (i = 0; i < 6; i++) {
            int t = HOTBAR[i];
            float x = x0 + i * (slot + gap);
            int n = G.inventory[t];
            unsigned c;
            char nb[16];
            hudRect(x, y0, slot, slot, 0.05f, 0.07f, 0.09f, 0.72f);
            hudRectOutline(x, y0, slot, slot, n > 0 ? 0.45f : 0.20f, n > 0 ? 0.65f : 0.26f, 0.55f, 0.85f, 1.0f);
            c = baseColor(t);
            if (n > 0) {
                float r = (float)((c >> 16) & 255) / 255.0f;
                float g = (float)((c >> 8) & 255) / 255.0f;
                float b = (float)(c & 255) / 255.0f;
                hudRect(x + 10 * S, y0 + 8 * S, slot - 20 * S, slot - 24 * S, r, g, b, 0.92f);
            }
            snprintf(nb, sizeof(nb), "%d", n);
            hudText(x + slot - 5 * S, y0 + slot - 20 * S, (int)(13 * S),
                    n > 0 ? 0.95f : 0.35f, n > 0 ? 1.0f : 0.40f, n > 0 ? 0.95f : 0.45f, nb, true, 2);
            hudText(x + 5 * S, y0 + 3 * S, (int)(10 * S), 0.55f, 0.62f, 0.70f, blockLabel(t));
        }
    }

    /* ---------- 威胁提示 ---------- */
    {
        int nearCnt = 0, i;
        float best = 999;
        for (i = 0; i < G.enemyCount; i++) {
            Enemy* e = &G.enemies[i];
            float d;
            if (!e->alive) continue;
            d = vlen(sub(v3(G.pos.x, G.pos.y, G.pos.z), e->pos));
            if (d < 14) { nearCnt++; if (d < best) best = d; }
        }
        if (nearCnt > 0 && g_state == 1) {
            char buf[96];
            snprintf(buf, sizeof(buf), "⚠ 感染体 ×%d   最近 %.1f m", nearCnt, best);
            hudTextCenter(W * 0.5f, H - 108 * S, (int)(15 * S), 1.0f, 0.45f, 0.35f, buf, true);
        }
    }

    /* ---------- 岩浆预警 ---------- */
    if (G.lavaNear && g_state == 1) {
        hudTextCenter(W * 0.5f, H - 132 * S, (int)(14 * S), 1.0f, 0.55f, 0.20f, "♨ 高温 · 附近有岩浆");
    }

    /* ---------- NPC 提示 ---------- */
    if (g_state == 1 && G.npcNear) {
        float sx, sy, sz;
        if (gfxProject((float)WX * 0.5f + 3.1f, (float)g_campY + 2.05f, (float)WZ * 0.5f + 1.1f, &sx, &sy, &sz) && sz < 1.0f) {
            hudTextCenter(sx, sy - 26 * S, (int)(13 * S), 0.55f, 1.0f, 0.95f, "陈铎 · 值班矿长");
            hudTextCenter(sx, sy, (int)(13 * S), 0.85f, 0.95f, 1.0f, G.npcDone ? "按 E 再说两句" : "按 E 与他交谈", true);
        }
    }

    /* ---------- LOG 面板 ---------- */
    if (G.logVisible && g_state == 1) {
        float bw = 430 * S, bh = 132 * S;
        float x = W - bw - 24 * S, y = H - 210 * S;
        float a = CMIN(1.0f, G.logTimer);
        hudRect(x, y, bw, bh, 0.03f, 0.05f, 0.07f, 0.80f * a);
        hudRectOutline(x, y, bw, bh, 0.30f, 0.55f, 0.60f, 0.55f * a, 1.0f);
        hudText(x + 14 * S, y + 10 * S, (int)(14 * S), 0.55f, 0.95f, 1.0f, G.logTitle, true);
        textML(x + 14 * S, y + 38 * S, (int)(13 * S), 0.78f, 0.84f, 0.88f, G.logBody, 21 * S);
    }

    /* ---------- 提示条 ---------- */
    if (G.hintTimer > 0) {
        float a = CMIN(1.0f, G.hintTimer * 1.6f);
        float w = hudTextW((int)(15 * S), G.hint) + 36 * S;
        hudRect(W * 0.5f - w * 0.5f, H * 0.70f, w, 36 * S, 0.02f, 0.04f, 0.06f, 0.72f * a);
        hudTextCenter(W * 0.5f, H * 0.70f + 9 * S, (int)(15 * S), 0.85f, 0.95f, 1.0f * a, G.hint);
    }

    /* ---------- 受创红闪 ---------- */
    if (G.hurtT > 0) {
        float a = CMIN(0.55f, G.hurtT * 0.9f);
        hudRect(0, 0, W, H, 0.75f, 0.05f, 0.05f, a * 0.55f);
    }

    /* ---------- 对话框 ---------- */
    if (g_state == 2) {
        float bw, bh, x, y;
        const char* line;
        bool last;
        hudRect(0, 0, W, H, 0.0f, 0.0f, 0.0f, 0.25f);
        bw = CMIN(W - 80 * S, 980 * S); bh = 190 * S;
        x = (W - bw) * 0.5f; y = H - bh - 40 * S;
        hudRect(x, y, bw, bh, 0.02f, 0.035f, 0.05f, 0.92f);
        hudRectOutline(x, y, bw, bh, 0.30f, 0.75f, 0.80f, 0.75f, 1.5f);
        hudText(x + 22 * S, y + 14 * S, (int)(14 * S), 0.45f, 0.95f, 1.0f, "陈铎 · 值班矿长", true);
        if (G.npcDone) line = "台阶就在我身后。灯只照前方十几米，剩下的靠你手里的钻头。";
        else line = gameDialogLine(G.dlgIdx);
        textML(x + 22 * S, y + 46 * S, (int)(16 * S), 0.88f, 0.92f, 0.95f, line, 30 * S);
        last = G.npcDone || G.dlgIdx >= 5;
        hudText(x + bw - 22 * S, y + bh - 30 * S, (int)(13 * S), 0.55f, 0.85f, 0.90f,
                last ? "按 E 结束" : "按 E 继续", false, 2);
    }

    /* ---------- 物资仓面板 ---------- */
    if (g_state == 3) {
        float bw = 520 * S, bh = 380 * S;
        float x = (W - bw) * 0.5f, y = (H - bh) * 0.5f;
        float ly;
        int i;
        hudRect(0, 0, W, H, 0.0f, 0.0f, 0.0f, 0.45f);
        hudRect(x, y, bw, bh, 0.03f, 0.045f, 0.06f, 0.95f);
        hudRectOutline(x, y, bw, bh, 0.35f, 0.70f, 0.75f, 0.85f, 1.5f);
        hudText(x + 24 * S, y + 18 * S, (int)(20 * S), 0.90f, 0.96f, 1.0f, "物资仓 · ARC-7", true);
        hudText(x + 24 * S, y + 50 * S, (int)(12 * S), 0.55f, 0.62f, 0.68f, "能量晶体是储存式燃料：想用的时候再点，别浪费在满电的时候。");
        ly = y + 82 * S;
        for (i = 0; i < 6; i++) {
            int t = HOTBAR[i];
            unsigned c = baseColor(t);
            float r = (float)((c >> 16) & 255) / 255.0f;
            float g = (float)((c >> 8) & 255) / 255.0f;
            float b = (float)(c & 255) / 255.0f;
            char buf[96];
            hudRect(x + 26 * S, ly + 2 * S, 18 * S, 18 * S, r, g, b, 0.95f);
            snprintf(buf, sizeof(buf), "%s  ×%d", blockLabel(t), G.inventory[t]);
            hudText(x + 56 * S, ly, (int)(15 * S), 0.82f, 0.88f, 0.92f, buf);
            ly += 34 * S;
        }
        hudText(x + 24 * S, y + bh - 62 * S, (int)(13 * S), 0.55f, 0.95f, 0.85f,
                "按 E 消耗 1 枚能量晶体 → 能量 +46");
        hudText(x + 24 * S, y + bh - 34 * S, (int)(12 * S), 0.45f, 0.52f, 0.58f, "按 B 关闭");
    }

    /* ---------- 暂停 ---------- */
    if (g_state == 4) {
        hudRect(0, 0, W, H, 0.0f, 0.0f, 0.0f, 0.62f);
        hudTextCenter(W * 0.5f, H * 0.40f, (int)(38 * S), 0.90f, 0.95f, 1.0f, "已暂停", true);
        hudTextCenter(W * 0.5f, H * 0.40f + 52 * S, (int)(15 * S), 0.60f, 0.68f, 0.75f, "按 Esc 继续下潜");
    }

    /* ---------- 结算 ---------- */
    if (g_state == 5 || g_state == 6) {
        bool win = (g_state == 5);
        char buf[160];
        int mat = 0, t;
        hudRect(0, 0, W, H, 0.0f, 0.0f, 0.0f, 0.72f);
        hudTextCenter(W * 0.5f, H * 0.30f, (int)(40 * S), win ? 0.55f : 1.0f, win ? 1.0f : 0.35f, win ? 0.85f : 0.32f,
                      win ? "源体核心已切断" : "机体结构失效", true);
        hudTextCenter(W * 0.5f, H * 0.30f + 62 * S, (int)(15 * S), 0.62f, 0.70f, 0.78f,
                      win ? "黑脉的免疫反应停止了。竖井下方，安静得像什么都没发生过。" : "ARC-7 停在黑暗里。探照灯还亮着，但已经没有东西在动了。");
        for (t = 0; t < NTYPES; t++) mat += G.inventory[t] * valueOf(t);
        snprintf(buf, sizeof(buf), "最大深度 %d m     分数 %d     用时 %d 分 %d 秒",
                 G.maxDepth, mat + G.maxDepth * 5, (int)(G.playTime / 60), (int)G.playTime % 60);
        hudTextCenter(W * 0.5f, H * 0.52f, (int)(18 * S), 0.85f, 0.90f, 0.95f, buf);
        hudTextCenter(W * 0.5f, H * 0.72f, (int)(22 * S), 0.55f, 1.0f, 0.85f, "按 R 再下一次井", true);
    }

    hudEnd();
}
