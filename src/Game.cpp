// Core gameplay: level setup, player movement, weapons, projectiles, pickups, effects.
#include "Game.h"

#include <algorithm>

const WeaponDef kWeapons[WP_COUNT] = {
    {"MIGHTY FIST", AM_NONE, 0.42f, 0},
    {"PIXEL BLASTER", AM_BULLETS, 0.2f, 1},
    {"SCATTER CANNON", AM_SHELLS, 0.95f, 1},
    {"BUZZ MINIGUN", AM_BULLETS, 0.065f, 1},
    {"MEGA-BYTE LAUNCHER", AM_ROCKETS, 0.85f, 1},
};
const int kAmmoMax[AM_COUNT] = {300, 50, 30};

namespace Quips {
const char* const kStart[] = {"Hail to the pixel, baby.", "These aliens picked the wrong block.",
                              "Time to render some justice."};
const char* const kKill[] = {"Respawn THAT.", "You just got downsampled.", "Pixelated!",
                             "Should've stayed in your low-res galaxy.", "Crunchy.",
                             "That's gonna leave a polygon.", "Ctrl-Alt-DEFEATED.", "Frame dropped."};
const char* const kMulti[] = {"Combo breaker!", "Now THAT'S a frame rate drop!", "Two for one. I love a sale."};
const char* const kWeapon[] = {"Now we're talking.", "Big gun. Bigger attitude.", "Say hello to my 8-bit friend."};
const char* const kHeal[] = {"Ahh. Much better.", "Health? Don't mind if I do."};
const char* const kSecret[] = {"Nothing stays hidden from me.", "A hidden stash. Sweet."};
const char* const kIdle[] = {"I've got pixels to push here.", "Waiting for a loading screen?", "Somebody call the aliens. I'm bored."};
const char* const kHurt[] = {"Ow, my textures!", "Hey! Watch the hair!", "That one's gonna leave a mark."};
const char* const kBoss[] = {"Big guy. Big target.", "You're gonna need a bigger polygon budget."};
}  // namespace Quips

// ---------------------------------------------------------------------------
bool Game::LoadLevel(int index, const std::string& dir, const Player* carry) {
    Unload();
    levelIndex = index;
    std::string path = dir + "/level" + std::to_string(index + 1) + ".txt";
    if (!level.Load(path)) return false;

    Player fresh;
    if (carry) {
        fresh = *carry;
        fresh.keys[1] = fresh.keys[2] = fresh.keys[3] = false;
        fresh.kills = fresh.secrets = 0;
        fresh.dead = false;
        fresh.vel = Vector3{};
        fresh.velY = 0;
        fresh.pendingWeapon = -1;
        fresh.switchT = 0;
    }
    player = fresh;
    player.pos = level.playerStart;
    player.yaw = level.playerYaw;
    player.pitch = 0;

    enemiesTotal = 0;
    enemies.reserve(256);
    for (auto& s : level.spawns) {
        Vector3 c = Level::Center(s.x, s.z);
        c.y = level.At(s.x, s.z).kind == TK_CRATE ? level.At(s.x, s.z).floorH : 0.0f;
        auto pick = [&](PickupType t) { pickups.push_back(Pickup{t, c, true, frand(0, 6.28f)}); };
        switch (s.ch) {
            case 'g': SpawnEnemy(EN_TROOPER, c, false); break;
            case 'u': SpawnEnemy(EN_BRUTE, c, false); break;
            case 'd': SpawnEnemy(EN_DRONE, c, false); break;
            case 'W': SpawnEnemy(EN_WARLORD, c, false); break;
            case 'Q': SpawnEnemy(EN_CORE, c, false); break;
            case 'J': pick(PK_JETPACK); break;
            case 'x': barrels.push_back(Barrel{c}); break;
            case 'H': pick(PK_HEALTH); break;
            case '+': pick(PK_MEDKIT); break;
            case 'O': pick(PK_OVERCHARGE); break;
            case 'A': pick(PK_ARMOR); break;
            case 'a': pick(PK_BULLETS); break;
            case 'e': pick(PK_SHELLS); break;
            case 'o': pick(PK_ROCKETS); break;
            case '3': pick(PK_SHOTGUN); break;
            case '4': pick(PK_MINIGUN); break;
            case '5': pick(PK_LAUNCHER); break;
            case 'r': pick(PK_KEY_RED); break;
            case 'b': pick(PK_KEY_BLUE); break;
            case 'y': pick(PK_KEY_YELLOW); break;
            default: break;
        }
    }
    enemiesTotal = (int)enemies.size();
    boss = nullptr;
    for (auto& e : enemies)
        if (e.type == EN_WARLORD || e.type == EN_CORE) boss = &e;
    levelTime = 0;
    levelComplete = false;
    bossDefeated = false;
    bossAwake = false;
    flowT = 0;
    idleT = 0;
    Quip(Quips::kStart[index % 3], true);
    Audio::StartMusic(index % 2);
    UpdateCamera();
    return true;
}

void Game::Unload() {
    level.Unload();
    level = Level();
    enemies.clear();
    projectiles.clear();
    pickups.clear();
    barrels.clear();
    particles.clear();
    debris.clear();
    dlights.clear();
    decals.clear();
    messages.clear();
    boss = nullptr;
}

