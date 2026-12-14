// Heads-up display and menu drawing (raylib's pixel font, scaled up).
#include "Hud.h"

#include <algorithm>
#include <cstdio>

void DrawTextOutlined(const char* text, int x, int y, int size, Color col, int outline) {
    Color shadow{0, 0, 0, col.a};
    for (int dy = -outline; dy <= outline; dy += outline)
        for (int dx = -outline; dx <= outline; dx += outline)
            if (dx || dy) DrawText(text, x + dx, y + dy, size, shadow);
    DrawText(text, x, y, size, col);
}

void DrawTextCentered(const char* text, int cx, int y, int size, Color col, int outline) {
    int w = MeasureText(text, size);
    DrawTextOutlined(text, cx - w / 2, y, size, col, outline);
}

namespace {

void Panel(int x, int y, int w, int h) {
    DrawRectangle(x, y, w, h, Color{10, 8, 16, 190});
    DrawRectangleLinesEx(Rectangle{(float)x, (float)y, (float)w, (float)h}, 2, Color{255, 190, 40, 200});
}

Color HealthColor(float hp) {
    if (hp > 100) return Color{90, 190, 255, 255};
    if (hp > 60) return Color{110, 255, 110, 255};
    if (hp > 30) return Color{255, 220, 60, 255};
    return Color{255, 70, 60, 255};
}

}  // namespace

