// Enemy behaviour: perception, flow-field chasing, attacks, damage and death.
#include "Game.h"

#include <algorithm>

namespace {
const char* const kKillQuips[] = {"Respawn THAT.", "You just got downsampled.", "Pixelated!",
                                  "Should've stayed in your low-res galaxy.", "Crunchy.",
                                  "That's gonna leave a polygon.", "Ctrl-Alt-DEFEATED.", "Frame dropped."};
const char* const kMultiQuips[] = {"Combo breaker!", "Now THAT'S a frame rate drop!", "Two for one. I love a sale."};

Vector3 EnemyEye(const Enemy& e) {
    if (e.type == EN_DRONE) return e.pos;
    if (e.type == EN_CORE) return V3(e.pos.x, e.pos.y + 3.2f, e.pos.z);
    return V3(e.pos.x, e.pos.y + e.height * 0.85f, e.pos.z);
}
Vector3 EnemyMuzzle(const Enemy& e) {
    Vector3 f = V3(sinf(e.yaw), 0, cosf(e.yaw));
    Vector3 r = V3(-f.z, 0, f.x);  // model's right hand is at -X local => world (-cos, 0, sin)
    r = V3(-cosf(e.yaw), 0, sinf(e.yaw));
    switch (e.type) {
        case EN_DRONE: return Vector3Add(e.pos, Vector3Add(Vector3Scale(f, 0.6f), V3(0, -0.3f, 0)));
        case EN_BRUTE: return Vector3Add(e.pos, Vector3Add(Vector3Add(Vector3Scale(f, 1.3f), Vector3Scale(r, 0.75f)), V3(0, 1.85f, 0)));
        case EN_WARLORD: return Vector3Add(e.pos, Vector3Add(Vector3Scale(f, 2.8f), V3(0, 3.4f, 0)));
        case EN_CORE: return Vector3Add(e.pos, V3(0, 3.2f, 0));
        default: return Vector3Add(e.pos, Vector3Add(Vector3Add(Vector3Scale(f, 0.75f), Vector3Scale(r, 0.33f)), V3(0, 1.38f, 0)));
    }
}
}  // namespace

CharPose PoseOf(const Enemy& e, float time) {
    CharPose p{};
    p.walk = e.walkPhase;
    p.walkAmt = e.walkAmt;
    p.aim = e.aim;
    p.death = e.state == AI_DEAD ? e.deathT : 0.0f;
    p.time = time + e.hover * 3.0f;
    p.muzzle = e.muzzle > 0 ? 1.0f : 0.0f;
    p.pain = e.state == AI_PAIN ? 1.0f - e.stateT / 0.3f : 0.0f;
    p.hover = e.hover;
    p.attackSwing = e.state == AI_ATTACK && e.attackKind == 1 && e.stateT > 0.3f;
    return p;
}

