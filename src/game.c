/* ============================================================
 *  game.c：玩法核心（世界 / 玩家 / 挖掘 / 感染体 / 剧情）
 *  数值与网页版 v11 对齐：R=0.3 H=1.7 EYE=1.5 SPEED=5.5 GRAV=24 JUMP=8.6
 * ============================================================ */
#include "common.h"

/* 值班矿长（陈铎）全息投影在广场上的相对位置：右前方，不挡井口台阶 */
static const float NPC_DX = 3.1f, NPC_DZ = 1.1f;

GameData G;
int  g_state = 0;
bool g_shotMode = false;
bool g_running = true;
int  g_winW = 1280, g_winH = 720;

/* ---------------- 常量 ---------------- */
static const float R = 0.30f, BH = 1.70f, EYE = 1.50f;
static const float SPEED = 5.5f, GRAVITY = 24.0f, JUMP = 8.6f;
static const float DIGDRAIN = 4.5f, REGEN = 4.0f;
static const float REACH = 7.5f;

static bool  g_keys[512];
static bool  g_digging = false;

/* ---------------- 剧情文本 ---------------- */
static const char* DIALOG[] = {
    "ARC-7？……终于把你放下来了。\n我是陈铎，K-9 矿区的值班矿长——准确说，是我留下的全息备份。",
    "我身后就是主竖井。顺着那道台阶往下走，尽头是检修巷，再往里就是黑脉的地盘了。\n这是唯一还通着的入口，别从别处乱挖。",
    "下去之前记住三件事。\n一、你只有一盏前置探照灯，锥角五十七度，锥外是真的黑。别指望看清全貌。",
    "二、岩层里有矿脉，挖开就有矿石。挖到的能量晶体会先进物资仓——按 B 打开，想充能、想换脉能，你自己决定。\n别在满电的时候吞，那是浪费。",
    "三、那些感染体是被矿化的掘进队。它们怕钻头，但别被围住。脉能攒够了按 1 / 2 / 3 装配模组。",
    "去吧。切断源体核心，别让它们爬上来。\n我会一直在井口这盏灯下面。"
};
static const int DIALOG_N = 6;

typedef struct { int id; int depth; const char* title; const char* body; } LogEntry;
static const LogEntry LOGS[5] = {
    { 1, 4,  "LOG 01 · 施工组",     "第 41 天。钻头触到「脉心」，扭矩仪画出了一条心跳曲线。\n岩芯取上来的时候，它在取样管里动了一下。\n我以为是余震。" },
    { 2, 12, "LOG 02 · 生物组",     "孢子样本在无氧箱里还在增殖。\n掘地虫体表开始析出晶体。第七天，它们不再躲光——\n它们朝灯爬。" },
    { 3, 999,"LOG 03 · 安全主管",   "封锁失败。重复，封锁失败。\n它们不咬门。\n它们长进门里。" },
    { 4, 34, "LOG 04 · 项目负责人", "我错了。源体不是生物，是矿脉的免疫系统。\n我们不在矿洞里。\n我们在它体内。" },
    { 5, 46, "LOG 05 · 未署名",     "如果你读到这条——别用钻头碰脉心。\n它记得疼。" }
};
static bool g_logShown[6];

/* ---------------- 工具 ---------------- */
static float frand(void) { return (float)rand() / (float)RAND_MAX; }

void flashHint(const char* s)
{
    snprintf(G.hint, sizeof(G.hint), "%s", s);
    G.hintTimer = 2.6f;
}

static void spawnParticles(int x, int y, int z, float r, float g, float b, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        Particle* p;
        if (G.particleCount >= MAX_PARTICLES) return;      /* 上限：满了就不再生成 */
        p = &G.particles[G.particleCount++];
        p->p = v3((float)x + 0.25f + frand() * 0.5f, (float)y + 0.25f + frand() * 0.5f, (float)z + 0.25f + frand() * 0.5f);
        p->v = v3((frand() - 0.5f) * 3.0f, frand() * 2.4f, (frand() - 0.5f) * 3.0f);
        p->maxLife = 0.55f + frand() * 0.5f;
        p->life = p->maxLife;
        p->r = r; p->g = g; p->b = b;
        p->size = 0.05f + frand() * 0.05f;
    }
}

static void showLog(int idx)
{
    if (idx < 0 || idx >= 5) return;
    if (g_logShown[LOGS[idx].id]) return;
    g_logShown[LOGS[idx].id] = true;
    snprintf(G.logTitle, sizeof(G.logTitle), "%s", LOGS[idx].title);
    snprintf(G.logBody, sizeof(G.logBody), "%s", LOGS[idx].body);
    G.logVisible = true;
    G.logTimer = 13.0f;
}

static void checkDepthLogs(int depth)
{
    int i;
    for (i = 0; i < 5; i++)
        if (LOGS[i].depth < 900 && depth >= LOGS[i].depth && !g_logShown[LOGS[i].id])
            showLog(i);
}

/* ---------------- 碰撞 ---------------- */
static bool collides(void)
{
    float minX = G.pos.x - R, maxX = G.pos.x + R;
    float minY = G.pos.y,      maxY = G.pos.y + BH;
    float minZ = G.pos.z - R, maxZ = G.pos.z + R;
    int x0 = (int)floorf(minX), x1 = (int)floorf(maxX - 1e-4f);
    int y0 = (int)floorf(minY), y1 = (int)floorf(maxY - 1e-4f);
    int z0 = (int)floorf(minZ), z1 = (int)floorf(maxZ - 1e-4f);
    int x, y, z;
    for (x = x0; x <= x1; x++)
        for (y = y0; y <= y1; y++)
            for (z = z0; z <= z1; z++)
                if (solidAt(x, y, z)) return true;
    return false;
}