void DrawHud(const Game& g, int sw, int sh) {
    const Player& p = g.player;
    float u = sh / 720.0f;
    auto S_ = [&](float v) { return (int)(v * u); };

    // full-screen flashes
    if (p.damageFlash > 0) DrawRectangle(0, 0, sw, sh, Color{200, 0, 0, (unsigned char)(p.damageFlash * 110)});
    if (p.pickupFlash > 0) DrawRectangle(0, 0, sw, sh, Color{255, 220, 80, (unsigned char)(p.pickupFlash * 60)});
    if (g.level.InSlime(p.pos)) DrawRectangle(0, 0, sw, sh, Color{60, 255, 40, 40});

    // crosshair
    if (!p.dead) {
        int cx = sw / 2, cy = sh / 2, gap = S_(5), len = S_(9), th = std::max(2, S_(2));
        Color ch{255, 255, 255, 220};
        DrawRectangle(cx - gap - len, cy - th / 2, len, th, ch);
        DrawRectangle(cx + gap, cy - th / 2, len, th, ch);
        DrawRectangle(cx - th / 2, cy - gap - len, th, len, ch);
        DrawRectangle(cx - th / 2, cy + gap, th, len, ch);
    }

    // bottom bar
    int barH = S_(96);
    int y0 = sh - barH;
    char buf[128];
    // health
    Panel(S_(12), y0, S_(220), barH - S_(12));
    DrawRectangle(S_(28), y0 + S_(30), S_(36), S_(12), Color{230, 30, 30, 255});
    DrawRectangle(S_(40), y0 + S_(18), S_(12), S_(36), Color{230, 30, 30, 255});
    snprintf(buf, sizeof buf, "%d", (int)ceilf(p.health));
    DrawTextOutlined(buf, S_(80), y0 + S_(10), S_(50), HealthColor(p.health), 3);
    DrawText("HEALTH", S_(82), y0 + S_(60), S_(20), Color{200, 200, 200, 255});
    // armor
    Panel(S_(240), y0, S_(200), barH - S_(12));
    DrawRectangle(S_(256), y0 + S_(18), S_(36), S_(38), Color{60, 130, 255, 255});
    DrawRectangle(S_(262), y0 + S_(24), S_(24), S_(26), Color{30, 60, 140, 255});
    snprintf(buf, sizeof buf, "%d", (int)p.armor);
    DrawTextOutlined(buf, S_(306), y0 + S_(10), S_(50), Color{120, 180, 255, 255}, 3);
    DrawText("ARMOR", S_(308), y0 + S_(60), S_(20), Color{200, 200, 200, 255});

    // weapon & ammo
    const WeaponDef& wd = kWeapons[p.weapon];
    int wx = sw - S_(470);
    Panel(wx, y0, S_(458), barH - S_(12));
    DrawText(wd.name, wx + S_(14), y0 + S_(8), S_(20), Color{255, 200, 60, 255});
    if (wd.ammo != AM_NONE) snprintf(buf, sizeof buf, "%d", p.ammo[wd.ammo]);
    else snprintf(buf, sizeof buf, "--");
    DrawTextOutlined(buf, wx + S_(14), y0 + S_(32), S_(40), WHITE, 3);
    // slots
    for (int i = 0; i < WP_COUNT; i++) {
        int bx = wx + S_(150) + i * S_(30), by = y0 + S_(36);
        Color bc = !p.has[i] ? Color{60, 60, 60, 255} : (i == p.weapon ? Color{255, 200, 40, 255} : Color{200, 200, 200, 255});
        DrawRectangleLines(bx, by, S_(26), S_(26), bc);
        snprintf(buf, sizeof buf, "%d", i + 1);
        DrawText(buf, bx + S_(8), by + S_(3), S_(20), bc);
    }
    // ammo table
    const char* an[AM_COUNT] = {"BUL", "SHL", "RKT"};
    for (int a = 0; a < AM_COUNT; a++) {
        snprintf(buf, sizeof buf, "%s %3d/%d", an[a], p.ammo[a], kAmmoMax[a]);
        bool cur = wd.ammo == a;
        DrawText(buf, wx + S_(310), y0 + S_(8) + a * S_(24), S_(20), cur ? Color{255, 220, 80, 255} : Color{170, 170, 170, 255});
    }
    // keycards
    Color kc[4] = {BLANK, Color{240, 40, 40, 255}, Color{50, 110, 255, 255}, Color{255, 230, 40, 255}};
    int kx = S_(452);
    for (int k = 1; k <= 3; k++) {
        if (!p.keys[k]) continue;
        DrawRectangle(kx, y0 + S_(14) + (k - 1) * S_(22), S_(30), S_(18), kc[k]);
        DrawRectangle(kx + S_(4), y0 + S_(18) + (k - 1) * S_(22), S_(22), S_(4), WHITE);
    }

    // jetpack fuel gauge
    if (p.jetpack) {
        int jx = S_(500), jw = S_(170);
        Panel(jx, y0, jw, barH - S_(12));
        Color jc = p.jetting ? Color{255, 170, 50, 255} : Color{255, 210, 90, 255};
        DrawText("JETPACK", jx + S_(14), y0 + S_(8), S_(20), jc);
        int bw = jw - S_(28), bh = S_(22), bx = jx + S_(14), by = y0 + S_(40);
        DrawRectangle(bx, by, bw, bh, Color{30, 26, 20, 255});
        Color fc = p.fuel > 30 ? Color{255, 150, 40, 255} : Color{255, 60, 40, 255};
        DrawRectangle(bx, by, (int)(bw * p.fuel / 100.0f), bh, fc);
        for (int k = 1; k < 5; k++) DrawRectangle(bx + bw * k / 5, by, 2, bh, Color{30, 26, 20, 255});
        DrawRectangleLines(bx, by, bw, bh, Color{255, 210, 90, 255});
    }

    // messages
    int my = S_(12);
    for (auto& m : g.messages) {
        Color c = Fade01(Color{255, 240, 180, 255}, Clamp(m.t, 0, 1));
        DrawTextOutlined(m.text.c_str(), S_(14), my, S_(20), c, 2);
        my += S_(24);
    }
    // stats
    snprintf(buf, sizeof buf, "KILLS %d/%d", p.kills, g.enemiesTotal);
    DrawTextOutlined(buf, sw - MeasureText(buf, S_(20)) - S_(14), S_(12), S_(20), Color{220, 220, 220, 255}, 2);
    int mins = (int)g.levelTime / 60, secs = (int)g.levelTime % 60;
    snprintf(buf, sizeof buf, "%02d:%02d", mins, secs);
    DrawTextOutlined(buf, sw - MeasureText(buf, S_(20)) - S_(14), S_(36), S_(20), Color{180, 180, 180, 255}, 2);

    // quip subtitle
    if (g.quipT > 0) {
        float a = Clamp(g.quipT, 0, 1);
        snprintf(buf, sizeof buf, "\"%s\"", g.quip.c_str());
        DrawTextCentered(buf, sw / 2, y0 - S_(46), S_(30), Fade01(Color{255, 210, 60, 255}, a), 3);
    }

    // boss bar
    if (g.boss && g.bossAwake && g.boss->state != AI_DEAD) {
        int bw = S_(600), bx = sw / 2 - bw / 2, by = S_(52);
        DrawTextCentered(g.boss->type == EN_CORE ? "MOTHERSHIP CORE" : "THE PIXEL WARLORD", sw / 2, by - S_(28), S_(20),
                         Color{255, 80, 60, 255}, 2);
        DrawRectangle(bx - 3, by - 3, bw + 6, S_(20) + 6, BLACK);
        DrawRectangle(bx, by, (int)(bw * Clamp(g.boss->hp / g.boss->maxHp, 0, 1)), S_(20), Color{220, 30, 40, 255});
        DrawRectangleLines(bx - 3, by - 3, bw + 6, S_(20) + 6, Color{255, 190, 40, 255});
    }

    if (p.dead && p.deadT > 1.0f) {
        DrawRectangle(0, 0, sw, sh, Color{60, 0, 0, (unsigned char)Clamp((p.deadT - 1) * 120, 0, 140)});
        DrawTextCentered("YOU GOT FRAGGED", sw / 2, sh / 2 - S_(70), S_(80), Color{255, 60, 40, 255}, 4);
        DrawTextCentered("Press ENTER or click to try again", sw / 2, sh / 2 + S_(30), S_(30), WHITE, 3);
    }
}