void Game::SpawnEnemy(EnemyType t, Vector3 pos, bool alerted) {
    Enemy e{};
    e.type = t;
    e.pos = pos;
    e.yaw = frand(0, 6.28f);
    e.alerted = alerted;
    e.state = alerted ? AI_CHASE : AI_IDLE;
    e.attackCd = frand(0.8f, 2.0f);
    e.hover = frand(0, 6.28f);
    e.strafe = frand() < 0.5f ? -1.0f : 1.0f;
    switch (t) {
        case EN_TROOPER: e.hp = 45; e.radius = 0.42f; e.height = 1.95f; e.speed = 3.8f; break;
        case EN_BRUTE: e.hp = 260; e.radius = 0.7f; e.height = 2.9f; e.speed = 2.9f; break;
        case EN_DRONE: e.hp = 35; e.radius = 0.5f; e.height = 1.0f; e.speed = 4.6f; e.pos.y = 2.3f; break;
        case EN_WARLORD: e.hp = 2600; e.radius = 1.3f; e.height = 5.3f; e.speed = 2.7f; break;
        case EN_CORE: e.hp = 2200; e.radius = 2.0f; e.height = 5.0f; e.speed = 0; e.yaw = 0; break;
    }
    e.maxHp = e.hp;
    e.summoned = alerted;
    // Keep the boss pointer valid when the vector grows.
    int bossIdx = -1;
    if (boss) bossIdx = int(boss - enemies.data());
    enemies.push_back(e);
    if (bossIdx >= 0) boss = &enemies[bossIdx];
}

// ---------------------------------------------------------------------------
void Game::Message(const std::string& s) {
    messages.push_back({s, 3.0f});
    if (messages.size() > 4) messages.erase(messages.begin());
}

void Game::Quip(const std::string& s, bool force) {
    if (!force && quipCooldown > 0) return;
    quip = s;
    quipT = 3.2f;
    quipCooldown = 6.0f;
}

void Game::RandomQuip(const char* const* list, int n, float chance) {
    if (quipCooldown > 0 || frand() > chance) return;
    Quip(list[g_rng.i(0, n - 1)]);
}

void Game::AddLight(Vector3 at, Vector3 color, float radius, float life) {
    if (dlights.size() > 48) dlights.erase(dlights.begin());
    dlights.push_back(DynLight{at, color, radius, life, life});
}

void Game::SpawnParticles(PartType t, Vector3 at, int n, float speed, Color c, float life, float size) {
    for (int i = 0; i < n; i++) {
        if (particles.size() > 1800) particles.erase(particles.begin(), particles.begin() + 200);
        Vector3 v = V3(frand(-1, 1), frand(-0.6f, 1), frand(-1, 1));
        v = Vector3Scale(Vector3Normalize(v), speed * frand(0.3f, 1.0f));
        float l = life * frand(0.6f, 1.2f);
        particles.push_back(Particle{t, at, v, l, l, size * frand(0.7f, 1.3f), c});
    }
}

void Game::SpawnBlood(Vector3 at, int n, Color c) { SpawnParticles(PT_BLOOD, at, n, 4.5f, c, 0.9f, 0.1f); }

void Game::AlertNear(Vector3 at, float radius) {
    for (auto& e : enemies) {
        if (e.state == AI_DEAD || e.alerted) continue;
        if (Vector3Distance(e.pos, at) < radius) {
            e.alerted = true;
            if (e.state == AI_IDLE) { e.state = AI_CHASE; e.stateT = 0; }
        }
    }
}

// ---------------------------------------------------------------------------
void Game::Update(float dt, bool input) {
    time += dt;
    levelTime += dt;
    quipT -= dt;
    quipCooldown -= dt;
    multiKillT -= dt;
    if (multiKillT <= 0) multiKillCount = 0;
    for (auto& m : messages) m.t -= dt;
    messages.erase(std::remove_if(messages.begin(), messages.end(), [](const HudMessage& m) { return m.t <= 0; }),
                   messages.end());

    UpdatePlayer(dt, input);
    UpdateWeapons(dt, input);
    level.UpdateDoors(
        dt,
        [&](int x, int z) {
            if (Level::Cell(player.pos.x) == x && Level::Cell(player.pos.z) == z) return true;
            for (auto& e : enemies)
                if (e.state != AI_DEAD && Level::Cell(e.pos.x) == x && Level::Cell(e.pos.z) == z) return true;
            return false;
        },
        [&](Vector3 at, bool opening) { Audio::PlayAt(SFX_DOOR, at, 0.8f, opening ? 1.0f : 0.9f); });
    UpdateEnemies(dt);
    UpdateProjectiles(dt);
    UpdatePickups(dt);
    UpdateBarrels(dt);
    UpdateEffects(dt);
    UpdateCamera();
    Audio::SetListener(player.eye(), player.yaw);

    if (boss && bossAwake && boss->state == AI_DEAD && !bossDefeated) {
        bossDefeated = true;
        Quip(boss->type == EN_CORE ? "Game over, mothership. Insert coin." : "Hail to the pixel, baby!", true);
    }
    if (bossDefeated && !levelComplete) {
        completeT += dt;
        if (completeT > 4.0f) levelComplete = true;
    }
}

void Game::UpdateCamera() {
    Vector3 eye = player.eye();
    if (player.dead) eye.y = player.pos.y + Lerp(1.62f, 0.35f, Clamp(player.deadT * 1.5f, 0, 1));
    eye.y -= player.landKick * 0.25f;
    if (player.shake > 0) {
        eye.x += frand(-1, 1) * player.shake * 0.08f;
        eye.y += frand(-1, 1) * player.shake * 0.08f;
        eye.z += frand(-1, 1) * player.shake * 0.08f;
    }
    camera.position = eye;
    Vector3 f = player.forward();
    camera.target = Vector3Add(eye, f);
    float roll = player.dead ? Clamp(player.deadT, 0, 1) * 0.5f : 0.0f;
    Vector3 right = V3(-cosf(player.yaw), 0, sinf(player.yaw));
    camera.up = Vector3Normalize(Vector3Add(V3(0, 1, 0), Vector3Scale(right, roll)));
    camera.fovy = 78.0f;
    camera.projection = CAMERA_PERSPECTIVE;
}