// ---------------------------------------------------------------------------
void Game::DamageEnemy(Enemy& e, float dmg, Vector3 dir, bool explosive) {
    if (e.state == AI_DEAD) return;
    e.hp -= dmg;
    e.hitFlash = 0.12f;
    if (!e.alerted) {
        e.alerted = true;
        e.state = AI_CHASE;
    }
    if ((e.type == EN_WARLORD || e.type == EN_CORE) && !bossAwake) bossAwake = true;
    if (e.hp <= 0) {
        e.state = AI_DEAD;
        e.deathT = 0;
        e.stateT = 0;
        player.kills++;
        multiKillCount++;
        multiKillT = 1.2f;
        bool gib = e.type == EN_DRONE || e.type == EN_CORE || (explosive && e.type != EN_WARLORD) ||
                   (-e.hp > 35 && e.type == EN_TROOPER);
        if (e.type == EN_WARLORD || e.type == EN_CORE) {
            Audio::Play(SFX_BRUTE_ROAR, 1.0f, 0.6f);
            for (int i = 0; i < 6; i++) {
                Vector3 at = Vector3Add(e.pos, V3(frand(-2, 2), frand(1, 5), frand(-2, 2)));
                Explode(at, 0, 0.1f, true);
            }
        }
        if (gib) Gib(e, dir);
        else Audio::PlayAt(SFX_ENEMY_DIE, EnemyEye(e), 1.0f, e.type == EN_BRUTE ? 0.7f : frand(0.9f, 1.15f));
        if (e.type == EN_TROOPER && frand() < 0.35f)
            pickups.push_back(Pickup{PK_BULLETS, V3(e.pos.x, level.GroundHeight(e.pos, 0.1f), e.pos.z), true, 0});
        if (multiKillCount >= 2) RandomQuip(kMultiQuips, 3, 0.7f);
        else RandomQuip(kKillQuips, 8, 0.35f);
        return;
    }
    // pain reaction
    float painChance = e.type == EN_TROOPER ? 0.6f : e.type == EN_DRONE ? 0.5f : e.type == EN_BRUTE ? 0.18f : 0.0f;
    if (e.type == EN_CORE) return;
    if (e.state != AI_ATTACK && frand() < painChance) {
        e.state = AI_PAIN;
        e.stateT = 0;
        Audio::PlayAt(SFX_ENEMY_PAIN, EnemyEye(e), 0.9f, e.type == EN_BRUTE ? 0.65f : frand(0.95f, 1.2f));
    } else if (frand() < 0.3f) {
        Audio::PlayAt(SFX_ENEMY_PAIN, EnemyEye(e), 0.6f, e.type == EN_BRUTE || e.type == EN_WARLORD ? 0.55f : 1.1f);
    }
}

void Game::Gib(Enemy& e, Vector3 dir) {
    e.gibbed = true;
    std::vector<PartRec> parts;
    g_partSink = &parts;
    DrawEnemy(e);
    g_partSink = nullptr;
    Vector3 center = V3(e.pos.x, e.type == EN_DRONE ? e.pos.y : e.pos.y + e.height * 0.5f, e.pos.z);
    dir.y = 0;
    for (auto& pr : parts) {
        if (Vector3Length(V3(pr.xf.m4, pr.xf.m5, pr.xf.m6)) > 10.0f) continue;  // skip the core's sky beam
        Vector3 p = V3(pr.xf.m12, pr.xf.m13, pr.xf.m14);
        Matrix base = pr.xf;
        base.m12 = base.m13 = base.m14 = 0;
        Vector3 out = Vector3Normalize(Vector3Subtract(p, center));
        Vector3 vel = Vector3Add(Vector3Scale(out, frand(3, 8)), Vector3Add(Vector3Scale(dir, frand(2, 6)), V3(0, frand(3, 7), 0)));
        Vector3 axis = Vector3Normalize(V3(frand(-1, 1), frand(-1, 1), frand(-1, 1)));
        float sx = Vector3Length(V3(base.m0, base.m1, base.m2));
        float sy = Vector3Length(V3(base.m4, base.m5, base.m6));
        float sz = Vector3Length(V3(base.m8, base.m9, base.m10));
        float rad = fminf(fminf(sx, sy), sz) * 0.5f;
        if (pr.mesh == MS_SPHERE) rad *= 2.0f;
        debris.push_back(Debris{pr.mesh, pr.tex, pr.color, base, p, vel, axis, 0, frand(4, 14), frand(7, 11), pr.emissive,
                                Clamp(rad, 0.03f, 0.5f)});
    }
    bool robot = e.type == EN_DRONE || e.type == EN_CORE;
    Color blood = robot ? Color{255, 200, 80, 255} : Color{90, 220, 40, 255};
    SpawnBlood(center, robot ? 0 : 40, blood);
    SpawnParticles(PT_SPARK, center, robot ? 25 : 6, 8, Color{255, 220, 120, 255}, 0.5f, 0.06f);
    if (robot) {
        SpawnParticles(PT_FIRE, center, 20, 5, Color{255, 160, 40, 255}, 0.4f, 0.3f);
        SpawnParticles(PT_SMOKE, center, 8, 2, Color{60, 60, 60, 200}, 1.2f, 0.4f);
        AddLight(center, V3(2.5f, 1.6f, 0.6f), 10, 0.3f);
        Audio::PlayAt(SFX_EXPLODE, center, 0.7f, 1.4f);
    } else {
        Audio::PlayAt(SFX_GIB, center, 1.0f, frand(0.9f, 1.1f));
    }
}

