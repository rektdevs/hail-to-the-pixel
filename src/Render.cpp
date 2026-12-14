// World rendering: level, characters, pickups, particles and the first-person weapon.
#include "Game.h"

#include <algorithm>

#include "rlgl.h"

CharPose PoseOf(const Enemy& e, float time);

namespace {
const Color kSteel{140, 146, 162, 255}, kDark{58, 60, 68, 255}, kWood{122, 78, 40, 255}, kGlove{96, 64, 40, 255},
            kSleeve{150, 32, 30, 255}, kOlive{86, 98, 54, 255}, kBrass{230, 180, 60, 255};

void Cyl(Matrix parent, Vector3 off, float r, float len, Color c, TexId t = TX_GRUNGE, float em = 0) {
    // cylinder pointing along -Z (forward in view space), starting at `off`
    DrawPart(MS_CYL, t, c, Mul(S(r, len, r), RX(-PI_F / 2), T(off), parent), em);
}
}  // namespace

// ---------------------------------------------------------------------------
void Game::GatherLights(std::vector<LightSrc>& out) {
    struct Cand { LightSrc l; float score; };
    std::vector<Cand> c;
    Vector3 cam = camera.position;
    Vector3 fwd = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    auto add = [&](LightSrc l, float bias) {
        Vector3 d = Vector3Subtract(l.pos, cam);
        float dist = Vector3Length(d);
        if (dist - l.radius > 70) return;
        float behind = (dist > l.radius && Vector3DotProduct(d, fwd) < 0) ? 25.0f : 0.0f;
        c.push_back(Cand{l, dist - l.radius + behind - bias});
    };
    for (auto& l : level.lights) add(l, 0);
    for (auto& l : dlights) {
        float f = Clamp(l.life / l.maxLife, 0, 1);
        add(LightSrc{l.pos, Vector3Scale(l.color, f), l.radius}, 30);
    }
    for (auto& p : projectiles) {
        switch (p.type) {
            case PJ_ROCKET: add(LightSrc{p.pos, V3(2.2f, 1.3f, 0.5f), 8}, 20); break;
            case PJ_FIREBALL: add(LightSrc{p.pos, V3(1.8f, 0.4f, 1.8f), 6}, 20); break;
            case PJ_BOLT: add(LightSrc{p.pos, V3(0.3f, 1.4f, 1.2f), 4.5f}, 10); break;
            case PJ_ZAP: add(LightSrc{p.pos, V3(1.4f, 0.4f, 1.4f), 3.5f}, 10); break;
        }
    }
    for (auto& pk : pickups) {
        if (!pk.alive) continue;
        if (pk.type == PK_KEY_RED) add(LightSrc{V3(pk.pos.x, pk.pos.y + 0.6f, pk.pos.z), V3(1.5f, 0.2f, 0.2f), 4}, 0);
        if (pk.type == PK_KEY_BLUE) add(LightSrc{V3(pk.pos.x, pk.pos.y + 0.6f, pk.pos.z), V3(0.3f, 0.5f, 1.8f), 4}, 0);
        if (pk.type == PK_KEY_YELLOW) add(LightSrc{V3(pk.pos.x, pk.pos.y + 0.6f, pk.pos.z), V3(1.5f, 1.4f, 0.2f), 4}, 0);
        if (pk.type == PK_JETPACK) add(LightSrc{V3(pk.pos.x, pk.pos.y + 0.5f, pk.pos.z), V3(1.4f, 0.9f, 0.4f), 5}, 0);
        if (pk.type == PK_OVERCHARGE) add(LightSrc{V3(pk.pos.x, pk.pos.y + 0.6f, pk.pos.z), V3(0.4f, 0.9f, 2.0f), 5}, 0);
    }
    for (auto& e : enemies)
        if (e.type == EN_CORE && e.state != AI_DEAD) {
            float pulse = 0.5f + 0.5f * sinf(time * 5);
            add(LightSrc{V3(e.pos.x, e.pos.y + 3.2f, e.pos.z), V3(2.2f + pulse, 0.5f, 2.0f + pulse), 22}, 40);
        }
    std::sort(c.begin(), c.end(), [](const Cand& a, const Cand& b) { return a.score < b.score; });
    out.clear();
    for (size_t i = 0; i < c.size() && i < MAX_LIGHTS; i++) out.push_back(c[i].l);
}