static void resolveAxis(int axis)
{
    if (!collides()) return;
    /* 自动上台阶（≤1 格），并确认抬上去之后脚下确实有台阶 */
    if (axis != 1 && G.onGround) {
        float y0 = G.pos.y;
        bool footOk;
        G.pos.y = y0 + 1.02f;
        footOk = solidAt((int)floorf(G.pos.x), (int)floorf(G.pos.y - 0.06f), (int)floorf(G.pos.z));
        if (footOk && !collides()) {
            if (G.vel.y < 0) G.vel.y = 0;
            return;
        }
        G.pos.y = y0;
    }
    if (axis == 0) {
        if (G.vel.x > 0) G.pos.x = (float)floorf(G.pos.x + R) - R - 1e-3f;
        else if (G.vel.x < 0) G.pos.x = (float)floorf(G.pos.x - R) + 1 + R + 1e-3f;
        G.vel.x = 0;
    } else if (axis == 2) {
        if (G.vel.z > 0) G.pos.z = (float)floorf(G.pos.z + R) - R - 1e-3f;
        else if (G.vel.z < 0) G.pos.z = (float)floorf(G.pos.z - R) + 1 + R + 1e-3f;
        G.vel.z = 0;
    } else {
        if (G.vel.y < 0) {
            float impact = G.vel.y;
            G.pos.y = (float)floorf(G.pos.y) + 1 + 1e-3f;
            G.vel.y = 0;
            G.onGround = true;
            if (impact < -18.0f) {
                float d = CMIN(28.0f, (-impact - 18.0f) * 2.2f);
                char buf[96];
                G.health -= d;
                G.hurtT = CMAX(G.hurtT, 0.4f);
                snprintf(buf, sizeof(buf), "坠落冲击 -%d", (int)(d + 0.5f));
                flashHint(buf);
                if (G.health <= 0) { G.health = 0; g_state = 6; G.ended = true; }
            }
        } else if (G.vel.y > 0) {
            G.pos.y = (float)floorf(G.pos.y + BH) - BH - 1e-3f;
            G.vel.y = 0;
        }
    }
}

/* ---------------- 数值 ---------------- */
static int nextLevelAt(void) { return (int)(60.0f * powf((float)G.level, 1.32f)); }

static void checkLevelUp(void)
{
    int ups = 0;
    while (G.veinEnergy >= (float)nextLevelAt() && G.level < 20) {
        G.veinEnergy -= (float)nextLevelAt();
        G.level++; G.modulePoints++; ups++;
        G.health = CMIN(G.maxHp, G.health + 12);
        G.energy = G.maxEnergy;
    }
    if (ups > 0) {
        char buf[160];
        snprintf(buf, sizeof(buf), "脉能同步完成 · LV.%d · 获得 %d 个模组点（按 1 / 2 / 3 装配）", G.level, ups);
        flashHint(buf);
    }
}

static void hurt(float dmg, const char* src)
{
    if (G.ended) return;
    G.health -= dmg;
    G.calmT = 0;
    G.hurtT = CMAX(G.hurtT, 0.45f);
    G.shake = CMAX(G.shake, CMIN(0.28f, dmg * 0.012f));
    if (dmg >= 1.0f) {
        char buf[128];
        snprintf(buf, sizeof(buf), "结构受损 -%d · %s", (int)(dmg + 0.5f), src);
        flashHint(buf);
    }
    if (G.health <= 0) {
        G.health = 0;
        G.ended = true;
        G.won = false;
        g_state = 6;
    }
}

static void applyModule(int k)
{
    if (G.modulePoints <= 0) { flashHint("没有可用模组点 · 继续吸收矿脉"); return; }
    if (k == 1) { G.drill += 0.16f; flashHint("钻头重构 · 挖掘/攻击效率 +16%"); }
    else if (k == 2) { G.maxHp += 18; G.health = CMIN(G.maxHp, G.health + 18); flashHint("装甲强化 · 最大结构强度 +18"); }
    else if (k == 3) { G.maxEnergy += 22; G.energy = G.maxEnergy; G.absorb += 0.14f; flashHint("能量仓扩容 · 上限 +22 · 吸收效率 +14%"); }
    else return;
    G.modulePoints--;
}

/* ---------------- 挖掘 ---------------- */
static void breakBlock(int x, int y, int z)
{
    int t = blockAt(x, y, z);
    unsigned c;
    float r, g, b;
    if (!breakable(t)) return;
    g_world[widx(x, y, z)] = AIR;
    G.dmgMap[widx(x, y, z)] = 0;
    meshTouch(x, y, z);

    c = baseColor(t);
    r = (float)((c >> 16) & 255) / 255.0f;
    g = (float)((c >> 8) & 255) / 255.0f;
    b = (float)(c & 255) / 255.0f;
    spawnParticles(x, y, z, r, g, b, 9);

    if (t == COAL || t == IRON || t == GOLD || t == DIAMOND || t == EMERALD || t == ENERGY) {
        G.inventory[t]++;
        G.veinEnergy += (float)valueOf(t) * 0.55f;
        G.energy = CMIN(G.maxEnergy, G.energy + (float)valueOf(t) * 0.12f * G.absorb);
    }
    if (t == CORE) {
        G.ended = true; G.won = true; g_state = 5;
        return;
    }
    if (t == TERM) {
        G.energy = CMIN(G.maxEnergy, G.energy + 30.0f);
        showLog(2);
        flashHint("数据终端接入 · 能量 +30");
    }
    if (t == LAB) showLog(2);
    G.drillKick = 1.0f;
    checkLevelUp();
}

