// Articulated 3D character models assembled from primitive meshes.
// Every model faces +Z in its local space; the feet sit on y = 0.
#include "Game.h"

namespace {

Color Hit(Color c, float flash) {
    float t = Clamp(flash, 0, 1);
    return Color{(unsigned char)(c.r + (255 - c.r) * t), (unsigned char)(c.g + (255 - c.g) * t),
                 (unsigned char)(c.b + (255 - c.b) * t), 255};
}

struct BipedStyle {
    float scale;
    Color skin, armor, accent, eye, dark;
    bool brute, warlord;
};

float EaseOut(float t) { return 1 - (1 - t) * (1 - t); }

void DrawBiped(Vector3 pos, float yaw, const CharPose& p, float flash, const BipedStyle& st) {
    const float sc = st.scale;
    const bool big = st.brute;
    float deathA = -1.45f * EaseOut(Clamp(p.death, 0, 1));
    Matrix root = Mul(Mul(S(sc), T(0, 0.12f * Clamp(p.death, 0, 1), 0)), RX(deathA), Mul(RY(yaw), T(pos)));

    Color skin = Hit(st.skin, flash), armor = Hit(st.armor, flash), accent = Hit(st.accent, flash),
          dark = Hit(st.dark, flash);

    float swing = sinf(p.walk) * 0.7f * p.walkAmt;
    float bob = fabsf(sinf(p.walk)) * 0.06f * p.walkAmt;
    float breathe = sinf(p.time * 2.0f) * 0.015f;
    float pelvisY = big ? 1.0f : 0.95f;

    Matrix pelvis = Mul(T(0, pelvisY + bob, 0), root);
    Box(pelvis, V3(0, 0, 0), V3(big ? 0.62f : 0.44f, 0.24f, 0.32f), dark);

    // ---- legs
    for (int side = -1; side <= 1; side += 2) {
        float legSwing = swing * side;
        float knee = fmaxf(0.0f, -sinf(p.walk + (side > 0 ? 0 : PI_F))) * 0.9f * p.walkAmt + 0.05f;
        Matrix hip = Mul(RX(legSwing), T(side * (big ? 0.2f : 0.13f), -0.05f, 0), pelvis);
        float tw = big ? 0.26f : 0.18f;
        Box(hip, V3(0, -0.23f, 0), V3(tw, 0.48f, tw + 0.02f), armor, TX_ARMOR);
        Matrix kn = Mul(RX(knee), T(0, -0.46f, 0), hip);
        Box(kn, V3(0, -0.22f, 0), V3(tw * 0.85f, 0.46f, tw * 0.9f), dark);
        Box(kn, V3(0, -0.45f, 0.06f), V3(tw + 0.02f, 0.1f, tw + 0.14f), Hit(Color{30, 30, 34, 255}, flash));
        Box(kn, V3(0, -0.05f, 0.1f), V3(tw * 0.9f, 0.14f, 0.06f), accent, TX_ARMOR);  // knee pad
    }

    // ---- torso
    float lean = 0.08f + p.pain * -0.35f + (big ? 0.12f : 0.0f);
    Matrix torso = Mul(RX(lean), T(0, 0.1f, 0), pelvis);
    float tw = big ? 0.86f : 0.5f, td = big ? 0.5f : 0.32f, th = big ? 0.72f : 0.6f;
    Box(torso, V3(0, th * 0.5f, 0), V3(tw, th + breathe, td), armor, TX_ARMOR);
    Box(torso, V3(0, th * 0.55f, td * 0.5f + 0.02f), V3(tw * 0.7f, th * 0.6f, 0.06f), accent, TX_ARMOR);
    Box(torso, V3(0, 0.03f, 0), V3(tw * 1.04f, 0.1f, td * 1.06f), dark);  // belt
    Box(torso, V3(0, th * 0.45f, -td * 0.5f - 0.08f), V3(tw * 0.55f, th * 0.55f, 0.16f), dark);  // back pack
    if (st.warlord) {
        // cape
        float flap = sinf(p.time * 3) * 0.08f;
        Box(Mul(RX(0.18f + flap), T(0, th, -td * 0.5f - 0.12f), torso), V3(0, -0.6f, 0), V3(tw * 1.1f, 1.25f, 0.05f),
            Hit(Color{150, 20, 30, 255}, flash));
    }

    // ---- head
    Matrix neck = Mul(RX(-lean * 0.6f + p.pain * 0.3f), T(0, th + 0.02f, 0.02f), torso);
    if (big) {
        Ball(neck, V3(0, 0.2f, 0.04f), V3(0.26f, 0.24f, 0.27f), skin, TX_SKIN);
        Box(neck, V3(0, 0.33f, 0), V3(0.5f, 0.16f, 0.5f), armor, TX_ARMOR);  // helmet
        Ball(neck, V3(0, 0.22f, 0.27f), V3(0.09f), Hit(st.eye, flash), TX_WHITE, 1.0f);  // cyclops eye
        for (int s = -1; s <= 1; s += 2) {
            DrawPart(MS_CONE, TX_WHITE, Hit(Color{240, 230, 200, 255}, flash),
                     Mul(S(0.04f, 0.18f, 0.04f), RX(-0.5f), T(s * 0.12f, 0.05f, 0.24f), neck));
        }
        if (st.warlord)
            for (int k = -2; k <= 2; k++)
                DrawPart(MS_CONE, TX_WHITE, Hit(Color{255, 200, 40, 255}, flash),
                         Mul(S(0.06f, 0.3f, 0.06f), RZ(k * -0.25f), T(k * 0.1f, 0.4f, 0), neck), 0.4f);
    } else {
        Ball(neck, V3(0, 0.2f, 0.02f), V3(0.2f, 0.24f, 0.21f), skin, TX_SKIN);
        Ball(neck, V3(0, 0.33f, -0.02f), V3(0.23f, 0.12f, 0.24f), dark);  // helmet dome
        for (int s = -1; s <= 1; s += 2)
            Ball(neck, V3(s * 0.085f, 0.24f, 0.17f), V3(0.065f, 0.05f, 0.04f), Hit(st.eye, flash), TX_WHITE, 1.0f);
        // mouth tentacles
        for (int k = -1; k <= 1; k++) {
            float wig = sinf(p.time * 6 + k * 1.7f) * 0.25f;
            DrawPart(MS_CYL, TX_SKIN, skin,
                     Mul(S(0.025f, 0.2f, 0.025f), RX(PI_F + 0.2f + wig), T(k * 0.06f, 0.1f, 0.16f), neck));
        }
        // antenna
        DrawPart(MS_CYL, TX_WHITE, dark, Mul(S(0.012f, 0.2f, 0.012f), RZ(0.3f), T(0.08f, 0.4f, -0.02f), neck));
        Ball(neck, V3(0.14f, 0.58f, -0.02f), V3(0.03f), Hit(st.eye, flash), TX_WHITE, 1.0f);
    }

    // ---- arms
    float sh = big ? 0.55f : 0.33f;
    for (int side = -1; side <= 1; side += 2) {
        bool right = side < 0;  // model faces +Z, so its right hand is at -X
        float idle = -swing * side * 0.8f;
        float armPitch, armYaw = 0, elbow;
        if (big && !right && p.attackSwing) {  // brute punch with the left fist
            armPitch = -1.6f; elbow = -0.1f;
        } else if (right || st.warlord) {
            armPitch = Lerp(idle, -1.5f, p.aim);
            elbow = Lerp(-0.25f, -0.05f, p.aim);
            armYaw = 0;
        } else {
            armPitch = Lerp(idle, big ? idle : -1.15f, p.aim);
            armYaw = big ? 0 : 0.55f * p.aim * side;
            elbow = Lerp(-0.25f, -0.6f, p.aim);
        }
        Matrix shoulder = Mul(Mul(RX(armPitch), RY(armYaw)), T(side * sh, th * 0.88f, 0), torso);
        float aw = big ? 0.24f : 0.14f;
        if (big) Ball(shoulder, V3(side * 0.06f, 0.04f, 0), V3(0.26f, 0.2f, 0.26f), accent, TX_ARMOR);
        else Box(shoulder, V3(side * 0.03f, 0.02f, 0), V3(0.2f, 0.12f, 0.22f), accent, TX_ARMOR);
        Box(shoulder, V3(0, -0.17f, 0), V3(aw, 0.36f, aw), skin, TX_SKIN);
        Matrix fore = Mul(RX(elbow), T(0, -0.34f, 0), shoulder);
        Box(fore, V3(0, -0.16f, 0), V3(aw * 0.92f, 0.32f, aw * 0.92f), armor, TX_ARMOR);
        Matrix hand = Mul(T(0, -0.33f, 0), fore);
        bool cannon = big && (right || st.warlord);
        if (cannon) {
            DrawPart(MS_CYL, TX_GRUNGE, dark, Mul(S(0.17f, 0.75f, 0.17f), RX(PI_F), T(0, 0.15f, 0), hand));
            DrawPart(MS_CYL, TX_GRUNGE, Hit(Color{60, 60, 66, 255}, flash),
                     Mul(S(0.12f, 0.2f, 0.12f), RX(PI_F), T(0, -0.55f, 0), hand));
            Ball(hand, V3(0, -0.6f, 0), V3(0.09f), Hit(Color{255, 120, 40, 255}, flash), TX_WHITE, 1.0f);
            if (p.muzzle > 0) Ball(hand, V3(0, -0.85f, 0), V3(0.35f * p.muzzle + 0.1f), Color{255, 200, 80, 255}, TX_WHITE, 1.0f);
        } else if (big) {
            Box(hand, V3(0, -0.06f, 0), V3(0.3f, 0.26f, 0.3f), skin, TX_SKIN);  // fist
        } else {
            Box(hand, V3(0, -0.04f, 0), V3(0.12f, 0.12f, 0.12f), Hit(Color{30, 30, 30, 255}, flash));
            if (right) {
                // plasma rifle held along the forearm direction
                Box(hand, V3(0, -0.18f, 0.06f), V3(0.08f, 0.5f, 0.12f), Hit(Color{70, 76, 90, 255}, flash), TX_GRUNGE);
                Box(hand, V3(0, -0.12f, 0.14f), V3(0.05f, 0.18f, 0.08f), Hit(Color{70, 76, 90, 255}, flash));
                Box(hand, V3(0, -0.3f, 0.06f), V3(0.09f, 0.08f, 0.13f), Hit(Color{40, 230, 200, 255}, flash), TX_WHITE, 0.8f);
                if (p.muzzle > 0) Ball(hand, V3(0, -0.5f, 0.06f), V3(0.16f * p.muzzle + 0.05f), Color{120, 255, 230, 255}, TX_WHITE, 1.0f);
            }
        }
    }
}

}  // namespace