// ---------------------------------------------------------------------------
void Game::UpdateEnemies(float dt) {
    flowT -= dt;
    if (flowT <= 0) {
        flowT = 0.3f;
        int px = Level::Cell(player.pos.x), pz = Level::Cell(player.pos.z);
        level.BuildFlow(px, pz, false, flowGround);
        level.BuildFlow(px, pz, true, flowAir);
    }
    // index loop: the warlord may summon (push_back) during the update
    for (size_t i = 0; i < enemies.size(); i++) UpdateEnemy(enemies[i], dt);
}

void Game::UpdateEnemy(Enemy& e, float dt) {
    e.hitFlash = fmaxf(0, e.hitFlash - dt);
    e.muzzle = fmaxf(0, e.muzzle - dt);
    e.hover += dt * 2.0f;
    if (e.state == AI_DEAD) {
        e.deathT = fminf(1.0f, e.deathT + dt * (e.type == EN_WARLORD ? 0.6f : 2.0f));
        e.walkAmt = 0;
        return;
    }
    e.stateT += dt;
    e.attackCd -= dt;

    const bool flyer = e.type == EN_DRONE;
    Vector3 target = player.eye();
    Vector3 toP = Vector3Subtract(target, e.pos);
    float distH = sqrtf(toP.x * toP.x + toP.z * toP.z);
    float yawToP = atan2f(toP.x, toP.z);

    // perception (throttled)
    e.thinkT -= dt;
    if (e.thinkT <= 0) {
        e.thinkT = 0.15f + frand(0, 0.1f);
        e.sees = !player.dead && distH < 60 && level.LineOfSight(EnemyEye(e), target);
        if (e.sees) e.seeT = 0;
        if (e.state == AI_IDLE && e.sees) {
            float facing = e.type == EN_CORE ? 1.0f : cosf(AngleWrap(yawToP - e.yaw));
            if (facing > 0.2f || distH < 10 || e.alerted) {
                e.alerted = true;
                e.state = AI_CHASE;
                e.stateT = 0;
                if (e.type == EN_BRUTE || e.type == EN_WARLORD)
                    Audio::PlayAt(SFX_BRUTE_ROAR, EnemyEye(e), 1.0f, e.type == EN_WARLORD ? 0.6f : 0.9f);
                else Audio::PlayAt(SFX_ALERT, EnemyEye(e), 0.8f, flyer ? 1.6f : frand(0.9f, 1.1f));
                if (e.type == EN_CORE && !bossAwake) {
                    bossAwake = true;
                    Quip("A giant glowing weak spot. Classic.", true);
                }
                if (e.type == EN_WARLORD && !bossAwake) {
                    bossAwake = true;
                    Quip(frand() < 0.5f ? "Big guy. Big target." : "You're gonna need a bigger polygon budget.", true);
                }
            }
        }
    }
    e.seeT += dt;

    if (e.type == EN_CORE) {
        UpdateCore(e, dt);
        return;
    }

    // knockback
    if (Vector3Length(e.knock) > 0.05f) {
        level.MoveBox(e.pos, e.radius, e.knock.x * dt, e.knock.z * dt, 0.4f);
        e.knock = Vector3Scale(e.knock, 1.0f - fminf(1.0f, dt * 6.0f));
    }

    Vector3 moveDir{0, 0, 0};
    float speed = e.speed;
    switch (e.state) {
        case AI_IDLE:
            e.aim = Approach(e.aim, 0, dt * 3);
            if (e.alerted) e.state = AI_CHASE;
            break;
        case AI_PAIN:
            e.aim = Approach(e.aim, 0, dt * 4);
            if (e.stateT > 0.3f) { e.state = AI_CHASE; e.stateT = 0; }
            break;
        case AI_CHASE: {
            e.aim = Approach(e.aim, 0, dt * 3);
            if (player.dead) break;
            float range = e.type == EN_TROOPER ? 32.0f : e.type == EN_DRONE ? 26.0f : 40.0f;
            if (e.sees && e.attackCd <= 0 && distH < range) {
                e.state = AI_ATTACK;
                e.stateT = 0;
                e.burst = 0;
                e.burstT = 0;
                if (e.type == EN_BRUTE) e.attackKind = distH < 3.2f ? 1 : 0;
                else if (e.type == EN_WARLORD) {
                    int drones = 0;
                    for (auto& o : enemies) if (o.type == EN_DRONE && o.state != AI_DEAD) drones++;
                    if (distH < 6.0f) e.attackKind = 3;
                    else if (e.hp < e.maxHp * 0.7f && drones < 4 && frand() < 0.3f) e.attackKind = 2;
                    else e.attackKind = frand() < 0.5f ? 0 : 1;
                }
                break;
            }
            float desired = e.type == EN_TROOPER ? 9.0f : e.type == EN_DRONE ? 7.0f : e.type == EN_WARLORD ? 7.0f : 2.0f;
            if (e.sees && distH < desired) {
                // strafe around the player
                e.strafeT -= dt;
                if (e.strafeT <= 0) { e.strafeT = frand(0.8f, 2.0f); e.strafe = -e.strafe; }
                Vector3 side = V3(cosf(yawToP) * e.strafe, 0, -sinf(yawToP) * e.strafe);
                moveDir = side;
                speed *= 0.7f;
            } else if (e.sees && distH < 25) {
                moveDir = Vector3Normalize(V3(toP.x, 0, toP.z));
            } else {
                // follow the BFS flow field toward the player
                const std::vector<int>& flow = flyer ? flowAir : flowGround;
                int cx = Level::Cell(e.pos.x), cz = Level::Cell(e.pos.z);
                if (!flow.empty() && level.In(cx, cz)) {
                    int best = flow[cz * level.w + cx], bx = cx, bz = cz;
                    const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
                    for (int k = 0; k < 4; k++) {
                        int nx = cx + dx[k], nz = cz + dz[k];
                        if (!level.In(nx, nz)) continue;
                        int v = flow[nz * level.w + nx];
                        if (v < best) { best = v; bx = nx; bz = nz; }
                    }
                    if (best >= 9999) { e.alerted = e.seeT < 8; break; }  // unreachable: wait
                    Vector3 c = Level::Center(bx, bz);
                    if (bx == cx && bz == cz) c = target;
                    moveDir = Vector3Normalize(V3(c.x - e.pos.x, 0, c.z - e.pos.z));
                    int d = level.DoorAt(bx, bz);
                    if (d >= 0 && !level.doors[d].secret && level.doors[d].key == KEY_NONE) level.doors[d].wantOpen = true;
                }
            }
            break;
        }
        case AI_ATTACK: {
            size_t before = enemies.size();
            EnemyAttack(e);
            if (enemies.size() != before) return;  // summoned: `e` may have moved
            break;
        }
        default: break;
    }

    // ground enemies posted on tall pillars act as snipers: they never step off
    if (!flyer) {
        const Tile& here = level.At(Level::Cell(e.pos.x), Level::Cell(e.pos.z));
        if (here.kind == TK_CRATE && here.floorH > 2.5f) moveDir = Vector3{0, 0, 0};
    }

    // separation from other enemies
    for (auto& o : enemies) {
        if (&o == &e || o.state == AI_DEAD || (o.type == EN_DRONE) != flyer) continue;
        float dx = e.pos.x - o.pos.x, dz = e.pos.z - o.pos.z;
        float d2 = dx * dx + dz * dz, minD = e.radius + o.radius;
        if (d2 < minD * minD && d2 > 1e-5f) {
            float d = sqrtf(d2);
            moveDir = Vector3Add(moveDir, V3(dx / d * 0.8f, 0, dz / d * 0.8f));
        }
    }
    // don't walk into the player
    if (distH < e.radius + 0.6f && !flyer) moveDir = Vector3Scale(Vector3Normalize(V3(-toP.x, 0, -toP.z)), 0.3f);

    float ml = Vector3Length(moveDir);
    if (ml > 0.01f) {
        if (ml > 1) moveDir = Vector3Scale(moveDir, 1.0f / ml);
        if (flyer) {
            // drones collide using the bottom of their body so they hop crates but not walls/pillars
            Vector3 feet = V3(e.pos.x, e.pos.y - 0.5f, e.pos.z);
            level.MoveBox(feet, e.radius, moveDir.x * speed * dt, moveDir.z * speed * dt, 0.0f);
            e.pos.x = feet.x;
            e.pos.z = feet.z;
        } else {
            level.MoveBox(e.pos, e.radius, moveDir.x * speed * dt, moveDir.z * speed * dt, 0.4f);
        }
        e.walkAmt = Approach(e.walkAmt, 1, dt * 5);
        e.walkPhase += speed * dt * (e.type == EN_TROOPER ? 2.4f : 1.6f);
        if (!e.sees || e.state != AI_CHASE) e.yaw = e.yaw + AngleWrap(atan2f(moveDir.x, moveDir.z) - e.yaw) * fminf(1, dt * 8);
    } else {
        e.walkAmt = Approach(e.walkAmt, 0, dt * 5);
    }
    if (e.sees && (e.state == AI_CHASE || e.state == AI_ATTACK))
        e.yaw = e.yaw + AngleWrap(yawToP - e.yaw) * fminf(1, dt * (e.type == EN_WARLORD ? 3.0f : 8.0f));

    if (flyer) {
        float top = level.IsOutdoorAt(e.pos) ? fminf(level.maxFly + 2.0f, 14.0f) : CEIL_H - 0.7f;
        float wantY = Clamp(player.pos.y + 2.4f, 1.4f, top);
        e.pos.y = Approach(e.pos.y, wantY, dt * 1.5f);
    } else {
        e.pos.y = level.GroundHeight(e.pos, e.radius * 0.5f);
    }
}