// ---------------------------------------------------------------------------
void Game::UpdatePlayer(float dt, bool input) {
    Player& p = player;
    p.damageFlash = fmaxf(0, p.damageFlash - dt * 1.5f);
    p.pickupFlash = fmaxf(0, p.pickupFlash - dt * 2.0f);
    p.shake = fmaxf(0, p.shake - dt * 3.0f);
    p.landKick = fmaxf(0, p.landKick - dt * 3.0f);

    if (p.dead) {
        p.deadT += dt;
        return;
    }

    Vector2 wish{0, 0};
    if (input) {
        p.yaw -= in.look.x * mouseSens;
        p.pitch -= in.look.y * mouseSens;
        p.yaw += in.turn * 2.4f * dt;
        p.pitch += in.lookUp * 1.5f * dt;
        p.pitch = Clamp(p.pitch, -1.45f, 1.45f);
        wish = in.move;
        if (in.jump && p.onGround) {
            p.velY = 6.7f;
            p.onGround = false;
        }
        if (in.use) TryUse();
    }
    // ---- jetpack: hold jump in the air to thrust
    p.jetting = input && in.jumpHeld && p.jetpack && p.fuel > 0;
    if (p.jetting) {
        p.onGround = false;
        p.velY = fminf(p.velY + 34.0f * dt, 7.5f);
        p.fuel = fmaxf(0.0f, p.fuel - 17.0f * dt);
        p.rechargeDelay = 0.7f;
        p.jetSoundT -= dt;
        if (p.jetSoundT <= 0) {
            p.jetSoundT = 0.11f;
            Audio::Play(SFX_JETPACK, 0.45f, frand(0.9f, 1.1f));
        }
        Vector3 back = V3(-sinf(p.yaw) * 0.35f, 0, -cosf(p.yaw) * 0.35f);
        for (int side = -1; side <= 1; side += 2) {
            Vector3 n = Vector3Add(p.pos, Vector3Add(back, V3(-cosf(p.yaw) * 0.18f * side, 0.7f, sinf(p.yaw) * 0.18f * side)));
            particles.push_back(Particle{PT_FIRE, n, V3(frand(-0.4f, 0.4f), -7.0f, frand(-0.4f, 0.4f)), 0.25f, 0.25f, 0.14f,
                                         Color{255, 150, 40, 255}});
            if (frand() < 0.3f)
                particles.push_back(Particle{PT_SMOKE, n, V3(frand(-0.6f, 0.6f), -2.0f, frand(-0.6f, 0.6f)), 0.9f, 0.9f,
                                             0.2f, Color{120, 120, 120, 140}});
        }
        if (dlights.empty() || dlights.back().life < 0.04f) AddLight(V3(p.pos.x, p.pos.y + 0.3f, p.pos.z), V3(1.6f, 0.9f, 0.3f), 7.0f, 0.06f);
    } else if (p.jetpack && p.onGround) {
        p.rechargeDelay -= dt;
        if (p.rechargeDelay <= 0) p.fuel = fminf(100.0f, p.fuel + 22.0f * dt);
    }

    Vector3 fwd = V3(sinf(p.yaw), 0, cosf(p.yaw));
    Vector3 right = V3(-cosf(p.yaw), 0, sinf(p.yaw));
    Vector3 wishDir = Vector3Add(Vector3Scale(fwd, wish.y), Vector3Scale(right, wish.x));
    float wl = Vector3Length(wishDir);
    if (wl > 0) wishDir = Vector3Scale(wishDir, 1.0f / wl);
    bool walk = input && in.walk;
    float speed = walk ? 4.0f : 8.5f;
    float accel = p.onGround ? 55.0f : (p.jetting ? 32.0f : 14.0f);
    Vector3 target = Vector3Scale(wishDir, speed);
    p.vel.x = Approach(p.vel.x, target.x, accel * dt);
    p.vel.z = Approach(p.vel.z, target.z, accel * dt);

    const float r = 0.4f;
    level.MoveBox(p.pos, r, p.vel.x * dt, p.vel.z * dt, 0.4f);
    // push out of living enemies & barrels
    auto pushOut = [&](Vector3 c, float rr, float h0, float h1) {
        if (p.pos.y + 1.7f < h0 || p.pos.y > h1) return;
        Vector2 d{p.pos.x - c.x, p.pos.z - c.z};
        float dist = Vector2Length(d), minD = rr + r;
        if (dist < minD && dist > 0.0001f) {
            Vector2 push = Vector2Scale(d, (minD - dist) / dist);
            level.MoveBox(p.pos, r, push.x, push.y, 0.4f);
        }
    };
    for (auto& e : enemies)
        if (e.state != AI_DEAD) pushOut(e.pos, e.radius, e.pos.y, e.pos.y + e.height);
    for (auto& b : barrels)
        if (b.alive) pushOut(b.pos, 0.45f, b.pos.y, b.pos.y + 1.2f);

    float ground = level.GroundHeight(p.pos, r);
    if (p.onGround) {
        if (p.pos.y < ground) p.pos.y = ground;  // step up
        if (p.pos.y > ground + 0.05f) p.onGround = false;
        else p.pos.y = ground;
    }
    if (!p.onGround) {
        p.velY -= 19.0f * dt;
        p.pos.y += p.velY * dt;
        if (level.UnderCeiling(p.pos) && p.pos.y + 1.8f > CEIL_H) {
            p.pos.y = CEIL_H - 1.8f;
            if (p.velY > 0) p.velY = 0;
        }
        if (p.pos.y > level.maxFly) {
            p.pos.y = level.maxFly;
            if (p.velY > 0) p.velY = 0;
        }
        if (p.pos.y <= ground) {
            if (p.velY < -7.0f) p.landKick = Clamp(-p.velY / 14.0f, 0, 1);
            p.pos.y = ground;
            p.velY = 0;
            p.onGround = true;
        }
    }

    float hs = sqrtf(p.vel.x * p.vel.x + p.vel.z * p.vel.z);
    p.bobAmt = Approach(p.bobAmt, p.onGround ? Clamp(hs / 8.5f, 0, 1) : 0, dt * 4);
    p.bobPhase += hs * dt * 1.1f;

    // toxic slime
    if (level.InSlime(p.pos)) {
        p.slimeTick -= dt;
        if (p.slimeTick <= 0) {
            p.slimeTick = 0.5f;
            DamagePlayer(5, p.pos);
        }
    } else {
        p.slimeTick = 0;
    }

    // idle chatter
    if (hs < 0.2f) idleT += dt; else idleT = 0;
    if (idleT > 25) { idleT = 0; RandomQuip(Quips::kIdle, 3); }
}