void DrawTrooper(Vector3 pos, float yaw, const CharPose& p, float flash) {
    BipedStyle st{1.0f, Color{110, 200, 80, 255}, Color{170, 40, 40, 255}, Color{220, 170, 40, 255},
                  Color{255, 240, 60, 255}, Color{50, 48, 60, 255}, false, false};
    DrawBiped(pos, yaw, p, flash, st);
}

void DrawBrute(Vector3 pos, float yaw, const CharPose& p, float flash, bool warlord) {
    BipedStyle st = warlord
        ? BipedStyle{2.3f, Color{200, 80, 70, 255}, Color{110, 110, 130, 255}, Color{255, 200, 50, 255},
                     Color{255, 40, 30, 255}, Color{70, 50, 60, 255}, true, true}
        : BipedStyle{1.25f, Color{150, 90, 190, 255}, Color{200, 160, 50, 255}, Color{120, 120, 130, 255},
                     Color{255, 60, 40, 255}, Color{60, 40, 60, 255}, true, false};
    DrawBiped(pos, yaw, p, flash, st);
}

void DrawDrone(Vector3 pos, float yaw, const CharPose& p, float flash) {
    Matrix root = Mul(RZ(sinf(p.time * 2.3f) * 0.12f), RY(yaw), T(pos.x, pos.y + sinf(p.hover) * 0.15f, pos.z));
    Color body = Hit(Color{120, 125, 140, 255}, flash);
    Color dark = Hit(Color{50, 52, 60, 255}, flash);
    Ball(root, V3(0, 0, 0), V3(0.45f, 0.4f, 0.45f), body, TX_ARMOR);
    Ball(root, V3(0, 0, 0.3f), V3(0.26f), dark);
    Ball(root, V3(0, 0, 0.42f), V3(0.17f), Hit(Color{255, 40, 40, 255}, flash), TX_WHITE, 1.0f);
    Ball(root, V3(0, 0, 0.55f), V3(0.06f), Color{255, 230, 200, 255}, TX_WHITE, 1.0f);
    // spinning ring
    DrawPart(MS_TORUS, TX_GRUNGE, dark, Mul(S(0.62f, 0.62f, 0.62f), RX(PI_F / 2), RY(p.time * 6), root));
    // fins
    for (int k = 0; k < 3; k++) {
        float a = k * 2.0944f + p.time * 1.5f;
        DrawPart(MS_CUBE, TX_GRUNGE, body, Mul(S(0.06f, 0.3f, 0.35f), RY(a), Mul(T(sinf(a) * 0.5f, -0.3f, cosf(a) * 0.5f), root)));
    }
    // gun pod
    DrawPart(MS_CYL, TX_GRUNGE, dark, Mul(S(0.07f, 0.4f, 0.07f), RX(PI_F / 2), T(0, -0.32f, 0.05f), root));
    if (p.muzzle > 0) Ball(root, V3(0, -0.32f, 0.5f), V3(0.14f * p.muzzle + 0.04f), Color{255, 120, 255, 255}, TX_WHITE, 1.0f);
}