void Game::DrawEnemy(const Enemy& e) {
    CharPose pose = PoseOf(e, time);
    float flash = e.hitFlash > 0 ? 0.75f : 0.0f;
    switch (e.type) {
        case EN_TROOPER: DrawTrooper(e.pos, e.yaw, pose, flash); break;
        case EN_BRUTE: DrawBrute(e.pos, e.yaw, pose, flash, false); break;
        case EN_WARLORD: DrawBrute(e.pos, e.yaw, pose, flash, true); break;
        case EN_DRONE: DrawDrone(e.pos, e.yaw, pose, flash); break;
        case EN_CORE: DrawCore(e.pos, time + e.hover, flash, Clamp(e.hp / e.maxHp, 0, 1)); break;
    }
}

void Game::DrawPickup(const Pickup& p) {
    float bob = sinf(p.phase * 2.5f) * 0.12f;
    Matrix base = Mul(RY(p.phase * 1.6f), T(p.pos.x, p.pos.y + 0.4f + bob, p.pos.z));
    switch (p.type) {
        case PK_HEALTH: Box(base, V3(0, 0, 0), V3(0.45f, 0.3f, 0.3f), WHITE, TX_MEDKIT, 0.3f); break;
        case PK_MEDKIT:
            Box(base, V3(0, 0.05f, 0), V3(0.75f, 0.45f, 0.45f), WHITE, TX_MEDKIT, 0.3f);
            Box(base, V3(0, 0.32f, 0), V3(0.25f, 0.08f, 0.08f), kDark);
            break;
        case PK_OVERCHARGE:
            Ball(base, V3(0, 0.2f, 0), V3(0.28f), Color{90, 180, 255, 255}, TX_WHITE, 1.0f);
            DrawPart(MS_TORUS, TX_WHITE, Color{200, 240, 255, 255}, Mul(S(0.45f), RX(p.phase * 3), T(0, 0.2f, 0), base), 1.0f);
            DrawPart(MS_TORUS, TX_WHITE, Color{200, 240, 255, 255}, Mul(S(0.45f), RY(PI_F / 2), RX(-p.phase * 2), Mul(T(0, 0.2f, 0), base)), 1.0f);
            break;
        case PK_ARMOR:
            Box(base, V3(0, 0.15f, 0), V3(0.55f, 0.6f, 0.3f), kOlive, TX_ARMOR, 0.15f);
            Box(base, V3(0.3f, 0.42f, 0), V3(0.18f, 0.12f, 0.34f), Color{60, 70, 40, 255}, TX_ARMOR);
            Box(base, V3(-0.3f, 0.42f, 0), V3(0.18f, 0.12f, 0.34f), Color{60, 70, 40, 255}, TX_ARMOR);
            Box(base, V3(0, 0.15f, 0.16f), V3(0.3f, 0.3f, 0.04f), Color{40, 140, 255, 255}, TX_WHITE, 0.8f);
            break;
        case PK_BULLETS:
            Box(base, V3(0, 0, 0), V3(0.5f, 0.25f, 0.3f), Color{60, 80, 50, 255}, TX_ARMOR);
            for (int i = 0; i < 5; i++) {
                float x = -0.18f + i * 0.09f;
                DrawPart(MS_CYL, TX_WHITE, kBrass, Mul(S(0.03f, 0.16f, 0.03f), T(x, 0.12f, 0), base), 0.2f);
                DrawPart(MS_CONE, TX_WHITE, Color{200, 120, 60, 255}, Mul(S(0.03f, 0.06f, 0.03f), T(x, 0.28f, 0), base), 0.2f);
            }
            break;
        case PK_SHELLS:
            Box(base, V3(0, 0, 0), V3(0.45f, 0.2f, 0.3f), Color{90, 60, 40, 255}, TX_ARMOR);
            for (int i = 0; i < 4; i++) {
                float x = -0.15f + i * 0.1f;
                DrawPart(MS_CYL, TX_WHITE, Color{210, 40, 30, 255}, Mul(S(0.04f, 0.2f, 0.04f), T(x, 0.1f, 0), base), 0.2f);
                DrawPart(MS_CYL, TX_WHITE, kBrass, Mul(S(0.042f, 0.05f, 0.042f), T(x, 0.08f, 0), base), 0.2f);
            }
            break;
        case PK_ROCKETS:
            for (int i = 0; i < 2; i++) {
                Matrix r = Mul(T(i * 0.22f - 0.11f, 0.05f, 0.25f), base);
                Cyl(r, V3(0, 0, 0), 0.08f, 0.45f, kOlive);
                DrawPart(MS_CONE, TX_WHITE, Color{220, 40, 30, 255}, Mul(S(0.08f, 0.18f, 0.08f), RX(-PI_F / 2), T(0, 0, -0.45f), r), 0.2f);
            }
            break;
        case PK_SHOTGUN: DrawWeaponModel(WP_SHOTGUN, Mul(S(1.8f), Mul(T(0, 0.1f, 0.3f), base)), 0, 0, true); break;
        case PK_MINIGUN: DrawWeaponModel(WP_MINIGUN, Mul(S(1.8f), Mul(T(0, 0.1f, 0.3f), base)), 0, 0, true); break;
        case PK_LAUNCHER: DrawWeaponModel(WP_ROCKET, Mul(S(1.6f), Mul(T(0, 0.1f, 0.15f), base)), 0, 0, true); break;
        case PK_JETPACK: DrawJetpack(Mul(S(1.2f), Mul(T(0, -0.1f, 0), base)), true); break;
        case PK_KEY_RED: case PK_KEY_BLUE: case PK_KEY_YELLOW: {
            Color kc = p.type == PK_KEY_RED ? Color{240, 40, 40, 255} : p.type == PK_KEY_BLUE ? Color{50, 110, 255, 255} : Color{255, 230, 40, 255};
            Box(base, V3(0, 0.3f, 0), V3(0.4f, 0.55f, 0.04f), kc, TX_WHITE, 0.6f);
            Box(base, V3(0, 0.42f, 0.025f), V3(0.3f, 0.08f, 0.02f), WHITE, TX_WHITE, 0.9f);
            Box(base, V3(0.08f, 0.18f, 0.025f), V3(0.12f, 0.12f, 0.02f), Color{230, 200, 80, 255}, TX_WHITE, 0.5f);
            break;
        }
    }
}