void Game::DamagePlayer(float dmg, Vector3 from) {
    Player& p = player;
    if (p.dead || p.god || levelComplete) return;
    float absorbed = fminf(p.armor, dmg * 0.5f);
    p.armor -= absorbed;
    p.health -= dmg - absorbed;
    p.damageFlash = fminf(1.0f, p.damageFlash + dmg / 30.0f + 0.2f);
    p.shake = fminf(1.5f, p.shake + dmg / 25.0f);
    Audio::Play(SFX_PLAYER_PAIN, 0.8f, frand(0.9f, 1.1f));
    if (p.health <= 0) {
        p.health = 0;
        p.dead = true;
        p.deadT = 0;
    } else if (p.health < 30 && frand() < 0.3f) {
        RandomQuip(Quips::kHurt, 3);
    }
}

// ---------------------------------------------------------------------------
// Weapons
// ---------------------------------------------------------------------------
void Game::UpdateWeapons(float dt, bool input) {
    Player& p = player;
    p.fireCd -= dt;
    p.fireAnim = fmaxf(0, p.fireAnim - dt * 4.0f);
    p.flashT = fmaxf(0, p.flashT - dt);
    if (p.dead) return;

    if (input) {
        if (in.weaponSlot >= 0 && in.weaponSlot < WP_COUNT && p.has[in.weaponSlot] && in.weaponSlot != p.weapon)
            p.pendingWeapon = in.weaponSlot;
        if (in.wheel != 0) {
            int dir = in.wheel > 0 ? -1 : 1;
            int w = p.pendingWeapon >= 0 ? p.pendingWeapon : p.weapon;
            for (int k = 0; k < WP_COUNT; k++) {
                w = (w + dir + WP_COUNT) % WP_COUNT;
                if (p.has[w]) break;
            }
            if (w != p.weapon) p.pendingWeapon = w;
        }
    }

    // lower / raise
    if (p.pendingWeapon >= 0) {
        p.switchT += dt * 5.0f;
        if (p.switchT >= 1.0f) {
            p.weapon = p.pendingWeapon;
            p.pendingWeapon = -1;
            p.spin = 0;
        }
    } else {
        p.switchT = fmaxf(0, p.switchT - dt * 5.0f);
    }

    bool trigger = input && in.fire;
    if (p.weapon == WP_MINIGUN) {
        bool wantSpin = trigger && p.switchT <= 0;
        if (wantSpin && p.spin == 0) Audio::Play(SFX_SPINUP, 0.6f);
        p.spin = Approach(p.spin, wantSpin ? 1.0f : 0.0f, dt * (wantSpin ? 2.5f : 1.2f));
        p.spinAngle += p.spin * dt * 30.0f;
    }
    if (trigger && p.fireCd <= 0 && p.switchT <= 0) {
        const WeaponDef& wd = kWeapons[p.weapon];
        if (p.weapon == WP_MINIGUN && p.spin < 0.6f) return;
        if (wd.ammo != AM_NONE && p.ammo[wd.ammo] < wd.ammoPerShot) {
            Audio::Play(SFX_EMPTY, 0.6f);
            p.fireCd = 0.3f;
            // auto switch to something with ammo
            for (int w = WP_ROCKET; w >= WP_FIST; w--) {
                const WeaponDef& d = kWeapons[w];
                if (p.has[w] && w != p.weapon && (d.ammo == AM_NONE || p.ammo[d.ammo] > 0)) {
                    p.pendingWeapon = w;
                    break;
                }
            }
            return;
        }
        if (wd.ammo != AM_NONE) p.ammo[wd.ammo] -= wd.ammoPerShot;
        p.fireCd = wd.fireDelay;
        FireWeapon();
    }
}

void Game::FireWeapon() {
    Player& p = player;
    Vector3 eye = p.eye();
    Vector3 fwd = p.forward();
    Vector3 right = V3(-cosf(p.yaw), 0, sinf(p.yaw));
    Vector3 up = Vector3CrossProduct(right, fwd);
    auto spread = [&](float s) {
        Vector3 d = Vector3Add(fwd, Vector3Add(Vector3Scale(right, frand(-s, s)), Vector3Scale(up, frand(-s, s))));
        return Vector3Normalize(d);
    };
    Vector3 muzzle = Vector3Add(eye, Vector3Add(Vector3Scale(fwd, 0.7f), Vector3Add(Vector3Scale(right, 0.2f), V3(0, -0.15f, 0))));
    p.fireAnim = 1.0f;

    switch (p.weapon) {
        case WP_FIST: {
            Audio::Play(SFX_PUNCH, 0.7f, frand(0.9f, 1.1f));
            HitScan(eye, fwd, 32.0f + frand(0, 10), 2.4f, false);
            break;
        }
        case WP_PISTOL:
            Audio::Play(SFX_PISTOL, 0.8f, frand(0.95f, 1.05f));
            HitScan(eye, spread(0.012f), 15.0f, 200.0f, true);
            p.flashT = 0.06f;
            AddLight(muzzle, V3(2.2f, 1.6f, 0.8f), 9.0f, 0.07f);
            AlertNear(p.pos, 30);
            break;
        case WP_SHOTGUN: {
            Audio::Play(SFX_SHOTGUN, 1.0f, frand(0.95f, 1.05f));
            for (int i = 0; i < 9; i++) HitScan(eye, spread(0.075f), 10.0f, 120.0f, i < 4);
            p.flashT = 0.09f;
            p.shake = fmaxf(p.shake, 0.35f);
            AddLight(muzzle, V3(2.6f, 1.8f, 0.8f), 11.0f, 0.1f);
            AlertNear(p.pos, 35);
            break;
        }
        case WP_MINIGUN:
            Audio::Play(SFX_MINIGUN, 0.7f, frand(0.9f, 1.1f));
            HitScan(eye, spread(0.035f), 10.0f, 200.0f, true);
            p.flashT = 0.04f;
            p.shake = fmaxf(p.shake, 0.15f);
            p.fireAnim = 0.5f;
            AddLight(muzzle, V3(2.2f, 1.6f, 0.8f), 9.0f, 0.05f);
            AlertNear(p.pos, 35);
            if (frand() < 0.5f) {  // shell casings
                Particle sp{PT_SHELL, Vector3Add(muzzle, Vector3Scale(fwd, -0.4f)),
                            Vector3Add(Vector3Scale(right, frand(2, 3.5f)), V3(0, frand(2, 3), 0)), 1.2f, 1.2f, 0.05f,
                            Color{230, 190, 60, 255}};
                particles.push_back(sp);
            }
            break;
        case WP_ROCKET: {
            Audio::Play(SFX_ROCKET, 0.9f);
            Projectile pr{PJ_ROCKET, muzzle, Vector3Scale(fwd, 30.0f), 90, 120, 4.5f, true, 6.0f};
            projectiles.push_back(pr);
            p.flashT = 0.08f;
            p.shake = fmaxf(p.shake, 0.3f);
            AddLight(muzzle, V3(2.6f, 1.6f, 0.6f), 10.0f, 0.12f);
            AlertNear(p.pos, 30);
            break;
        }
        default: break;
    }
    if (p.weapon == WP_SHOTGUN) {
        // delayed pump sound: piggy-back on the shell-eject particle timing
        Audio::Play(SFX_PUMP, 0.5f, 1.0f);
    }
}