/* ---------------- 攻击 ---------------- */
static bool raySphere(Vec3 o, Vec3 d, Vec3 c, float rad, float* tHit)
{
    Vec3 oc = sub(o, c);
    float b = dot(oc, d);
    float cc = dot(oc, oc) - rad * rad;
    float disc = b * b - cc;
    float sq, t;
    if (disc < 0) return false;
    sq = sqrtf(disc);
    t = -b - sq;
    if (t < 0.2f) t = -b + sq;
    if (t < 0.2f) return false;
    *tHit = t;
    return true;
}

static void updateEnemies(float dt)
{
    int i;
    for (i = 0; i < G.enemyCount; i++) {
        Enemy* e = &G.enemies[i];
        Vec3 toP;
        float dist;
        if (!e->alive) continue;
        toP = sub(v3(G.pos.x, G.pos.y + 0.9f, G.pos.z), e->pos);
        dist = vlen(toP);
        if (!e->awake) {
            if (dist < 11.0f) e->awake = true;
            else { e->anim += dt * 0.6f; continue; }
        }
        {
            Vec3 dir = norm(v3(toP.x, 0, toP.z));
            if (dist > 1.2f) {
                /* 朝玩家移动，遇墙尝试上台阶 */
                Vec3 np = add(e->pos, mul(dir, e->speed * dt));
                int bx = (int)floorf(np.x), bz = (int)floorf(np.z);
                int by = (int)floorf(e->pos.y + 0.2f);
                if (!solidAt(bx, by, bz) && !solidAt(bx, by + 1, bz)) e->pos = np;
                else if (!solidAt(bx, by + 1, bz) && !solidAt(bx, by + 2, bz)) {
                    e->pos = np; e->pos.y += 1.0f;
                } else {
                    /* 贴墙时沿单轴滑动，避免卡在拐角 */
                    Vec3 sx = v3(e->pos.x + dir.x * e->speed * dt, e->pos.y, e->pos.z);
                    Vec3 sz = v3(e->pos.x, e->pos.y, e->pos.z + dir.z * e->speed * dt);
                    if (!solidAt((int)floorf(sx.x), by, (int)floorf(e->pos.z))) e->pos.x = sx.x;
                    else if (!solidAt((int)floorf(e->pos.x), by, (int)floorf(sz.z))) e->pos.z = sz.z;
                }
            }
        }
        /* 贴地 */
        {
            int bx = (int)floorf(e->pos.x), bz = (int)floorf(e->pos.z);
            float gy = e->pos.y;
            int guard = 0;
            while (gy > 2.0f && !solidAt(bx, (int)floorf(gy - 0.75f), bz) && guard++ < 40) gy -= 0.35f;
            if (solidAt(bx, (int)floorf(gy - 0.75f), bz))
                gy = (float)((int)floorf(gy - 0.75f) + 1);
            e->pos.y = gy;
        }
        e->anim += dt * (2.0f + e->speed);
        e->atkCd -= dt;
        if (dist < e->radius + 0.75f && e->atkCd <= 0) {
            const char* nm = e->kind == 1 ? "脉兽撕咬" : (e->kind == 2 ? "潜伏者突袭" : "爬行者咬合");
            e->atkCd = 0.95f;
            hurt(e->dmg, nm);
            G.shake = CMAX(G.shake, 0.12f);
        }
        /* 距离太远则休眠，避免远处空转 */
        if (dist > 26.0f) e->awake = false;
    }
}

static void spawnEnemies(void)
{
    typedef struct { int kind; int yMin, yMax; int n; } Spawn;
    static const Spawn sp[4] = {
        { 0, 8,  24, 7 },
        { 2, 8,  24, 3 },
        { 1, 6,  16, 2 },
        { 0, 25, 34, 4 }
    };
    int s, i;
    G.enemyCount = 0;
    for (s = 0; s < 4; s++)
        for (i = 0; i < sp[s].n; i++) {
            int tries;
            for (tries = 0; tries < 200; tries++) {
                int x = 3 + rand() % (WX - 6);
                int z = 3 + rand() % (WZ - 6);
                int y = sp[s].yMin + rand() % (sp[s].yMax - sp[s].yMin + 1);
                float dcx, dcz, dcy;
                Enemy* e;
                if (solidAt(x, y, z) || solidAt(x, y + 1, z)) continue;
                dcx = (float)x - (float)WX * 0.5f;
                dcz = (float)z - (float)WZ * 0.5f;
                dcy = (float)y - (float)g_campY;
                if (sqrtf(dcx * dcx + dcy * dcy + dcz * dcz) < 14.0f) continue;   /* 营地安全区 */
                if (G.enemyCount >= MAX_ENEMIES) return;
                e = &G.enemies[G.enemyCount];
                e->kind = sp[s].kind;
                if (e->kind == 0) { e->hp = 26;  e->speed = 2.30f; e->dmg = 7;  e->radius = 0.44f; }
                else if (e->kind == 1) { e->hp = 150; e->speed = 1.25f; e->dmg = 18; e->radius = 0.82f; }
                else { e->hp = 44;  e->speed = 1.70f; e->dmg = 11; e->radius = 0.55f; }
                e->maxHp = e->hp;
                e->pos = v3((float)x + 0.5f, (float)y, (float)z + 0.5f);
                e->atkCd = 0.6f; e->anim = frand() * 6.0f; e->wander = frand() * 6.28f;
                e->alive = true; e->awake = false;
                G.enemyCount++;
                break;
            }
        }
}