void Game::DrawWeaponModel(int w, Matrix base, float spin, float pump, bool inWorld) {
    switch (w) {
        case WP_FIST:
            Box(base, V3(0, 0, 0), V3(0.13f, 0.12f, 0.17f), kGlove);
            for (int k = 0; k < 4; k++) Box(base, V3(-0.045f + k * 0.03f, 0.03f, -0.09f), V3(0.028f, 0.04f, 0.03f), ColorScale(kGlove, 0.8f));
            Box(base, V3(0, -0.02f, 0.2f), V3(0.14f, 0.14f, 0.3f), kSleeve, TX_ARMOR);
            Box(base, V3(0, -0.02f, 0.07f), V3(0.15f, 0.1f, 0.05f), kDark);  // wrist band
            break;
        case WP_PISTOL:
            Box(base, V3(0, 0.0f, -0.11f), V3(0.07f, 0.075f, 0.3f), kSteel, TX_METAL);              // slide
            Box(base, V3(0, -0.035f, -0.15f), V3(0.065f, 0.03f, 0.22f), kDark);                       // frame
            for (int s = -1; s <= 1; s += 2)                                                         // energy cells
                Box(base, V3(s * 0.036f, 0.0f, -0.12f), V3(0.006f, 0.02f, 0.18f), Color{40, 240, 230, 255}, TX_WHITE, 1.0f);
            Box(base, V3(0, 0.0f, -0.08f), V3(0.074f, 0.04f, 0.012f), kDark);                         // vent
            Box(base, V3(0, 0.0f, -0.04f), V3(0.074f, 0.04f, 0.012f), kDark);
            DrawPart(MS_CUBE, TX_GRUNGE, Color{60, 44, 34, 255}, Mul(S(0.062f, 0.17f, 0.085f), RX(-0.28f), T(0, -0.11f, 0.02f), base));
            Box(base, V3(0, -0.07f, -0.06f), V3(0.012f, 0.05f, 0.06f), kDark);                        // trigger guard
            Cyl(base, V3(0, 0.005f, -0.26f), 0.024f, 0.04f, kDark);
            Box(base, V3(0, 0.045f, -0.245f), V3(0.012f, 0.018f, 0.015f), Color{255, 80, 40, 255}, TX_WHITE, 1.0f);
            Box(base, V3(0, 0.045f, 0.025f), V3(0.04f, 0.018f, 0.015f), kDark);
            if (!inWorld) {
                Box(base, V3(0, -0.12f, 0.03f), V3(0.1f, 0.11f, 0.12f), kGlove);
                Box(base, V3(0, -0.15f, 0.27f), V3(0.13f, 0.13f, 0.38f), kSleeve, TX_ARMOR);
            }
            break;
        case WP_SHOTGUN:
            Cyl(base, V3(0, 0.03f, -0.05f), 0.034f, 0.75f, kSteel, TX_METAL);
            Cyl(base, V3(0, -0.03f, -0.05f), 0.028f, 0.6f, kDark);
            Box(base, V3(0, -0.035f, -0.42f + pump * 0.12f), V3(0.08f, 0.07f, 0.22f), kWood);
            Box(base, V3(0, 0.0f, 0.03f), V3(0.085f, 0.12f, 0.24f), kDark, TX_METAL);
            DrawPart(MS_CUBE, TX_GRUNGE, kWood, Mul(S(0.07f, 0.11f, 0.34f), RX(0.18f), T(0, -0.06f, 0.28f), base));
            Box(base, V3(0, 0.065f, -0.76f), V3(0.012f, 0.025f, 0.02f), Color{255, 80, 40, 255}, TX_WHITE, 1.0f);
            if (!inWorld) {
                Box(base, V3(0, -0.11f, 0.1f), V3(0.1f, 0.11f, 0.12f), kGlove);
                Box(base, V3(0, -0.15f, 0.33f), V3(0.13f, 0.13f, 0.35f), kSleeve, TX_ARMOR);
                Box(base, V3(-0.02f, -0.08f, -0.42f + pump * 0.12f), V3(0.11f, 0.09f, 0.13f), kGlove);
                DrawPart(MS_CUBE, TX_ARMOR, kSleeve, Mul(S(0.12f, 0.12f, 0.5f), RY(0.5f), T(-0.17f, -0.14f, -0.2f + pump * 0.12f), base));
            }
            break;
        case WP_MINIGUN:
            Cyl(base, V3(0, 0, 0.12f), 0.085f, 0.24f, kDark, TX_METAL);                         // housing
            for (int k = 0; k < 6; k++) {
                float a = spin + k * PI_F / 3;
                Cyl(base, V3(cosf(a) * 0.045f, sinf(a) * 0.045f, -0.1f), 0.015f, 0.6f, kSteel, TX_METAL);
            }
            Cyl(base, V3(0, 0, -0.62f), 0.07f, 0.035f, kDark);                                  // clamp rings
            Cyl(base, V3(0, 0, -0.36f), 0.066f, 0.03f, kDark);
            Box(base, V3(0, 0.11f, -0.02f), V3(0.03f, 0.05f, 0.22f), kDark);                    // carry handle
            Box(base, V3(-0.11f, -0.03f, 0.02f), V3(0.07f, 0.11f, 0.15f), kOlive, TX_ARMOR);   // ammo drum
            Box(base, V3(-0.075f, -0.0f, -0.04f), V3(0.02f, 0.03f, 0.06f), kBrass, TX_WHITE, 0.2f);
            Box(base, V3(0, -0.12f, 0.1f), V3(0.055f, 0.14f, 0.07f), kDark);                    // grip
            if (!inWorld) {
                Box(base, V3(0.0f, -0.16f, 0.12f), V3(0.1f, 0.1f, 0.12f), kGlove);
                Box(base, V3(0.0f, -0.2f, 0.34f), V3(0.13f, 0.13f, 0.35f), kSleeve, TX_ARMOR);
                Box(base, V3(0.0f, 0.15f, -0.04f), V3(0.1f, 0.07f, 0.12f), kGlove);
            }
            break;
        case WP_ROCKET:
            Cyl(base, V3(0, 0.02f, 0.12f), 0.065f, 0.75f, kOlive, TX_ARMOR);
            Cyl(base, V3(0, 0.02f, -0.6f), 0.088f, 0.05f, kDark);
            Cyl(base, V3(0, 0.02f, -0.15f), 0.082f, 0.04f, kDark);
            Box(base, V3(0, 0.02f, -0.3f), V3(0.012f, 0.16f, 0.2f), Color{230, 190, 40, 255});   // stripe
            DrawPart(MS_CONE, TX_GRUNGE, kDark, Mul(S(0.1f, 0.1f, 0.1f), RX(PI_F / 2), T(0, 0.02f, 0.2f), base));
            Box(base, V3(-0.085f, 0.1f, -0.12f), V3(0.04f, 0.06f, 0.14f), kDark);                 // sight
            Box(base, V3(-0.085f, 0.1f, -0.195f), V3(0.03f, 0.03f, 0.01f), Color{255, 40, 40, 255}, TX_WHITE, 1.0f);
            DrawPart(MS_CUBE, TX_GRUNGE, kDark, Mul(S(0.05f, 0.14f, 0.07f), RX(-0.2f), T(0, -0.1f, -0.02f), base));
            if (inWorld || player.ammo[AM_ROCKETS] > 0)
                DrawPart(MS_CONE, TX_WHITE, Color{220, 40, 30, 255}, Mul(S(0.055f, 0.12f, 0.055f), RX(-PI_F / 2), T(0, 0.02f, -0.6f), base), 0.3f);
            if (!inWorld) {
                Box(base, V3(0, -0.16f, -0.01f), V3(0.1f, 0.11f, 0.12f), kGlove);
                Box(base, V3(0, -0.2f, 0.22f), V3(0.13f, 0.13f, 0.35f), kSleeve, TX_ARMOR);
            }
            break;
    }
}