void Game::HitScan(Vector3 origin, Vector3 dir, float damage, float range, bool sparks) {
    RayHit wall = level.Raycast(origin, dir, range);
    float best = wall.hit ? wall.dist : range;
    Enemy* hitE = nullptr;
    Barrel* hitB = nullptr;
    Vector3 hitPoint{};
    Ray ray{origin, dir};
    for (auto& e : enemies) {
        if (e.state == AI_DEAD) continue;
        float r = e.radius;
        BoundingBox bb{V3(e.pos.x - r, e.pos.y, e.pos.z - r), V3(e.pos.x + r, e.pos.y + e.height, e.pos.z + r)};
        if (e.type == EN_DRONE) bb = BoundingBox{V3(e.pos.x - r, e.pos.y - 0.5f, e.pos.z - r), V3(e.pos.x + r, e.pos.y + 0.5f, e.pos.z + r)};
        RayCollision rc = GetRayCollisionBox(ray, bb);
        if (rc.hit && rc.distance < best) { best = rc.distance; hitE = &e; hitB = nullptr; hitPoint = rc.point; }
    }
    for (auto& b : barrels) {
        if (!b.alive) continue;
        BoundingBox bb{V3(b.pos.x - 0.45f, b.pos.y, b.pos.z - 0.45f), V3(b.pos.x + 0.45f, b.pos.y + 1.2f, b.pos.z + 0.45f)};
        RayCollision rc = GetRayCollisionBox(ray, bb);
        if (rc.hit && rc.distance < best) { best = rc.distance; hitB = &b; hitE = nullptr; hitPoint = rc.point; }
    }
    if (hitE) {
        float dmg = damage;
        bool head = hitE->type != EN_DRONE && hitPoint.y > hitE->pos.y + hitE->height * 0.8f;
        if (head) dmg *= 1.8f;
        Color blood = hitE->type == EN_DRONE ? Color{255, 200, 80, 255} : Color{90, 220, 40, 255};
        if (hitE->type == EN_DRONE) SpawnParticles(PT_SPARK, hitPoint, 6, 6, blood, 0.35f, 0.06f);
        else SpawnBlood(hitPoint, head ? 10 : 6, blood);
        DamageEnemy(*hitE, dmg, dir, false);
        if (player.weapon == WP_FIST) Audio::PlayAt(SFX_PUNCH, hitPoint, 1.0f, 0.7f);
        return;
    }
    if (hitB) {
        hitB->hp -= damage;
        SpawnParticles(PT_SPARK, hitPoint, 5, 5, Color{255, 220, 120, 255}, 0.3f, 0.05f);
        return;
    }
    if (wall.hit && sparks) {
        SpawnParticles(PT_SPARK, Vector3Add(wall.point, Vector3Scale(wall.normal, 0.05f)), 4, 4.5f,
                       Color{255, 230, 150, 255}, 0.3f, 0.05f);
        SpawnParticles(PT_SMOKE, Vector3Add(wall.point, Vector3Scale(wall.normal, 0.1f)), 1, 0.5f,
                       Color{140, 140, 140, 160}, 0.7f, 0.18f);
        if (decals.size() > 220) decals.erase(decals.begin());
        decals.push_back(Decal{Vector3Add(wall.point, Vector3Scale(wall.normal, 0.012f)), wall.normal, 25.0f, 0.09f,
                               Color{20, 18, 16, 255}});
        if (frand() < 0.12f) Audio::PlayAt(SFX_RICOCHET, wall.point, 0.4f, frand(0.8f, 1.3f));
    }
}