/* ---------------- 重置 ---------------- */
void gameInit(void)
{
    srand(20261127);
    worldGenerate(20261127);
    meshInit();
    meshRebuildAll();

    memset(&G, 0, sizeof(G));          /* C 版没有 vector，直接整块清零 */
    memset(g_logShown, 0, sizeof(g_logShown));

    G.pos = v3((float)WX * 0.5f + 0.5f, (float)g_campY + 0.05f, (float)WZ * 0.5f + 5.5f);
    G.vel = v3(0, 0, 0);
    G.yaw = -0.18f; G.pitch = -0.10f;
    G.health = 100; G.maxHp = 100;
    G.energy = 100; G.maxEnergy = 100;
    G.drill = 1.0f; G.absorb = 1.0f;
    G.level = 1; G.modulePoints = 0;
    G.onGround = true;
    g_state = 0;
    spawnEnemies();
}

/* ---------------- 更新 ---------------- */
static void updatePlayer(float dt)
{
    Vec3 fwd = camForward(G.yaw, 0);
    Vec3 right = camRight(G.yaw);
    float mx = 0, mz = 0, ml, sp;
    int depth;
    if (g_keys['W']) { mx += fwd.x; mz += fwd.z; }
    if (g_keys['S']) { mx -= fwd.x; mz -= fwd.z; }
    if (g_keys['D']) { mx += right.x; mz += right.z; }
    if (g_keys['A']) { mx -= right.x; mz -= right.z; }
    ml = sqrtf(mx * mx + mz * mz);
    if (ml > 0) { mx /= ml; mz /= ml; }
    sp = SPEED * (g_keys[VK_SHIFT] ? 1.55f : 1.0f);
    G.vel.x = mx * sp;
    G.vel.z = mz * sp;
    G.vel.y -= GRAVITY * dt;
    if (G.vel.y < -45) G.vel.y = -45;
    if (g_keys[VK_SPACE] && G.onGround) { G.vel.y = JUMP; G.onGround = false; }

    G.onGround = false;
    G.pos.x += G.vel.x * dt; resolveAxis(0);
    G.pos.z += G.vel.z * dt; resolveAxis(2);
    G.pos.y += G.vel.y * dt; resolveAxis(1);

    G.bobT += dt * (ml > 0 && G.onGround ? 9.5f : 2.0f);

    /* 岩浆 */
    G.lavaScanT -= dt;
    if (G.lavaScanT <= 0) {
        int cx, cy, cz, x, y, z;
        G.lavaScanT = 0.25f;
        G.lavaNear = false;
        cx = (int)floorf(G.pos.x); cy = (int)floorf(G.pos.y); cz = (int)floorf(G.pos.z);
        for (y = cy - 2; y <= cy + 2 && !G.lavaNear; y++)
            for (z = cz - 3; z <= cz + 3 && !G.lavaNear; z++)
                for (x = cx - 3; x <= cx + 3; x++)
                    if (blockAt(x, y, z) == LAVA) { G.lavaNear = true; break; }
    }
    if (blockAt((int)floorf(G.pos.x), (int)floorf(G.pos.y + 0.2f), (int)floorf(G.pos.z)) == LAVA)
        hurt(14.0f * dt * 4, "岩浆灼烧");

    /* 深度 */
    depth = (int)floorf((float)g_campY - G.pos.y + 0.05f);
    if (depth < 0) depth = 0;
    if (depth > G.maxDepth) { G.maxDepth = depth; checkDepthLogs(depth); }
}