// ---------------------------------------------------------------------------
void Game::Draw3D() {
    std::vector<LightSrc> lights;
    GatherLights(lights);
    G.SetFrameUniforms(camera.position, level.ambient, Vector3Normalize(level.sunDir), level.sunColor, level.fogColor,
                       level.fogDensity, lights, time);

    BeginMode3D(camera);
    if (level.hasSky) {
        rlDisableBackfaceCulling();
        rlDisableDepthMask();
        G.SetFog(0.0f);
        DrawMeshTex(G.mesh[MS_SKY], TX_SKY, WHITE, Mul(Mul(S(400), RY(time * 0.003f)), T(camera.position)), 1.0f);
        G.SetFog(level.fogDensity);
        rlEnableDepthMask();
        rlEnableBackfaceCulling();
    }

    level.DrawStatic();
    level.DrawDynamic();

    for (auto& b : barrels) {
        if (!b.alive) continue;
        Matrix base = T(b.pos);
        float glow = b.fuse > 0 ? 0.6f : 0.0f;
        DrawPart(MS_CYL, TX_BARREL, WHITE, Mul(S(0.45f, 1.2f, 0.45f), base), glow);
        DrawPart(MS_CYL, TX_GRUNGE, Color{110, 40, 20, 255}, Mul(S(0.4f, 0.03f, 0.4f), T(0, 1.2f, 0), base), glow);
    }
    for (auto& p : pickups)
        if (p.alive) DrawPickup(p);
    for (auto& pr : projectiles) {
        Vector3 d = Vector3Normalize(pr.vel);
        // orient +Y of the primitive along the velocity
        Matrix orient = MatrixIdentity();
        Vector3 up = V3(0, 1, 0);
        Vector3 axis = Vector3CrossProduct(up, d);
        float al = Vector3Length(axis);
        if (al > 1e-4f) orient = MatrixRotate(Vector3Scale(axis, 1.0f / al), acosf(Clamp(Vector3DotProduct(up, d), -1, 1)));
        else if (d.y < 0) orient = MatrixRotateX(PI_F);
        Matrix at = T(pr.pos);
        switch (pr.type) {
            case PJ_ROCKET: {
                Matrix b = Mul(orient, at);
                DrawPart(MS_CYL, TX_GRUNGE, Color{110, 120, 70, 255}, Mul(S(0.08f, 0.5f, 0.08f), T(0, -0.5f, 0), b));
                DrawPart(MS_CONE, TX_WHITE, Color{230, 50, 30, 255}, Mul(S(0.08f, 0.18f, 0.08f), b), 0.3f);
                for (int k = 0; k < 4; k++)
                    DrawPart(MS_CUBE, TX_GRUNGE, Color{80, 80, 80, 255}, Mul(S(0.02f, 0.14f, 0.2f), RY(k * PI_F / 2), T(0, -0.45f, 0), b));
                DrawPart(MS_SPHERE, TX_WHITE, Color{255, 200, 80, 255}, Mul(S(0.1f + frand(0, 0.06f)), T(0, -0.55f, 0), b), 1.0f);
                break;
            }
            case PJ_BOLT:
                DrawPart(MS_SPHERE, TX_WHITE, Color{120, 255, 230, 255}, Mul(S(0.07f, 0.45f, 0.07f), orient, at), 1.0f);
                break;
            case PJ_ZAP:
                DrawPart(MS_SPHERE, TX_WHITE, Color{255, 120, 255, 255}, Mul(S(0.06f, 0.3f, 0.06f), orient, at), 1.0f);
                break;
            case PJ_FIREBALL:
                DrawPart(MS_SPHERE, TX_WHITE, Color{255, 90, 230, 255}, Mul(S(0.26f), RY(time * 9), at), 1.0f);
                DrawPart(MS_SPHERE, TX_WHITE, Color{255, 230, 255, 255}, Mul(S(0.14f), at), 1.0f);
                break;
        }
    }
    for (auto& e : enemies) {
        if (e.gibbed) continue;
        Vector3 d = Vector3Subtract(e.pos, camera.position);
        if (Vector3LengthSqr(d) > 120 * 120) continue;
        DrawEnemy(e);
    }
    for (auto& d : debris) {
        float sink = d.life < 1.0f ? (1.0f - d.life) * 0.3f : 0.0f;
        Matrix m = Mul(d.base, MatrixRotate(d.axis, d.angle), T(d.pos.x, d.pos.y - sink, d.pos.z));
        DrawPart(d.mesh, d.tex, d.color, m, d.emissive);
    }

    // decals (two-sided quads)
    for (auto& dc : decals) {
        Vector3 n = dc.normal;
        Vector3 t = fabsf(n.y) > 0.9f ? V3(1, 0, 0) : Vector3Normalize(Vector3CrossProduct(n, V3(0, 1, 0)));
        Vector3 b = Vector3CrossProduct(n, t);
        float s = dc.size;
        Vector3 c[4] = {Vector3Add(dc.pos, Vector3Add(Vector3Scale(t, -s), Vector3Scale(b, -s))),
                        Vector3Add(dc.pos, Vector3Add(Vector3Scale(t, s), Vector3Scale(b, -s))),
                        Vector3Add(dc.pos, Vector3Add(Vector3Scale(t, s), Vector3Scale(b, s))),
                        Vector3Add(dc.pos, Vector3Add(Vector3Scale(t, -s), Vector3Scale(b, s)))};
        float a = Clamp(dc.life / 3.0f, 0, 1) * 0.85f;
        Color col = Fade01(dc.color, a);
        DrawTriangle3D(c[0], c[1], c[2], col);
        DrawTriangle3D(c[0], c[2], c[3], col);
        DrawTriangle3D(c[0], c[2], c[1], col);
        DrawTriangle3D(c[0], c[3], c[2], col);
    }

    // particles: chunky unlit voxels
    for (auto& p : particles) {
        float camD = Vector3Distance(p.pos, camera.position);
        if (camD < 0.9f) continue;  // never fill the screen with a voxel
        float f = Clamp(p.life / p.maxLife, 0, 1);
        Color c = p.color;
        float s = p.size;
        switch (p.type) {
            case PT_FIRE: {
                Color hot{255, 250, 200, 255};
                float t = 1 - f;
                c = Color{(unsigned char)Lerp(hot.r, p.color.r, t), (unsigned char)Lerp(hot.g, p.color.g * 0.6f, t),
                          (unsigned char)Lerp(hot.b, 20, t), (unsigned char)(255 * f)};
                s *= 0.5f + f;
                break;
            }
            case PT_SMOKE: c.a = (unsigned char)(p.color.a * f); break;
            case PT_GLOW: c.a = (unsigned char)(255 * f); break;
            default: break;
        }
        if (camD < 1.8f) c.a = (unsigned char)(c.a * (camD - 0.9f) / 0.9f);
        DrawCube(p.pos, s, s, s, c);
    }
    EndMode3D();
}