// The mothership reactor core: pedestal, pylons, a pulsing energy sphere and spinning rings.
void DrawCore(Vector3 pos, float time, float flash, float hpFrac) {
    Matrix base = T(pos);
    Color metal = Hit(Color{90, 96, 112, 255}, flash), dark = Hit(Color{44, 46, 56, 255}, flash);
    float pulse = 0.5f + 0.5f * sinf(time * (4.0f + (1.0f - hpFrac) * 8.0f));
    DrawPart(MS_CYL, TX_METAL, dark, Mul(S(2.4f, 0.7f, 2.4f), base));
    DrawPart(MS_CYL, TX_METAL, metal, Mul(S(1.7f, 0.6f, 1.7f), T(0, 0.7f, 0), base));
    DrawPart(MS_CYL, TX_WHITE, Hit(Color{255, 60, 220, 255}, flash), Mul(S(1.75f, 0.08f, 1.75f), T(0, 1.2f, 0), base), 1.0f);
    for (int k = 0; k < 4; k++) {  // pylons leaning in toward the sphere
        float a = k * PI_F / 2 + PI_F / 4;
        Matrix py = Mul(RZ(0.35f), RY(-a), T(cosf(a) * 2.1f, 0.5f, sinf(a) * 2.1f), base);
        Box(py, V3(0, 1.6f, 0), V3(0.35f, 3.2f, 0.35f), metal, TX_METAL);
        Ball(py, V3(0, 3.3f, 0), V3(0.22f), Hit(Color{255, 120, 255, 255}, flash), TX_WHITE, 1.0f);
    }
    Matrix core = Mul(T(0, 3.2f, 0), base);
    float r = 1.15f + pulse * 0.12f;
    Ball(core, V3(0, 0, 0), V3(r), Hit(Color{220, 40, 200, 255}, flash), TX_HIVE, 0.85f);
    Ball(core, V3(0, 0, 0), V3(r * 0.6f), Color{255, 230, 255, 255}, TX_WHITE, 1.0f);
    for (int k = 0; k < 3; k++) {
        Matrix ring = Mul(S(1.9f + k * 0.25f), Mul(RX(time * (0.8f + k * 0.5f) + k), RZ(k * 1.1f)), core);
        DrawPart(MS_TORUS, TX_GRUNGE, Hit(Color{255, 200, 80, 255}, flash), ring, 0.6f);
    }
    // energy beam into the sky
    DrawPart(MS_CYL, TX_WHITE, Color{255, 120, 255, 255}, Mul(S(0.18f + pulse * 0.08f, 60.0f, 0.18f + pulse * 0.08f), T(0, 4.0f, 0), base), 1.0f);
}