// ---------------------------------------------------------------------------
void Game::TryUse() {
    Vector3 eye = player.eye();
    Vector3 fwd = V3(sinf(player.yaw), 0, cosf(player.yaw));
    RayHit h = level.Raycast(eye, fwd, 4.2f);
    if (!h.hit || h.tx < 0) {
        Audio::Play(SFX_EMPTY, 0.3f, 0.7f);
        return;
    }
    Tile& t = level.At(h.tx, h.tz);
    if (t.kind == TK_EXIT) {
        Audio::Play(SFX_SWITCH, 1.0f);
        if (!levelComplete) {
            levelComplete = true;
            completeT = 0;
        }
        return;
    }
    if (t.door < 0) {
        Audio::Play(SFX_EMPTY, 0.3f, 0.7f);
        return;
    }
    Door& d = level.doors[t.door];
    if (d.secret) {
        if (!d.wantOpen) {
            d.wantOpen = true;
            player.secrets++;
            Audio::Play(SFX_SECRET, 1.0f);
            Audio::PlayAt(SFX_DOOR, Level::Center(d.x, d.z, 2), 0.7f, 0.7f);
            Message("You found a secret area!");
            RandomQuip(Quips::kSecret, 2);
        }
        return;
    }
    if (d.key != KEY_NONE && !player.keys[d.key]) {
        static const char* names[] = {"", "RED", "BLUE", "YELLOW"};
        Message(std::string("You need the ") + names[d.key] + " keycard.");
        Audio::Play(SFX_EMPTY, 0.6f, 0.6f);
        return;
    }
    if (!d.wantOpen) Audio::Play(SFX_SWITCH, 0.5f);
    d.wantOpen = true;
    d.timer = 0;
}

// ---------------------------------------------------------------------------
// Projectiles
// ---------------------------------------------------------------------------
void Game::UpdateProjectiles(float dt) {
    for (auto& pr : projectiles) {
        if (!pr.alive) continue;
        pr.life -= dt;
        if (pr.life <= 0) { pr.alive = false; continue; }
        Vector3 step = Vector3Scale(pr.vel, dt);
        float len = Vector3Length(step);
        Vector3 dir = Vector3Scale(step, 1.0f / fmaxf(len, 1e-5f));
        RayHit wall = level.Raycast(pr.pos, dir, len);
        float travel = wall.hit ? wall.dist : len;
        Vector3 next = Vector3Add(pr.pos, Vector3Scale(dir, travel));

        // entity hits (sample along the segment)
        bool hit = false;
        Vector3 hitAt = next;
        const int samples = 3;
        for (int s = 1; s <= samples && !hit; s++) {
            Vector3 q = Vector3Lerp(pr.pos, next, (float)s / samples);
            if (pr.fromPlayer) {
                for (auto& e : enemies) {
                    if (e.state == AI_DEAD) continue;
                    float y0 = e.type == EN_DRONE ? e.pos.y - 0.5f : e.pos.y;
                    float y1 = e.type == EN_DRONE ? e.pos.y + 0.5f : e.pos.y + e.height;
                    float dx = q.x - e.pos.x, dz = q.z - e.pos.z;
                    if (dx * dx + dz * dz < (e.radius + 0.2f) * (e.radius + 0.2f) && q.y > y0 && q.y < y1) {
                        hit = true;
                        hitAt = q;
                        if (pr.type != PJ_ROCKET) DamageEnemy(e, pr.damage, dir, false);
                        else DamageEnemy(e, pr.damage, dir, true);
                        break;
                    }
                }
            } else {
                Player& p = player;
                float dx = q.x - p.pos.x, dz = q.z - p.pos.z;
                if (!p.dead && dx * dx + dz * dz < 0.55f * 0.55f && q.y > p.pos.y && q.y < p.pos.y + 1.85f) {
                    hit = true;
                    hitAt = q;
                    DamagePlayer(pr.damage, pr.pos);
                }
            }
            for (auto& b : barrels) {
                if (!b.alive || hit) continue;
                float dx = q.x - b.pos.x, dz = q.z - b.pos.z;
                if (dx * dx + dz * dz < 0.5f * 0.5f && q.y > b.pos.y && q.y < b.pos.y + 1.2f) {
                    hit = true;
                    hitAt = q;
                    b.hp -= pr.damage;
                }
            }
        }
        if (!hit && wall.hit) { hit = true; hitAt = Vector3Add(wall.point, Vector3Scale(wall.normal, 0.1f)); }

        // trails
        pr.trailT -= dt;
        if (pr.trailT <= 0) {
            pr.trailT = 0.02f;
            if (pr.type == PJ_ROCKET || pr.type == PJ_FIREBALL) {
                particles.push_back(Particle{PT_SMOKE, pr.pos, V3(frand(-0.3f, 0.3f), frand(0.2f, 0.6f), frand(-0.3f, 0.3f)),
                                             0.8f, 0.8f, 0.22f, Color{150, 150, 150, 170}});
                particles.push_back(Particle{PT_FIRE, pr.pos, V3(0, 0, 0), 0.12f, 0.12f, 0.12f,
                                             pr.type == PJ_FIREBALL ? Color{255, 90, 255, 255} : Color{255, 170, 40, 255}});
            }
        }

        if (hit) {
            pr.alive = false;
            if (pr.splash > 0) {
                Explode(hitAt, pr.splash, pr.splashR, pr.fromPlayer);
            } else {
                Color c = pr.type == PJ_ZAP ? Color{255, 120, 255, 255} : Color{120, 255, 230, 255};
                SpawnParticles(PT_SPARK, hitAt, 8, 4, c, 0.35f, 0.06f);
                AddLight(hitAt, V3(0.6f, 1.5f, 1.4f), 5.0f, 0.15f);
            }
        } else {
            pr.pos = next;
        }
    }
    projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(), [](const Projectile& p) { return !p.alive; }),
                      projectiles.end());
}