void Game::DrawViewModel() {
    if (player.dead) return;
    rlDrawRenderBatchActive();
    ClearDepthOnly();
    BeginMode3D(camera);
    Vector3 f = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    Vector3 r = Vector3Normalize(Vector3CrossProduct(f, camera.up));
    Vector3 u = Vector3CrossProduct(r, f);
    Matrix C{};
    C.m0 = r.x; C.m1 = r.y; C.m2 = r.z;
    C.m4 = u.x; C.m5 = u.y; C.m6 = u.z;
    C.m8 = -f.x; C.m9 = -f.y; C.m10 = -f.z;
    C.m12 = camera.position.x; C.m13 = camera.position.y; C.m14 = camera.position.z;
    C.m15 = 1;

    const Player& p = player;
    float bx = sinf(p.bobPhase) * 0.022f * p.bobAmt;
    float by = -fabsf(cosf(p.bobPhase)) * 0.018f * p.bobAmt;
    float lower = p.switchT * 0.55f + p.landKick * 0.05f;
    Vector3 off;
    float kick = p.fireAnim;
    Matrix local;
    switch (p.weapon) {
        case WP_FIST: {
            float punch = sinf(kick * PI_F);
            off = V3(0.2f - punch * 0.12f, -0.28f + punch * 0.1f, -0.38f - punch * 0.3f);
            local = Mul(RY(-0.15f + punch * 0.3f), T(off.x + bx, off.y + by - lower, off.z));
            break;
        }
        case WP_MINIGUN:
            off = V3(0.19f, -0.27f, -0.5f);
            local = Mul(RX(kick * 0.03f), T(off.x + bx + frand(-1, 1) * 0.004f * p.spin, off.y + by - lower, off.z + kick * 0.02f));
            break;
        case WP_ROCKET:
            off = V3(0.22f, -0.2f, -0.52f);
            local = Mul(RX(kick * 0.3f), T(off.x + bx, off.y + by - lower, off.z + kick * 0.12f));
            break;
        case WP_SHOTGUN:
            off = V3(0.2f, -0.22f, -0.38f);
            local = Mul(RX(kick * 0.35f), T(off.x + bx, off.y + by - lower, off.z + kick * 0.1f));
            break;
        default:
            off = V3(0.19f, -0.19f, -0.36f);
            local = Mul(Mul(RY(0.1f), RX(kick * 0.3f)), T(off.x + bx, off.y + by - lower, off.z + kick * 0.06f));
            break;
    }
    Matrix base = Mul(local, C);
    float pump = 0;
    if (p.weapon == WP_SHOTGUN) {
        float t = 1.0f - p.fireCd / kWeapons[WP_SHOTGUN].fireDelay;  // 0 right after firing
        if (t > 0.3f && t < 0.8f) pump = sinf((t - 0.3f) / 0.5f * PI_F);
    }
    g_emissiveBoost = 0.22f;
    DrawWeaponModel(p.weapon, base, p.spinAngle, pump, false);

    if (p.flashT > 0 && p.weapon != WP_FIST) {
        float mz = p.weapon == WP_PISTOL ? -0.3f : p.weapon == WP_SHOTGUN ? -0.84f : p.weapon == WP_MINIGUN ? -0.72f : -0.68f;
        float my = p.weapon == WP_SHOTGUN ? 0.03f : 0.02f;
        float s = p.weapon == WP_PISTOL ? 0.8f : 1.2f;
        Matrix m = Mul(T(0, my, mz), base);
        float rot = frand(0, PI_F);
        for (int k = 0; k < 3; k++)
            DrawPart(MS_CUBE, TX_WHITE, k == 0 ? Color{255, 255, 200, 255} : Color{255, 170, 40, 255},
                     Mul(S(0.03f * s, 0.22f * s, 0.02f), RZ(rot + k * 1.05f), m), 1.0f);
        DrawPart(MS_SPHERE, TX_WHITE, Color{255, 240, 180, 255}, Mul(S(0.06f * s), m), 1.0f);
    }
    g_emissiveBoost = 0.0f;
    EndMode3D();
}