// Twin-tank jetpack (world pickup).
void DrawJetpack(Matrix base, bool lit) {
    Color tank{200, 200, 210, 255}, dark{50, 52, 60, 255};
    for (int s = -1; s <= 1; s += 2) {
        DrawPart(MS_CYL, TX_METAL, tank, Mul(S(0.14f, 0.6f, 0.14f), T(s * 0.17f, 0.0f, 0), base));
        DrawPart(MS_CONE, TX_GRUNGE, Color{230, 60, 40, 255}, Mul(S(0.14f, 0.18f, 0.14f), T(s * 0.17f, 0.6f, 0), base), 0.2f);
        DrawPart(MS_CONE, TX_GRUNGE, dark, Mul(S(0.1f, 0.16f, 0.1f), RX(PI_F), T(s * 0.17f, 0.0f, 0), base));
        if (lit) Ball(base, V3(s * 0.17f, -0.2f, 0), V3(0.07f, 0.12f, 0.07f), Color{255, 170, 60, 255}, TX_WHITE, 1.0f);
    }
    Box(base, V3(0, 0.3f, -0.1f), V3(0.2f, 0.5f, 0.1f), dark, TX_METAL);
    Box(base, V3(0, 0.42f, -0.16f), V3(0.12f, 0.08f, 0.02f), Color{60, 255, 120, 255}, TX_WHITE, 1.0f);
    for (int s = -1; s <= 1; s += 2) Box(base, V3(s * 0.12f, 0.35f, 0.1f), V3(0.04f, 0.5f, 0.04f), Color{110, 70, 40, 255});
}