void Game::Explode(Vector3 at, float damage, float radius, bool fromPlayer) {
    Audio::PlayAt(SFX_EXPLODE, at, 1.0f, frand(0.85f, 1.1f));
    SpawnParticles(PT_FIRE, at, 36, 7, Color{255, 160, 40, 255}, 0.45f, 0.35f);
    SpawnParticles(PT_FIRE, at, 14, 3, Color{255, 240, 150, 255}, 0.3f, 0.45f);
    SpawnParticles(PT_SMOKE, at, 18, 2.5f, Color{70, 66, 64, 200}, 1.8f, 0.5f);
    SpawnParticles(PT_SPARK, at, 24, 12, Color{255, 220, 100, 255}, 0.6f, 0.06f);
    AddLight(at, V3(3.5f, 2.2f, 0.9f), radius * 4.0f, 0.45f);
    for (int i = 0; i < 6; i++) {  // flying chunks
        float s = frand(0.08f, 0.2f);
        Debris d{MS_CUBE, TX_GRUNGE, Color{50, 46, 44, 255}, S(s), at,
                 V3(frand(-6, 6), frand(4, 10), frand(-6, 6)), Vector3Normalize(V3(frand(-1, 1), frand(-1, 1), frand(-1, 1))),
                 0, frand(5, 15), frand(3, 6), 0, s};
        debris.push_back(d);
    }
    if (decals.size() > 220) decals.erase(decals.begin());
    float floorY = level.GroundHeight(at, 0.1f);
    if (at.y - floorY < radius * 0.6f)
        decals.push_back(Decal{V3(at.x, floorY + 0.015f, at.z), V3(0, 1, 0), 40.0f, radius * 0.4f, Color{12, 10, 10, 255}});

    float pd = Vector3Distance(player.eye(), at);
    player.shake = fminf(2.0f, player.shake + Clamp(1.4f - pd / 20.0f, 0, 1.4f));
    AlertNear(at, 40);

    for (auto& e : enemies) {
        if (e.state == AI_DEAD) continue;
        Vector3 c = V3(e.pos.x, e.type == EN_DRONE ? e.pos.y : e.pos.y + e.height * 0.5f, e.pos.z);
        float d = Vector3Distance(c, at) - e.radius;
        if (d < radius && level.LineOfSight(at, c)) {
            float f = 1.0f - Clamp(d, 0, radius) / radius;
            Vector3 dir = Vector3Normalize(Vector3Subtract(c, at));
            if (e.type != EN_WARLORD && e.type != EN_DRONE && e.type != EN_CORE) e.knock = Vector3Add(e.knock, Vector3Scale(dir, 6 * f));
            DamageEnemy(e, damage * f * (e.type == EN_WARLORD || e.type == EN_CORE ? 0.5f : 1.0f), dir, true);
        }
    }
    {
        Vector3 c = V3(player.pos.x, player.pos.y + 0.9f, player.pos.z);
        float d = Vector3Distance(c, at) - 0.4f;
        if (d < radius && level.LineOfSight(at, c)) {
            float f = 1.0f - Clamp(d, 0, radius) / radius;
            DamagePlayer(damage * f * (fromPlayer ? 0.5f : 1.0f), at);
            Vector3 dir = Vector3Normalize(Vector3Subtract(c, at));
            player.vel = Vector3Add(player.vel, Vector3Scale(V3(dir.x, 0, dir.z), 9 * f));
            if (player.onGround) { player.velY = 3.5f * f; player.onGround = false; }
        }
    }
    for (auto& b : barrels) {
        if (!b.alive || b.fuse > 0) continue;
        float d = Vector3Distance(V3(b.pos.x, b.pos.y + 0.6f, b.pos.z), at);
        if (d < radius) b.fuse = 0.12f + frand(0, 0.1f);
    }
}