static void updateDigging(float dt)
{
    Vec3 eye = v3(G.pos.x, G.pos.y + EYE, G.pos.z);
    Vec3 dir = camForward(G.yaw, G.pitch);
    int hx = 0, hy = 0, hz = 0;
    bool hitBlock = raycastVoxel(eye, dir, REACH, &hx, &hy, &hz, true);
    Enemy* hitEnemy = NULL;
    float bestT = 1e9f;
    int i;

    /* 先看是否指向感染体 */
    for (i = 0; i < G.enemyCount; i++) {
        Enemy* e = &G.enemies[i];
        Vec3 c;
        float t;
        if (!e->alive) continue;
        c = v3(e->pos.x, e->pos.y + (e->kind == 1 ? 0.9f : 0.45f), e->pos.z);
        if (raySphere(eye, dir, c, e->radius + 0.25f, &t) && t < REACH && t < bestT) {
            bestT = t; hitEnemy = e;
        }
    }

    G.hasTarget = false;
    G.tgtProg = 0;
    if (hitBlock) {
        float bd = vlen(sub(v3((float)hx + 0.5f, (float)hy + 0.5f, (float)hz + 0.5f), eye));
        if (!hitEnemy || bd < bestT) {
            float dmg;
            G.hasTarget = true;
            G.tgtX = hx; G.tgtY = hy; G.tgtZ = hz;
            G.tgtType = blockAt(hx, hy, hz);
            dmg = G.dmgMap[widx(hx, hy, hz)];
            G.tgtProg = CMIN(1.0f, dmg / hardnessOf(G.tgtType));
        }
    }

    if (!g_digging) return;

    if (hitEnemy) {
        hitEnemy->hp -= 26.0f * G.drill * dt;
        G.energy = CMAX(0.0f, G.energy - DIGDRAIN * 0.6f * dt);
        G.drillKick = CMAX(G.drillKick, 0.6f);
        spawnParticles((int)hitEnemy->pos.x, (int)hitEnemy->pos.y, (int)hitEnemy->pos.z,
                       0.55f, 1.0f, 0.7f, 1);
        if (hitEnemy->hp <= 0) {
            hitEnemy->alive = false;
            spawnParticles((int)hitEnemy->pos.x, (int)hitEnemy->pos.y, (int)hitEnemy->pos.z,
                           hitEnemy->kind == 1 ? 1.0f : 0.45f,
                           hitEnemy->kind == 1 ? 0.55f : 1.0f, 0.4f, 16);
            G.score += hitEnemy->kind == 1 ? 260 : (hitEnemy->kind == 2 ? 120 : 60);
            G.energy = CMIN(G.maxEnergy, G.energy + (hitEnemy->kind == 1 ? 30.0f : 9.0f) * G.absorb);
            flashHint("感染体已静默 · 吸收脉能");
        }
        return;
    }

    if (G.hasTarget && breakable(G.tgtType) && G.energy > 0) {
        int key = widx(G.tgtX, G.tgtY, G.tgtZ);
        G.energy = CMAX(0.0f, G.energy - DIGDRAIN * dt);
        G.dmgMap[key] += dt * G.drill;
        if (frand() < dt * 14) spawnParticles(G.tgtX, G.tgtY, G.tgtZ, 0.6f, 0.6f, 0.6f, 1);
        if (G.dmgMap[key] >= hardnessOf(G.tgtType)) breakBlock(G.tgtX, G.tgtY, G.tgtZ);
    }
}

static void updateParticles(float dt)
{
    int i = 0;
    while (i < G.particleCount) {
        Particle* p = &G.particles[i];
        p->life -= dt;
        if (p->life <= 0) {
            G.particles[i] = G.particles[G.particleCount - 1];
            G.particleCount--;
            continue;
        }
        p->v.y -= 9.0f * dt;
        p->p = add(p->p, mul(p->v, dt));
        i++;
    }
}

void gameUpdate(float dt)
{
    if (G.hintTimer > 0) G.hintTimer -= dt;
    if (G.hurtT > 0) G.hurtT -= dt * 1.8f;
    if (G.shake > 0.002f) G.shake *= powf(0.015f, dt);
    if (G.drillKick > 0.001f) G.drillKick *= powf(0.0008f, dt); else G.drillKick = 0;

    if (g_state != 1) return;
    G.playTime += dt;

    updatePlayer(dt);
    updateDigging(dt);
    updateEnemies(dt);
    updateParticles(dt);
    meshFlush();

    if (!g_digging) G.energy = CMIN(G.maxEnergy, G.energy + REGEN * dt);

    /* 安全区缓慢修复 */
    G.calmT += dt;
    if (G.calmT > 5 && G.health < G.maxHp) G.health = CMIN(G.maxHp, G.health + 1.6f * dt);

    /* LOG 面板自动收起 */
    if (G.logVisible) {
        G.logTimer -= dt;
        if (G.logTimer <= 0) G.logVisible = false;
    }

    /* NPC 距离 */
    {
        Vec3 npc = v3((float)WX * 0.5f + NPC_DX, (float)g_campY, (float)WZ * 0.5f + NPC_DZ);
        G.npcNear = vlen(sub(v3(G.pos.x, G.pos.y, G.pos.z), npc)) < 3.4f;
    }
}