void Game::EnemyAttack(Enemy& e) {
    float dt = GetFrameTime();
    (void)dt;
    Vector3 target = player.eye();
    target.y -= 0.35f;
    auto fireAt = [&](ProjType t, Vector3 from, float speed, float dmg, float splash, float splashR, float spread) {
        Vector3 d = Vector3Normalize(Vector3Subtract(target, from));
        d = Vector3Normalize(Vector3Add(d, V3(frand(-spread, spread), frand(-spread, spread) * 0.5f, frand(-spread, spread))));
        projectiles.push_back(Projectile{t, from, Vector3Scale(d, speed), dmg, splash, splashR, false, 5.0f});
    };
    const float st = e.stateT;
    switch (e.type) {
        case EN_TROOPER: {
            e.aim = Approach(e.aim, 1, 0.05f);
            if (st > 0.4f && e.burstT <= st) {
                if (e.burst == 0) e.burst = g_rng.i(1, 3) + 1;
                if (e.burst > 1) {
                    e.burst--;
                    e.burstT = st + 0.16f;
                    Vector3 m = EnemyMuzzle(e);
                    fireAt(PJ_BOLT, m, 22.0f, 6.0f, 0, 0, 0.07f);
                    e.muzzle = 0.07f;
                    AddLight(m, V3(0.4f, 1.6f, 1.4f), 7.0f, 0.08f);
                    Audio::PlayAt(SFX_ENEMY_SHOT, m, 0.8f, frand(0.9f, 1.1f));
                    if (e.burst == 1) e.burstT = st + 0.3f;
                } else {
                    e.state = AI_CHASE;
                    e.stateT = 0;
                    e.attackCd = frand(1.4f, 2.8f);
                }
            }
            break;
        }
        case EN_DRONE: {
            if (st > 0.25f && e.burst == 0) {
                e.burst = 1;
                Vector3 m = EnemyMuzzle(e);
                fireAt(PJ_ZAP, m, 26.0f, 4.0f, 0, 0, 0.06f);
                e.muzzle = 0.06f;
                AddLight(m, V3(1.5f, 0.5f, 1.5f), 6.0f, 0.08f);
                Audio::PlayAt(SFX_DRONE_SHOT, m, 0.7f, frand(0.9f, 1.2f));
            }
            if (st > 0.5f) { e.state = AI_CHASE; e.stateT = 0; e.attackCd = frand(1.0f, 2.0f); }
            break;
        }
        case EN_BRUTE: {
            if (e.attackKind == 1) {  // punch
                if (st > 0.35f && e.burst == 0) {
                    e.burst = 1;
                    Vector3 d = Vector3Subtract(player.pos, e.pos);
                    if (sqrtf(d.x * d.x + d.z * d.z) < 3.4f) {
                        DamagePlayer(22, e.pos);
                        Vector3 push = Vector3Normalize(V3(d.x, 0, d.z));
                        player.vel = Vector3Add(player.vel, Vector3Scale(push, 9));
                        Audio::Play(SFX_PUNCH, 1.0f, 0.6f);
                    }
                }
                if (st > 0.8f) { e.state = AI_CHASE; e.stateT = 0; e.attackCd = frand(0.8f, 1.5f); }
            } else {
                e.aim = Approach(e.aim, 1, 0.05f);
                if (st > 0.5f && e.burstT <= st && e.burst < 3) {
                    e.burst++;
                    e.burstT = st + 0.28f;
                    Vector3 m = EnemyMuzzle(e);
                    fireAt(PJ_FIREBALL, m, 15.0f, 8.0f, 12.0f, 2.2f, 0.08f);
                    e.muzzle = 0.12f;
                    AddLight(m, V3(2.0f, 0.6f, 2.0f), 8.0f, 0.12f);
                    Audio::PlayAt(SFX_ROCKET, m, 0.9f, 0.7f);
                }
                if (st > 1.6f) { e.state = AI_CHASE; e.stateT = 0; e.attackCd = frand(2.4f, 3.6f); }
            }
            break;
        }
        case EN_CORE: break;
        case EN_WARLORD: {
            e.aim = Approach(e.aim, 1, 0.04f);
            Vector3 m = EnemyMuzzle(e);
            if (e.attackKind == 0) {  // rocket barrage
                if (st > 0.6f && e.burstT <= st && e.burst < 6) {
                    e.burst++;
                    e.burstT = st + 0.18f;
                    fireAt(PJ_ROCKET, m, 19.0f, 15.0f, 28.0f, 3.2f, 0.12f);
                    e.muzzle = 0.1f;
                    AddLight(m, V3(2.5f, 1.4f, 0.5f), 12.0f, 0.1f);
                    Audio::PlayAt(SFX_ROCKET, m, 1.0f, 0.8f);
                }
                if (st > 2.0f) { e.state = AI_CHASE; e.stateT = 0; e.attackCd = frand(1.2f, 2.2f); }
            } else if (e.attackKind == 1) {  // plasma fan
                if (st > 0.5f && e.burstT <= st && e.burst < 18) {
                    e.burst++;
                    e.burstT = st + 0.06f;
                    float a = (e.burst - 9) * 0.06f;
                    Vector3 d = Vector3Normalize(Vector3Subtract(target, m));
                    Vector3 rd = V3(d.x * cosf(a) + d.z * sinf(a), d.y, -d.x * sinf(a) + d.z * cosf(a));
                    projectiles.push_back(Projectile{PJ_BOLT, m, Vector3Scale(rd, 26.0f), 8.0f, 0, 0, false, 5.0f});
                    e.muzzle = 0.05f;
                    if (e.burst % 3 == 0) Audio::PlayAt(SFX_ENEMY_SHOT, m, 1.0f, 0.7f);
                }
                if (st > 2.0f) { e.state = AI_CHASE; e.stateT = 0; e.attackCd = frand(1.0f, 2.0f); }
            } else if (e.attackKind == 2) {  // summon drones
                if (st > 0.8f && e.burst == 0) {
                    e.burst = 1;
                    Audio::PlayAt(SFX_BRUTE_ROAR, m, 1.0f, 0.5f);
                    Message("The Warlord summons drones!");
                    for (int i = 0; i < 2; i++) {
                        float a = e.yaw + (i == 0 ? 1.4f : -1.4f);
                        Vector3 p = Vector3Add(e.pos, V3(sinf(a) * 3, 3.0f, cosf(a) * 3));
                        if (level.Blocks(Level::Cell(p.x), Level::Cell(p.z), 3, 0)) p = V3(e.pos.x, 3.5f, e.pos.z);
                        SpawnParticles(PT_GLOW, p, 20, 3, Color{255, 80, 255, 255}, 0.6f, 0.15f);
                        SpawnEnemy(EN_DRONE, p, true);
                        enemiesTotal++;
                    }
                    return;  // `e` may be invalid after push_back
                }
                if (st > 1.4f) { e.state = AI_CHASE; e.stateT = 0; e.attackCd = 1.0f; }
            } else {  // stomp shockwave
                if (st > 0.6f && e.burst == 0) {
                    e.burst = 1;
                    Vector3 at = V3(e.pos.x, 0.3f, e.pos.z);
                    SpawnParticles(PT_SMOKE, at, 30, 6, Color{120, 100, 90, 200}, 1.0f, 0.5f);
                    Audio::PlayAt(SFX_EXPLODE, at, 1.0f, 0.6f);
                    player.shake = 1.5f;
                    Vector3 d = Vector3Subtract(player.pos, e.pos);
                    float dist = sqrtf(d.x * d.x + d.z * d.z);
                    if (dist < 8 && player.onGround) {
                        DamagePlayer(25 * (1 - dist / 8) + 8, e.pos);
                        Vector3 push = Vector3Normalize(V3(d.x, 0, d.z));
                        player.vel = Vector3Add(player.vel, Vector3Scale(push, 14));
                        player.velY = 5;
                        player.onGround = false;
                    }
                }
                if (st > 1.2f) { e.state = AI_CHASE; e.stateT = 0; e.attackCd = frand(0.8f, 1.6f); }
            }
            break;
        }
    }
}