// ---------------------------------------------------------------------------
void Game::UpdateBarrels(float dt) {
    for (auto& b : barrels) {
        if (!b.alive) continue;
        if (b.hp <= 0 && b.fuse < 0) b.fuse = 0.05f;
        if (b.fuse > 0) {
            b.fuse -= dt;
            if (b.fuse <= 0) {
                b.alive = false;
                Explode(V3(b.pos.x, b.pos.y + 0.6f, b.pos.z), 110, 5.0f, true);
                for (int i = 0; i < 5; i++) {
                    float s = frand(0.15f, 0.3f);
                    debris.push_back(Debris{MS_CUBE, TX_BARREL, WHITE, S(s, s * 0.3f, s * 1.5f), V3(b.pos.x, b.pos.y + 0.6f, b.pos.z),
                                            V3(frand(-7, 7), frand(5, 11), frand(-7, 7)),
                                            Vector3Normalize(V3(frand(-1, 1), frand(-1, 1), frand(-1, 1))), 0,
                                            frand(6, 14), frand(5, 8), 0, s * 0.5f});
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Pickups
// ---------------------------------------------------------------------------
bool Game::CollectPickup(Pickup& pk) {
    Player& p = player;
    auto ammo = [&](AmmoId a, int n) {
        if (p.ammo[a] >= kAmmoMax[a]) return false;
        p.ammo[a] = std::min(kAmmoMax[a], p.ammo[a] + n);
        return true;
    };
    auto weapon = [&](WeaponId w, AmmoId a, int n, const char* msg) {
        bool had = p.has[w];
        bool got = ammo(a, n);
        if (had && !got) return false;
        p.has[w] = true;
        Message(msg);
        Audio::Play(SFX_WEAPON_PICKUP, 0.9f);
        if (!had) {
            p.pendingWeapon = w;
            RandomQuip(Quips::kWeapon, 3, 0.8f);
        }
        return true;
    };
    switch (pk.type) {
        case PK_HEALTH:
            if (p.health >= 100) return false;
            if (p.health < 30) RandomQuip(Quips::kHeal, 2, 0.5f);
            p.health = fminf(100, p.health + 25);
            Message("Picked up a stim pack (+25)");
            break;
        case PK_MEDKIT:
            if (p.health >= 100) return false;
            if (p.health < 40) RandomQuip(Quips::kHeal, 2, 0.6f);
            p.health = fminf(100, p.health + 50);
            Message("Picked up a medkit (+50)");
            break;
        case PK_OVERCHARGE:
            if (p.health >= 200) return false;
            p.health = fminf(200, p.health + 50);
            Message("OVERCHARGE! (+50)");
            Quip("Ooh, that tingles.");
            break;
        case PK_ARMOR:
            if (p.armor >= 100) return false;
            p.armor = fminf(100, p.armor + 50);
            Message("Picked up body armor");
            break;
        case PK_BULLETS:
            if (!ammo(AM_BULLETS, 40)) return false;
            Message("Picked up bullets");
            break;
        case PK_SHELLS:
            if (!ammo(AM_SHELLS, 10)) return false;
            Message("Picked up shells");
            break;
        case PK_ROCKETS:
            if (!ammo(AM_ROCKETS, 5)) return false;
            Message("Picked up rockets");
            break;
        case PK_SHOTGUN: return weapon(WP_SHOTGUN, AM_SHELLS, 10, "You got the SCATTER CANNON!");
        case PK_MINIGUN: return weapon(WP_MINIGUN, AM_BULLETS, 80, "You got the BUZZ MINIGUN!");
        case PK_LAUNCHER: return weapon(WP_ROCKET, AM_ROCKETS, 6, "You got the MEGA-BYTE LAUNCHER!");
        case PK_JETPACK:
            if (p.jetpack && p.fuel >= 100) return false;
            if (!p.jetpack) {
                Message("You got the JETPACK! Hold SPACE in the air to fly.");
                Quip("Who needs stairs?", true);
                Audio::Play(SFX_WEAPON_PICKUP, 0.9f);
            } else {
                Message("Jetpack fuel refilled");
            }
            p.jetpack = true;
            p.fuel = 100;
            break;
        case PK_KEY_RED: p.keys[KEY_RED] = true; Message("Picked up the RED keycard"); break;
        case PK_KEY_BLUE: p.keys[KEY_BLUE] = true; Message("Picked up the BLUE keycard"); break;
        case PK_KEY_YELLOW: p.keys[KEY_YELLOW] = true; Message("Picked up the YELLOW keycard"); break;
    }
    Audio::Play(SFX_PICKUP, 0.8f);
    return true;
}

void Game::UpdatePickups(float dt) {
    for (auto& pk : pickups) {
        if (!pk.alive) continue;
        pk.phase += dt;
        if (player.dead) continue;
        float dx = pk.pos.x - player.pos.x, dz = pk.pos.z - player.pos.z;
        float dy = pk.pos.y - player.pos.y;
        if (dx * dx + dz * dz < 1.3f * 1.3f && dy > -1.6f && dy < 1.8f) {
            if (CollectPickup(pk)) {
                pk.alive = false;
                player.pickupFlash = 0.6f;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Particles, debris, lights
// ---------------------------------------------------------------------------
void Game::UpdateEffects(float dt) {
    for (auto& p : particles) {
        p.life -= dt;
        switch (p.type) {
            case PT_SMOKE:
                p.vel = Vector3Scale(p.vel, 1 - dt * 1.5f);
                p.vel.y += dt * 0.8f;
                p.size += dt * 0.4f;
                break;
            case PT_FIRE: p.vel = Vector3Scale(p.vel, 1 - dt * 4); p.vel.y += dt * 2; break;
            case PT_GLOW: break;
            default: p.vel.y -= 14.0f * dt; break;
        }
        p.pos = Vector3Add(p.pos, Vector3Scale(p.vel, dt));
        if ((p.type == PT_BLOOD || p.type == PT_SHELL || p.type == PT_SPARK) && p.pos.y < 0.02f) {
            p.pos.y = 0.02f;
            if (p.type == PT_BLOOD) {
                if (frand() < 0.15f && decals.size() < 240)
                    decals.push_back(Decal{V3(p.pos.x, 0.012f, p.pos.z), V3(0, 1, 0), 30.0f, frand(0.15f, 0.35f), p.color});
                p.life = 0;
            } else {
                p.vel.y *= -0.4f;
                p.vel.x *= 0.6f;
                p.vel.z *= 0.6f;
            }
        }
    }
    particles.erase(std::remove_if(particles.begin(), particles.end(), [](const Particle& p) { return p.life <= 0; }),
                    particles.end());

    for (auto& d : debris) {
        d.life -= dt;
        d.vel.y -= 16.0f * dt;
        Vector3 np = Vector3Add(d.pos, Vector3Scale(d.vel, dt));
        int cx = Level::Cell(np.x), cz = Level::Cell(np.z);
        if (level.Blocks(cx, cz, np.y, 0.0f)) {
            if (Level::Cell(d.pos.x) != cx) d.vel.x *= -0.4f;
            if (Level::Cell(d.pos.z) != cz) d.vel.z *= -0.4f;
            np = d.pos;
        }
        float ground = level.GroundHeight(np, 0.05f) + d.radius;
        if (np.y < ground) {
            np.y = ground;
            if (d.vel.y < -1.5f) {
                d.vel.y *= -0.35f;
                if (d.tex == TX_SKIN && frand() < 0.4f && decals.size() < 240)
                    decals.push_back(Decal{V3(np.x, ground - d.radius + 0.013f, np.z), V3(0, 1, 0), 30, frand(0.2f, 0.45f),
                                           Color{60, 170, 30, 255}});
            } else {
                d.vel.y = 0;
            }
            d.vel.x *= 0.55f;
            d.vel.z *= 0.55f;
            d.angVel *= 0.5f;
        }
        if (level.UnderCeiling(np) && np.y > CEIL_H - d.radius) { np.y = CEIL_H - d.radius; d.vel.y = -fabsf(d.vel.y) * 0.3f; }
        d.pos = np;
        d.angle += d.angVel * dt;
    }
    debris.erase(std::remove_if(debris.begin(), debris.end(), [](const Debris& d) { return d.life <= 0; }), debris.end());
    if (debris.size() > 450) debris.erase(debris.begin(), debris.begin() + (debris.size() - 450));

    for (auto& l : dlights) l.life -= dt;
    dlights.erase(std::remove_if(dlights.begin(), dlights.end(), [](const DynLight& l) { return l.life <= 0; }), dlights.end());
    for (auto& d : decals) d.life -= dt;
    decals.erase(std::remove_if(decals.begin(), decals.end(), [](const Decal& d) { return d.life <= 0; }), decals.end());
}