/* ---------------- 绘制 ---------------- */
static void drawEnemies(void)
{
    int i;
    for (i = 0; i < G.enemyCount; i++) {
        Enemy* e = &G.enemies[i];
        Vec3 p;
        if (!e->alive) continue;
        p = e->pos;
        if (e->kind == 1) {
            int l;
            gfxDrawBox(p.x, p.y + 0.75f, p.z, 1.35f, 0.95f, 1.65f, 0.30f, 0.20f, 0.14f, false);
            gfxDrawBox(p.x, p.y + 1.30f, p.z - 0.55f, 0.85f, 0.55f, 0.55f, 0.36f, 0.24f, 0.16f, false);
            for (l = 0; l < 6; l++) {
                float ph = e->anim * 2.2f + l * 1.05f;
                float side = (l % 2) ? 1.0f : -1.0f;
                float off = (float)(l / 2 - 1) * 0.45f;
                gfxDrawBox(p.x + side * 0.75f, p.y + 0.42f + sinf(ph) * 0.10f, p.z + off,
                           0.22f, 0.85f, 0.20f, 0.26f, 0.17f, 0.12f, false);
            }
            gfxDrawBox(p.x - 0.22f, p.y + 1.30f, p.z - 0.80f, 0.13f, 0.13f, 0.08f, 1.0f, 0.72f, 0.35f, true);
            gfxDrawBox(p.x + 0.22f, p.y + 1.30f, p.z - 0.80f, 0.13f, 0.13f, 0.08f, 1.0f, 0.72f, 0.35f, true);
        } else {
            float sc = e->kind == 2 ? 1.15f : 1.0f;
            int l;
            gfxDrawBox(p.x, p.y + 0.35f * sc, p.z, 0.62f * sc, 0.45f * sc, 0.95f * sc, 0.18f, 0.24f, 0.20f, false);
            gfxDrawBox(p.x, p.y + 0.30f * sc, p.z - 0.42f * sc, 0.40f * sc, 0.34f * sc, 0.42f * sc, 0.22f, 0.30f, 0.24f, false);
            for (l = 0; l < 6; l++) {
                float ph = e->anim * 3.0f + l * 1.05f;
                float side = (l % 2) ? 1.0f : -1.0f;
                float off = (float)(l / 2 - 1) * 0.30f;
                gfxDrawBox(p.x + side * 0.42f * sc, p.y + 0.22f + sinf(ph) * 0.06f, p.z + off,
                           0.10f, 0.44f, 0.10f, 0.14f, 0.20f, 0.16f, false);
            }
            gfxDrawBox(p.x - 0.12f * sc, p.y + 0.42f * sc, p.z - 0.60f * sc, 0.08f, 0.08f, 0.06f, 0.55f, 1.0f, 0.72f, true);
            gfxDrawBox(p.x + 0.12f * sc, p.y + 0.42f * sc, p.z - 0.60f * sc, 0.08f, 0.08f, 0.06f, 0.55f, 1.0f, 0.72f, true);
        }
    }
}

/* 营地：井口门架 + 吊灯 + 货箱 + 灯柱
 * 网页版靠这几件道具把"矿区"和其它野外地形区分开；
 * 只搬地形不搬道具，出生点看起来就是"一片土坡"，玩家不知道该往哪走。 */
static void drawCamp(void)
{
    int cx = WX / 2, cz = WZ / 2;
    float gy = (float)g_campY;                 /* 地面顶面 */
    float zMouth = (float)(cz - 3) + 0.5f;     /* 台阶沟口 */
    const float WR = 0.36f, WG = 0.24f, WB = 0.13f;
    float pxL, pxR, lx, nx, nz, sxp, szp;
    int i;

    /* 门架两根立柱：夹在沟口两侧，不挡台阶 */
    pxL = (float)(cx - 1) - 0.45f;
    pxR = (float)(cx + 2) + 0.45f;
    gfxDrawBox(pxL, gy + 1.6f, zMouth, 0.42f, 3.2f, 0.42f, WR, WG, WB, false);
    gfxDrawBox(pxR, gy + 1.6f, zMouth, 0.42f, 3.2f, 0.42f, WR, WG, WB, false);
    /* 横梁 */
    gfxDrawBox((pxL + pxR) * 0.5f, gy + 3.35f, zMouth, pxR - pxL + 0.6f, 0.38f, 0.40f, WR, WG, WB, false);
    /* 斜撑（让门架不像两根孤立的柱子） */
    gfxDrawBox(pxL + 0.8f, gy + 2.85f, zMouth, 1.8f, 0.20f, 0.22f, WR * 0.9f, WG * 0.9f, WB * 0.9f, false);
    gfxDrawBox(pxR - 0.8f, gy + 2.85f, zMouth, 1.8f, 0.20f, 0.22f, WR * 0.9f, WG * 0.9f, WB * 0.9f, false);
    /* 吊灯：绳 + 灯罩 + 灯泡 */
    lx = (pxL + pxR) * 0.5f;
    gfxDrawBox(lx, gy + 3.02f, zMouth, 0.08f, 0.45f, 0.08f, 0.18f, 0.16f, 0.14f, false);
    gfxDrawBox(lx, gy + 2.78f, zMouth, 0.62f, 0.16f, 0.62f, 0.30f, 0.28f, 0.24f, false);
    gfxDrawBox(lx, gy + 2.66f, zMouth, 0.34f, 0.20f, 0.34f, 1.00f, 0.80f, 0.48f, true);

    /* 货箱堆在陈铎脚边 */
    nx = (float)cx + NPC_DX; nz = (float)cz + NPC_DZ;
    gfxDrawBox(nx + 1.5f, gy + 0.36f, nz + 1.1f, 0.72f, 0.72f, 0.72f, WR, WG, WB, false);
    gfxDrawBox(nx + 1.5f, gy + 1.02f, nz + 1.1f, 0.58f, 0.58f, 0.58f, WR * 0.92f, WG * 0.92f, WB * 0.92f, false);
    gfxDrawBox(nx + 1.5f, gy + 0.30f, nz - 0.1f, 0.60f, 0.60f, 0.60f, WR * 1.05f, WG * 1.05f, WB * 1.05f, false);

    /* 台阶侧壁小灯：从广场平视时，45° 楼梯的踏面被透视压成一条线，
     * 看上去就是"门架后面一堵石墙"。沿梯挂两盏，用光点把下落方向标出来。 */
    for (i = 2; i <= 5; i += 3) {
        int zs = (cz - 3) - i;
        float fy = (float)(g_campY - 1 - i);
        float zc = (float)zs + 0.5f;
        gfxDrawBox((float)(cx + 2) - 0.10f, fy + 1.15f, zc, 0.14f, 0.30f, 0.30f, 1.00f, 0.74f, 0.40f, true);
        gfxDrawBox((float)(cx - 1) + 0.10f, fy + 1.15f, zc, 0.14f, 0.30f, 0.30f, 1.00f, 0.74f, 0.40f, true);
    }

    /* 灯柱：给广场另一侧一个光源，否则背对井口就是纯黑 */
    sxp = (float)cx - 3.6f; szp = (float)cz + 3.2f;
    gfxDrawBox(sxp, gy + 1.15f, szp, 0.16f, 2.3f, 0.16f, 0.20f, 0.20f, 0.22f, false);
    gfxDrawBox(sxp, gy + 2.36f, szp, 0.42f, 0.16f, 0.42f, 0.26f, 0.25f, 0.24f, false);
    gfxDrawBox(sxp, gy + 2.24f, szp, 0.28f, 0.16f, 0.28f, 1.00f, 0.78f, 0.46f, true);
}