// The mothership core: stationary, sprays plasma rings and calls in drones.
void Game::UpdateCore(Enemy& e, float dt) {
    e.hover += dt;
    if (!e.alerted || player.dead) return;
    e.burstT -= dt;
    Vector3 m = EnemyMuzzle(e);
    if (e.burst > 0 && e.burstT <= 0) {
        // one wave of a ring burst, aimed around the player
        e.burst--;
        e.burstT = 0.22f;
        Vector3 d = Vector3Normalize(Vector3Subtract(player.eye(), m));
        for (int k = -3; k <= 3; k++) {
            float a = k * 0.16f + (e.burst % 2 ? 0.08f : 0.0f);
            Vector3 rd = V3(d.x * cosf(a) + d.z * sinf(a), d.y, -d.x * sinf(a) + d.z * cosf(a));
            projectiles.push_back(Projectile{PJ_ZAP, Vector3Add(m, Vector3Scale(rd, 2.0f)), Vector3Scale(rd, 19.0f), 6.0f, 0, 0, false, 5.0f});
        }
        e.muzzle = 0.1f;
        AddLight(m, V3(2.0f, 0.5f, 2.0f), 14.0f, 0.15f);
        Audio::PlayAt(SFX_DRONE_SHOT, m, 1.0f, 0.6f);
    }
    if (e.attackCd > 0 || e.burst > 0) return;
    e.attackKind++;
    int drones = 0;
    for (auto& o : enemies) if (o.type == EN_DRONE && o.state != AI_DEAD) drones++;
    if (e.attackKind % 3 == 0 && drones < 5) {
        e.attackCd = 2.5f;
        Audio::PlayAt(SFX_ALERT, m, 1.0f, 0.5f);
        Message("The core launches defence drones!");
        Vector3 spots[2] = {V3(e.pos.x + 3.0f, 6.0f, e.pos.z), V3(e.pos.x - 3.0f, 6.0f, e.pos.z)};
        Vector3 core = e.pos;
        for (auto& p : spots) {
            SpawnParticles(PT_GLOW, p, 20, 3, Color{255, 80, 255, 255}, 0.6f, 0.15f);
            SpawnEnemy(EN_DRONE, p, true);
            enemiesTotal++;
        }
        (void)core;
        return;  // `e` may have moved in memory
    }
    if (e.sees) {
        e.burst = 4;
        e.burstT = 0.0f;
        e.attackCd = frand(2.2f, 3.2f);
    } else {
        e.attackCd = 0.5f;
    }
}