void DrawTitleLogo(int sw, int sh, float time) {
    float u = sh / 720.0f;
    const char* l1 = "HAIL TO THE";
    const char* l2 = "PIXEL";
    int s1 = (int)(60 * u), s2 = (int)(170 * u);
    int y = (int)(70 * u);
    DrawTextCentered(l1, sw / 2, y, s1, Color{255, 220, 80, 255}, (int)(4 * u));
    int w2 = MeasureText(l2, s2);
    int x2 = sw / 2 - w2 / 2;
    int y2 = y + (int)(64 * u);
    // chunky 3D extrusion
    for (int k = (int)(14 * u); k > 0; k -= 2) DrawText(l2, x2 + k, y2 + k, s2, Color{(unsigned char)(90 + k * 4), 20, 30, 255});
    Color hot{255, (unsigned char)(80 + 60 * (0.5f + 0.5f * sinf(time * 3))), 30, 255};
    DrawText(l2, x2, y2, s2, hot);
    DrawText(l2, x2, y2, s2, Fade01(Color{255, 255, 200, 255}, 0.15f + 0.1f * sinf(time * 7)));
    DrawTextCentered("AN ALIEN-STOMPING PIXEL-PUSHING 3D SHOOTER", sw / 2, y2 + s2 + (int)(14 * u), (int)(20 * u),
                     Color{200, 200, 255, 255}, 2);
}

void DrawMenu(const std::vector<std::string>& items, int selected, int sw, int y0, int size) {
    for (size_t i = 0; i < items.size(); i++) {
        bool sel = (int)i == selected;
        std::string t = sel ? "> " + items[i] + " <" : items[i];
        DrawTextCentered(t.c_str(), sw / 2, y0 + (int)i * (size + size / 2), size,
                         sel ? Color{255, 210, 60, 255} : Color{210, 210, 210, 255}, 3);
    }
}