static void drawNpc(void)
{
    Vec3 npc = v3((float)WX * 0.5f + NPC_DX, (float)g_campY, (float)WZ * 0.5f + NPC_DZ);
    float t = (float)GetTickCount() * 0.001f;
    float a = 0.35f + 0.12f * sinf(t * 1.7f);
    float x = npc.x, y = npc.y, z = npc.z;
    int side;
    float hx, hy, hz, hr;

    /* 全息备份：半透明青色人体 */
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);      /* 否则会被乘上图集 (0,0) 的纯黑，整只人直接看不见 */
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.35f, 0.95f, 1.0f, a);
    glBegin(GL_QUADS);
    for (side = 0; side < 4; side++) {
        float nnx = (side == 0) ? 1.0f : (side == 1 ? -1.0f : 0.0f);
        float nnz = (side == 2) ? 1.0f : (side == 3 ? -1.0f : 0.0f);
        float px = nnx * 0.22f, pz = nnz * 0.22f;
        glNormal3f(nnx, 0, nnz);
        glVertex3f(x + px - nnz * 0.18f, y + 0.75f, z + pz + nnx * 0.18f);
        glVertex3f(x + px + nnz * 0.18f, y + 0.75f, z + pz - nnx * 0.18f);
        glVertex3f(x + px + nnz * 0.18f, y + 1.62f, z + pz - nnx * 0.18f);
        glVertex3f(x + px - nnz * 0.18f, y + 1.62f, z + pz + nnx * 0.18f);
    }
    glEnd();
    glColor4f(0.45f, 1.0f, 1.0f, CMIN(1.0f, a + 0.25f));
    glBegin(GL_QUADS);
    hx = x; hy = y + 1.74f; hz = z; hr = 0.15f;
    glVertex3f(hx - hr, hy, hz - hr); glVertex3f(hx + hr, hy, hz - hr);
    glVertex3f(hx + hr, hy + hr * 2, hz - hr); glVertex3f(hx - hr, hy + hr * 2, hz - hr);
    glVertex3f(hx - hr, hy, hz + hr); glVertex3f(hx + hr, hy, hz + hr);
    glVertex3f(hx + hr, hy + hr * 2, hz + hr); glVertex3f(hx - hr, hy + hr * 2, hz + hr);
    glEnd();
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_LIGHTING);
}

void gameDraw(void)
{
    float bobAmp = (vlen(v3(G.vel.x, 0, G.vel.z)) > 0.5f && G.onGround) ? 0.030f : 0.007f;
    float sx = 0, sy = 0;
    Vec3 cam;
    int i;

    if (G.shake > 0.002f) {
        sx = (frand() - 0.5f) * G.shake;
        sy = (frand() - 0.5f) * G.shake;
    }
    cam = v3(G.pos.x + sx, G.pos.y + EYE + sinf(G.bobT) * bobAmp + sy, G.pos.z);

    gfxBeginWorld(g_winW, g_winH, cam, G.yaw, G.pitch);
    {
        /* 四盏固定光源：井口吊灯 / 广场灯柱 / 井底应急灯 / 机身补光 */
        float gy = (float)g_campY, zMouth = (float)(WZ / 2 - 3) + 0.5f;
        gfxPointLight(0, (float)WX * 0.5f, gy + 2.62f, zMouth, 1.00f, 0.82f, 0.52f, 15.0f);
        gfxPointLight(1, (float)WX * 0.5f - 3.6f, gy + 2.20f, (float)WZ * 0.5f + 3.2f, 1.00f, 0.76f, 0.44f, 11.0f);
        gfxPointLight(2, (float)g_entrX + 0.5f, (float)g_entrY + 2.9f, (float)g_entrZ + 2.5f, 0.40f, 0.90f, 1.00f, 10.0f);
        /* 机身补光：ARC-7 自己的肩灯。只照身边 5~6 m，
         * 作用不是"照明"而是让贴身的东西（怪、脚下的坎）有轮廓。 */
        gfxPointLight(3, cam.x, cam.y + 0.15f, cam.z, 0.50f, 0.56f, 0.66f, 6.5f);
    }
    gfxDrawSky();

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    meshDrawLit();

    /* 自发光方块：关灯只留自身亮度 */
    glDisable(GL_LIGHTING);
    glEnable(GL_TEXTURE_2D);
    meshDrawGlow();
    glEnable(GL_LIGHTING);

    /* 目标高亮 */
    if (G.hasTarget && g_state == 1) {
        float d = vlen(sub(v3((float)G.tgtX + 0.5f, (float)G.tgtY + 0.5f, (float)G.tgtZ + 0.5f), cam));
        if (d > 1.3f) gfxDrawHighlight(G.tgtX, G.tgtY, G.tgtZ, 0.55f);
    }

    drawEnemies();
    drawCamp();
    if (g_state == 1 || g_state == 3) drawNpc();

    /* 粒子 */
    for (i = 0; i < G.particleCount; i++) {
        Particle* p = &G.particles[i];
        float a = p->life / p->maxLife;
        float k = 0.35f + 0.65f * a;              /* 别用 a 直接乘：快熄灭时会变成纯黑小块 */
        float sz = p->size * (0.45f + 0.55f * a);
        gfxDrawBox(p->p.x, p->p.y, p->p.z, sz, sz, sz, p->r * k, p->g * k, p->b * k, true);
    }
    glEnable(GL_LIGHTING);

    /* 机械臂：只在正常游玩时出现（标题/物资仓/结算都不该有） */
    if (g_state == 1) gfxDrawArm(g_digging ? (0.55f + 0.45f * G.drillKick) : 0.0f, G.playTime);
}

/* ---------------- 输入 ---------------- */
void inputKey(int vk, bool down)
{
    if (vk >= 0 && vk < 512) g_keys[vk] = down;
    if (!down) return;

    if (g_state == 0) {
        if (vk == VK_RETURN || vk == VK_SPACE) { g_state = 1; }
        return;
    }
    if (g_state == 5 || g_state == 6) {
        if (vk == 'R') { gameInit(); g_state = 0; }
        return;
    }
    if (g_state == 3) {              /* 物资仓 */
        if (vk == 'B' || vk == VK_ESCAPE) g_state = 1;
        if (vk == 'E' && G.inventory[ENERGY] > 0) {
            if (G.energy >= G.maxEnergy - 0.5f) { flashHint("能量仓已满 · 别浪费晶体"); }
            else {
                char buf[96];
                float before = G.energy;
                G.inventory[ENERGY]--;
                G.energy = CMIN(G.maxEnergy, G.energy + 46.0f);
                snprintf(buf, sizeof(buf), "晶体充能 +%d · 剩余 %d", (int)(G.energy - before), G.inventory[ENERGY]);
                flashHint(buf);
            }
        }
        return;
    }
    if (g_state == 2) {              /* 对话 */
        if (vk == 'E' || vk == VK_SPACE || vk == VK_RETURN) {
            if (G.npcDone) { g_state = 1; return; }
            G.dlgIdx++;
            if (G.dlgIdx >= DIALOG_N) { G.npcDone = true; g_state = 1; }
        }
        return;
    }
    if (g_state == 4) {              /* 暂停 */
        if (vk == VK_ESCAPE || vk == VK_RETURN) g_state = 1;
        return;
    }
    /* 游戏内 */
    if (vk == VK_ESCAPE) { g_state = 4; return; }
    if (vk == 'B') { g_state = 3; return; }
    if (vk == 'E') {
        if (G.npcNear && !G.npcDone) { g_state = 2; G.dlgIdx = 0; }
        else if (G.npcNear) { flashHint("台阶就在我身后。灯只照前方十几米，剩下的靠你手里的钻头。"); }
        return;
    }
    if (vk == '1') applyModule(1);
    if (vk == '2') applyModule(2);
    if (vk == '3') applyModule(3);
}

void inputMouseDown(int button, bool down)
{
    if (button == 0) g_digging = down;
}

void inputMouseMove(float dx, float dy)
{
    if (g_state != 1) return;
    G.yaw -= dx * 0.0022f;
    G.pitch -= dy * 0.0022f;
    if (G.pitch > 1.45f) G.pitch = 1.45f;
    if (G.pitch < -1.45f) G.pitch = -1.45f;
}

void inputMouseWheel(float d) { (void)d; }

void inputFocusLost(void)
{
    g_digging = false;
    memset(g_keys, 0, sizeof(g_keys));
    /* 截图/自动演示时窗口必然失焦，别让"失焦自动暂停"把画面停在暂停页 */
    if (g_state == 1 && !g_shotMode) g_state = 4;
}

bool gameWantsMouseCapture(void) { return g_state == 1; }

const char* gameDialogLine(int idx)
{
    if (idx < 0 || idx >= DIALOG_N) return DIALOG[DIALOG_N - 1];
    return DIALOG[idx];
}

int gameDialogCount(void) { return DIALOG_N; }

/* 调试用：把挖掘相关的内部状态打出来（发布版可删） */
void gameDebugDump(void)
{
    int i;
    printf("[DBG] t=%.2f state=%d digging=%d hasTarget=%d tgt=(%d,%d,%d) type=%d hard=%.2f prog=%.3f energy=%.1f\n",
           G.playTime, g_state, (int)g_digging, (int)G.hasTarget, G.tgtX, G.tgtY, G.tgtZ, G.tgtType,
           hardnessOf(G.tgtType), G.tgtProg, G.energy);
    for (i = 0; i < G.enemyCount && i < 4; i++) {
        const Enemy* e = &G.enemies[i];
        printf("[ENM] #%d kind=%d pos=(%.1f,%.1f,%.1f) hp=%.0f alive=%d d=%.1f\n", i, e->kind,
               e->pos.x, e->pos.y, e->pos.z, e->hp, (int)e->alive,
               vlen(sub(e->pos, G.pos)));
    }
}
