// Procedural pixel-art textures, primitive meshes and the lighting shader.
#include "Assets.h"

#include "rlgl.h"

#include <cstring>

Assets G;
std::vector<PartRec>* g_partSink = nullptr;
float g_emissiveBoost = 0.0f;
Rng g_rng;

// ---------------------------------------------------------------------------
// Shader: per-pixel point lights + moon light + exponential fog.
// ---------------------------------------------------------------------------
static const char* kVS = R"(
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
out vec3 fragPosition;
out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragNormal;
void main() {
    fragPosition = vec3(matModel * vec4(vertexPosition, 1.0));
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    fragNormal = normalize(mat3(matNormal) * vertexNormal);
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

static const char* kFS = R"(
#define MAXL 16
in vec3 fragPosition;
in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragNormal;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec3 viewPos;
uniform vec3 ambient;
uniform vec3 sunDir;
uniform vec3 sunColor;
uniform int lightCount;
uniform vec3 lightPos[MAXL];
uniform vec3 lightColor[MAXL];
uniform float lightRadius[MAXL];
uniform vec3 fogColor;
uniform float fogDensity;
uniform float emissive;
uniform float time;
out vec4 finalColor;
void main() {
    vec4 tex = texture(texture0, fragTexCoord) * colDiffuse * fragColor;
    if (tex.a < 0.5) discard;
    vec3 n = normalize(fragNormal);
    if (!gl_FrontFacing) n = -n;
    vec3 light = ambient + sunColor * max(dot(n, -sunDir), 0.0);
    for (int i = 0; i < lightCount; i++) {
        vec3 d = lightPos[i] - fragPosition;
        float dist = length(d);
        float att = clamp(1.0 - dist / lightRadius[i], 0.0, 1.0);
        att *= att;
        float ndl = max(dot(n, d / max(dist, 0.001)), 0.0) * 0.85 + 0.15;
        light += lightColor[i] * att * ndl;
    }
    vec3 col = tex.rgb * mix(light, vec3(1.0), emissive);
    // gentle colour quantisation for the pixel look
    col = floor(col * 24.0 + 0.5) / 24.0;
    float dist = length(viewPos - fragPosition);
    float f = 1.0 - exp(-fogDensity * dist);
    col = mix(col, fogColor, clamp(f, 0.0, 1.0));
    finalColor = vec4(col, tex.a);
}
)";

// ---------------------------------------------------------------------------
// Texture painting helpers
// ---------------------------------------------------------------------------
namespace {

struct Canvas {
    Image img;
    Color* px;
    int w, h;
    Canvas(int w_, int h_, Color c) : w(w_), h(h_) {
        img = GenImageColor(w, h, c);
        px = (Color*)img.data;
    }
    void set(int x, int y, Color c) {
        x = ((x % w) + w) % w;
        y = ((y % h) + h) % h;
        px[y * w + x] = c;
    }
    Color get(int x, int y) const {
        x = ((x % w) + w) % w;
        y = ((y % h) + h) % h;
        return px[y * w + x];
    }
    void rect(int x, int y, int rw, int rh, Color c) {
        for (int j = 0; j < rh; j++)
            for (int i = 0; i < rw; i++) set(x + i, y + j, c);
    }
    void noise(float amt) {
        for (int i = 0; i < w * h; i++) px[i] = ColorScale(px[i], 1.0f + frand(-amt, amt));
    }
    Texture2D upload() {
        Texture2D t = LoadTextureFromImage(img);
        SetTextureFilter(t, TEXTURE_FILTER_POINT);
        SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
        UnloadImage(img);
        return t;
    }
};

Color Mix(Color a, Color b, float t) {
    return Color{(unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t),
                 (unsigned char)(a.b + (b.b - a.b) * t), 255};
}

Texture2D MakeBrick() {
    Canvas c(64, 64, Color{70, 64, 60, 255});
    for (int row = 0; row < 8; row++) {
        int off = (row & 1) ? 8 : 0;
        for (int b = -1; b < 4; b++) {
            Color bc = Mix(Color{150, 62, 44, 255}, Color{112, 44, 34, 255}, frand());
            c.rect(b * 16 + off + 1, row * 8 + 1, 15, 7, bc);
            // highlight on top edge
            for (int i = 1; i < 15; i++) c.set(b * 16 + off + i, row * 8 + 1, ColorScale(bc, 1.2f));
        }
    }
    c.noise(0.12f);
    return c.upload();
}

Texture2D MakeMetal(Color base) {
    Canvas c(64, 64, base);
    for (int py = 0; py < 2; py++)
        for (int pxl = 0; pxl < 2; pxl++) {
            int x0 = pxl * 32, y0 = py * 32;
            for (int i = 0; i < 32; i++) {
                c.set(x0 + i, y0, ColorScale(base, 1.35f));
                c.set(x0, y0 + i, ColorScale(base, 1.25f));
                c.set(x0 + i, y0 + 31, ColorScale(base, 0.55f));
                c.set(x0 + 31, y0 + i, ColorScale(base, 0.6f));
            }
            int rv[4][2] = {{3, 3}, {28, 3}, {3, 28}, {28, 28}};
            for (auto& r : rv) {
                c.set(x0 + r[0], y0 + r[1], ColorScale(base, 1.6f));
                c.set(x0 + r[0] + 1, y0 + r[1] + 1, ColorScale(base, 0.5f));
            }
        }
    for (int k = 0; k < 40; k++) {  // scratches
        int x = g_rng.i(0, 63), y = g_rng.i(0, 63), len = g_rng.i(2, 6);
        for (int i = 0; i < len; i++) c.set(x + i, y + i / 2, ColorScale(base, 1.15f));
    }
    c.noise(0.07f);
    return c.upload();
}

Texture2D MakeConcrete() {
    // Skyscraper facade with lit / dark windows.
    Canvas c(64, 64, Color{96, 96, 104, 255});
    c.noise(0.1f);
    for (int wy = 0; wy < 2; wy++)
        for (int wx = 0; wx < 2; wx++) {
            float r = frand();
            Color wc = r < 0.35f ? Color{255, 214, 120, 255}
                     : r < 0.5f  ? Color{120, 200, 255, 255}
                                 : Color{24, 26, 40, 255};
            int x0 = wx * 32 + 6, y0 = wy * 32 + 6;
            c.rect(x0 - 1, y0 - 1, 22, 22, Color{60, 60, 66, 255});
            c.rect(x0, y0, 20, 20, wc);
            c.rect(x0 + 9, y0, 2, 20, Color{60, 60, 66, 255});
            c.rect(x0, y0 + 9, 20, 2, Color{60, 60, 66, 255});
        }
    return c.upload();
}

Texture2D MakeTech() {
    Canvas c(64, 64, Color{52, 60, 76, 255});
    c.noise(0.06f);
    for (int i = 0; i < 64; i++) {
        c.set(i, 0, Color{90, 100, 120, 255});
        c.set(i, 31, Color{30, 34, 44, 255});
        c.set(i, 32, Color{90, 100, 120, 255});
        c.set(i, 63, Color{30, 34, 44, 255});
    }
    // glowing conduits
    c.rect(6, 10, 52, 3, Color{40, 230, 220, 255});
    c.rect(6, 44, 20, 3, Color{255, 60, 140, 255});
    c.rect(36, 44, 22, 3, Color{40, 230, 220, 255});
    for (int k = 0; k < 6; k++) c.rect(8 + k * 9, 18, 5, 8, Color{24, 28, 36, 255});
    return c.upload();
}

Texture2D MakeHive() {
    Canvas c(64, 64, Color{70, 40, 80, 255});
    // organic cells (voronoi-ish)
    Vector2 pts[14];
    for (auto& p : pts) p = Vector2{frand(0, 64), frand(0, 64)};
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float d1 = 1e9f, d2 = 1e9f;
            for (auto& p : pts)
                for (int oy = -1; oy <= 1; oy++)
                    for (int ox = -1; ox <= 1; ox++) {
                        float dx = x - (p.x + ox * 64), dy = y - (p.y + oy * 64);
                        float d = sqrtf(dx * dx + dy * dy);
                        if (d < d1) { d2 = d1; d1 = d; } else if (d < d2) d2 = d;
                    }
            float edge = d2 - d1;
            Color base = Mix(Color{110, 50, 120, 255}, Color{60, 30, 70, 255}, Clamp(d1 / 14.0f, 0, 1));
            if (edge < 2.0f) base = Color{40, 20, 40, 255};
            if (d1 < 3.0f) base = Color{200, 255, 120, 255};
            c.set(x, y, base);
        }
    c.noise(0.08f);
    return c.upload();
}

Texture2D MakeFloorTiles() {
    Canvas c(64, 64, Color{0, 0, 0, 255});
    for (int ty = 0; ty < 4; ty++)
        for (int tx = 0; tx < 4; tx++) {
            Color col = ((tx + ty) & 1) ? Color{40, 36, 54, 255} : Color{150, 140, 150, 255};
            c.rect(tx * 16, ty * 16, 16, 16, col);
            for (int i = 0; i < 16; i++) {
                c.set(tx * 16 + i, ty * 16, ColorScale(col, 0.7f));
                c.set(tx * 16, ty * 16 + i, ColorScale(col, 0.7f));
            }
        }
    c.noise(0.1f);
    return c.upload();
}

Texture2D MakeGrate() {
    Canvas c(64, 64, Color{20, 22, 26, 255});
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            bool bar = (x % 8) < 2 || (y % 16) < 3;
            if (bar) c.set(x, y, ((x + y) % 8 == 0) ? Color{130, 134, 140, 255} : Color{92, 96, 104, 255});
        }
    c.noise(0.08f);
    return c.upload();
}

Texture2D MakeAsphalt() {
    Canvas c(64, 64, Color{46, 46, 52, 255});
    c.noise(0.25f);
    for (int k = 0; k < 30; k++) c.set(g_rng.i(0, 63), g_rng.i(0, 63), Color{80, 80, 86, 255});
    c.rect(30, 4, 4, 22, Color{220, 190, 60, 255});  // lane marking
    c.rect(30, 38, 4, 22, Color{220, 190, 60, 255});
    return c.upload();
}

Texture2D MakeSidewalk() {
    Canvas c(64, 64, Color{120, 118, 112, 255});
    c.noise(0.08f);
    for (int i = 0; i < 64; i++) {
        c.set(i, 0, Color{80, 78, 74, 255});
        c.set(0, i, Color{80, 78, 74, 255});
        c.set(i, 32, Color{90, 88, 84, 255});
        c.set(32, i, Color{90, 88, 84, 255});
    }
    return c.upload();
}

Texture2D MakeCeiling() {
    Canvas c(64, 64, Color{150, 150, 140, 255});
    c.noise(0.06f);
    for (int i = 0; i < 64; i++) {
        c.set(i, 0, Color{112, 112, 106, 255});
        c.set(0, i, Color{112, 112, 106, 255});
        c.set(i, 32, Color{118, 118, 112, 255});
        c.set(32, i, Color{118, 118, 112, 255});
    }
    for (int k = 0; k < 120; k++) c.set(g_rng.i(0, 63), g_rng.i(0, 63), Color{128, 128, 120, 255});
    return c.upload();
}

Texture2D MakeSlime() {
    Canvas c(64, 64, Color{70, 220, 40, 255});
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float v = sinf(x * 0.3f) * cosf(y * 0.25f) + sinf((x + y) * 0.17f);
            c.set(x, y, Mix(Color{40, 150, 30, 255}, Color{150, 255, 90, 255}, Clamp(v * 0.3f + 0.5f, 0, 1)));
        }
    for (int k = 0; k < 10; k++) {
        int bx = g_rng.i(0, 63), by = g_rng.i(0, 63);
        c.rect(bx, by, 3, 3, Color{210, 255, 170, 255});
    }
    return c.upload();
}

Texture2D MakeDoor(Color stripe) {
    Canvas c(64, 64, Color{110, 112, 118, 255});
    c.noise(0.06f);
    // hazard band
    for (int y = 26; y < 38; y++)
        for (int x = 0; x < 64; x++) c.set(x, y, (((x + y) / 6) & 1) ? stripe : Color{20, 20, 20, 255});
    for (int x = 0; x < 64; x++) {
        c.set(x, 2, Color{160, 160, 170, 255});
        c.set(x, 61, Color{50, 50, 55, 255});
    }
    for (int y = 0; y < 64; y++) {
        c.set(31, y, Color{40, 40, 44, 255});
        c.set(32, y, Color{150, 150, 160, 255});
    }
    return c.upload();
}

Texture2D MakeCrate() {
    Canvas c(64, 64, Color{150, 104, 54, 255});
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            Color w = ((y / 8) & 1) ? Color{160, 112, 60, 255} : Color{138, 96, 50, 255};
            c.set(x, y, w);
        }
    c.noise(0.1f);
    for (int i = 0; i < 64; i++) {
        for (int t = 0; t < 5; t++) {
            c.set(i, t, Color{96, 64, 34, 255});
            c.set(i, 63 - t, Color{96, 64, 34, 255});
            c.set(t, i, Color{96, 64, 34, 255});
            c.set(63 - t, i, Color{96, 64, 34, 255});
        }
        for (int t = -2; t <= 2; t++) c.set(i + t, i, Color{110, 74, 40, 255});
    }
    return c.upload();
}

Texture2D MakeExit() {
    Canvas c(64, 64, Color{80, 84, 92, 255});
    c.noise(0.05f);
    c.rect(12, 6, 40, 14, Color{20, 20, 20, 255});
    ImageDrawText(&c.img, "EXIT", 16, 8, 10, Color{255, 60, 40, 255});
    // big red button
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float d = sqrtf((x - 32.f) * (x - 32.f) + (y - 40.f) * (y - 40.f));
            if (d < 14) c.set(x, y, Color{230, 230, 40, 255});
            if (d < 11) c.set(x, y, d < 5 ? Color{255, 120, 110, 255} : Color{210, 20, 20, 255});
        }
    return c.upload();
}

Texture2D MakeSky() {
    // Rows 0..63: zenith -> horizon. Rows 64..127: horizon -> nadir (city glow fading out).
    Canvas c(256, 128, BLACK);
    for (int y = 0; y < 128; y++) {
        Color col;
        if (y < 64) {
            float t = y / 63.0f;
            Color top{10, 5, 26, 255}, mid{64, 18, 86, 255}, hor{255, 110, 60, 255};
            col = t < 0.65f ? Mix(top, mid, t / 0.65f) : Mix(mid, hor, (t - 0.65f) / 0.35f);
        } else {
            float t = (y - 64) / 63.0f;
            col = Mix(Color{120, 50, 60, 255}, Color{14, 8, 18, 255}, fminf(1.0f, t * 3));
        }
        for (int x = 0; x < 256; x++) c.set(x, y, col);
    }
    for (int k = 0; k < 260; k++) {
        int x = g_rng.i(0, 255), y = g_rng.i(0, 44);
        c.set(x, y, frand() < 0.2f ? Color{255, 220, 255, 255} : Color{190, 190, 255, 255});
    }
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 256; x++) {
            float d = sqrtf((x - 60.f) * (x - 60.f) * 0.5f + (y - 22.f) * (y - 22.f));
            if (d < 7) c.set(x, y, d < 5.5f ? Color{255, 240, 220, 255} : Color{255, 180, 200, 255});
        }
    // distant skyline silhouettes just above the horizon
    for (int x = 0; x < 256;) {
        int bw = g_rng.i(4, 12), bh = g_rng.i(3, 12);
        for (int i = 0; i < bw && x + i < 256; i++)
            for (int j = 0; j < bh; j++) {
                bool win = ((i % 3) == 1) && ((j % 3) == 1) && frand() < 0.4f;
                c.set(x + i, 63 - j, win ? Color{255, 200, 110, 255} : Color{24, 12, 34, 255});
            }
        x += bw + g_rng.i(0, 3);
    }
    return c.upload();
}

Texture2D MakeBarrel() {
    Canvas c(64, 64, Color{190, 70, 30, 255});
    c.noise(0.08f);
    for (int x = 0; x < 64; x++) {
        for (int t = 0; t < 3; t++) {
            c.set(x, 8 + t, Color{120, 40, 20, 255});
            c.set(x, 54 + t, Color{120, 40, 20, 255});
        }
    }
    // hazard diamond
    for (int y = 20; y < 44; y++)
        for (int x = 20; x < 44; x++)
            if (fabsf(x - 32.f) + fabsf(y - 32.f) < 12) c.set(x, y, Color{250, 220, 40, 255});
    c.rect(31, 25, 2, 9, BLACK);
    c.rect(31, 36, 2, 2, BLACK);
    return c.upload();
}

Texture2D MakeMedkit() {
    Canvas c(32, 32, Color{235, 235, 235, 255});
    c.noise(0.04f);
    c.rect(13, 6, 6, 20, Color{220, 30, 30, 255});
    c.rect(6, 13, 20, 6, Color{220, 30, 30, 255});
    return c.upload();
}

Texture2D MakeGrunge() {
    Canvas c(32, 32, WHITE);
    for (int i = 0; i < 32 * 32; i++) {
        unsigned char v = (unsigned char)(200 + g_rng.i(0, 55));
        c.px[i] = Color{v, v, v, 255};
    }
    return c.upload();
}

Texture2D MakeSkin() {
    Canvas c(32, 32, WHITE);
    for (int i = 0; i < 32 * 32; i++) {
        unsigned char v = (unsigned char)(215 + g_rng.i(0, 40));
        c.px[i] = Color{v, v, v, 255};
    }
    for (int k = 0; k < 14; k++) {  // spots
        int x = g_rng.i(0, 31), y = g_rng.i(0, 31);
        c.rect(x, y, 2, 2, Color{150, 150, 150, 255});
    }
    return c.upload();
}

Texture2D MakeArmor() {
    Canvas c(32, 32, WHITE);
    c.noise(0.05f);
    for (int i = 0; i < 32; i++) {
        c.set(i, 15, Color{140, 140, 140, 255});
        c.set(i, 16, Color{255, 255, 255, 255});
        c.set(15, i, Color{140, 140, 140, 255});
    }
    return c.upload();
}

// Sky dome with a simple lat/long mapping: v = 0 at the zenith, 0.5 at the horizon.
Mesh GenSkyDome(int rings, int segs) {
    std::vector<float> v, t, n;
    auto P = [&](int r, int s) {
        float lat = PI_F * r / rings;            // 0 = top pole
        float lon = 2 * PI_F * s / segs;
        return Vector3{sinf(lat) * cosf(lon), cosf(lat), sinf(lat) * sinf(lon)};
    };
    auto push = [&](int r, int s) {
        Vector3 p = P(r, s);
        v.insert(v.end(), {p.x, p.y, p.z});
        n.insert(n.end(), {-p.x, -p.y, -p.z});
        t.insert(t.end(), {2.0f * s / segs, (float)r / rings});
    };
    for (int r = 0; r < rings; r++)
        for (int s = 0; s < segs; s++) {
            push(r, s); push(r + 1, s); push(r + 1, s + 1);
            push(r, s); push(r + 1, s + 1); push(r, s + 1);
        }
    Mesh m{};
    m.vertexCount = (int)v.size() / 3;
    m.triangleCount = m.vertexCount / 3;
    m.vertices = (float*)MemAlloc((unsigned)(v.size() * sizeof(float)));
    m.normals = (float*)MemAlloc((unsigned)(n.size() * sizeof(float)));
    m.texcoords = (float*)MemAlloc((unsigned)(t.size() * sizeof(float)));
    memcpy(m.vertices, v.data(), v.size() * sizeof(float));
    memcpy(m.normals, n.data(), n.size() * sizeof(float));
    memcpy(m.texcoords, t.data(), t.size() * sizeof(float));
    UploadMesh(&m, false);
    return m;
}

}  // namespace

// ---------------------------------------------------------------------------
void Assets::Load() {
    g_rng.s = 12345;
    tex[TX_WHITE] = Canvas(4, 4, WHITE).upload();
    tex[TX_GRUNGE] = MakeGrunge();
    tex[TX_BRICK] = MakeBrick();
    tex[TX_METAL] = MakeMetal(Color{96, 100, 110, 255});
    tex[TX_CONCRETE] = MakeConcrete();
    tex[TX_TECH] = MakeTech();
    tex[TX_HIVE] = MakeHive();
    tex[TX_FLOOR] = MakeFloorTiles();
    tex[TX_GRATE] = MakeGrate();
    tex[TX_ASPHALT] = MakeAsphalt();
    tex[TX_SIDEWALK] = MakeSidewalk();
    tex[TX_CEILING] = MakeCeiling();
    tex[TX_SLIME] = MakeSlime();
    tex[TX_DOOR] = MakeDoor(Color{240, 200, 30, 255});
    tex[TX_DOOR_RED] = MakeDoor(Color{230, 30, 30, 255});
    tex[TX_DOOR_BLUE] = MakeDoor(Color{40, 90, 255, 255});
    tex[TX_DOOR_YELLOW] = MakeDoor(Color{255, 240, 40, 255});
    tex[TX_CRATE] = MakeCrate();
    tex[TX_EXIT] = MakeExit();
    tex[TX_SKY] = MakeSky();
    tex[TX_BARREL] = MakeBarrel();
    tex[TX_MEDKIT] = MakeMedkit();
    tex[TX_SKIN] = MakeSkin();
    tex[TX_ARMOR] = MakeArmor();

    mesh[MS_CUBE] = GenMeshCube(1, 1, 1);
    mesh[MS_SPHERE] = GenMeshSphere(1, 8, 10);
    mesh[MS_CYL] = GenMeshCylinder(1, 1, 10);
    mesh[MS_CONE] = GenMeshCone(1, 1, 10);
    mesh[MS_TORUS] = GenMeshTorus(0.25f, 1.0f, 12, 6);
    mesh[MS_SKY] = GenSkyDome(16, 32);

#if defined(__EMSCRIPTEN__)
    const std::string header = "#version 300 es\nprecision highp float;\nprecision highp int;\n";  // WebGL 2
#else
    const std::string header = "#version 330\n";
#endif
    shader = LoadShaderFromMemory((header + kVS).c_str(), (header + kFS).c_str());
    shader.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(shader, "matModel");
    shader.locs[SHADER_LOC_MATRIX_NORMAL] = GetShaderLocation(shader, "matNormal");
    shader.locs[SHADER_LOC_VECTOR_VIEW] = GetShaderLocation(shader, "viewPos");
    locViewPos = shader.locs[SHADER_LOC_VECTOR_VIEW];
    locAmbient = GetShaderLocation(shader, "ambient");
    locSunDir = GetShaderLocation(shader, "sunDir");
    locSunColor = GetShaderLocation(shader, "sunColor");
    locLightCount = GetShaderLocation(shader, "lightCount");
    locLightPos = GetShaderLocation(shader, "lightPos");
    locLightColor = GetShaderLocation(shader, "lightColor");
    locLightRadius = GetShaderLocation(shader, "lightRadius");
    locFogColor = GetShaderLocation(shader, "fogColor");
    locFogDensity = GetShaderLocation(shader, "fogDensity");
    locEmissive = GetShaderLocation(shader, "emissive");
    locTime = GetShaderLocation(shader, "time");

    mat = LoadMaterialDefault();
    mat.shader = shader;
    SetEmissive(0.0f);
}

void Assets::Unload() {
    for (auto& t : tex) UnloadTexture(t);
    for (auto& m : mesh) UnloadMesh(m);
    mat.shader = Shader{rlGetShaderIdDefault(), rlGetShaderLocsDefault()};
    UnloadShader(shader);
}

void Assets::SetEmissive(float e) {
    if (e == curEmissive) return;
    curEmissive = e;
    SetShaderValue(shader, locEmissive, &e, SHADER_UNIFORM_FLOAT);
}

void Assets::SetFog(float density) { SetShaderValue(shader, locFogDensity, &density, SHADER_UNIFORM_FLOAT); }

void Assets::SetFrameUniforms(Vector3 viewPos, Vector3 ambient, Vector3 sunDir, Vector3 sunColor,
                              Vector3 fogColor, float fogDens, const std::vector<LightSrc>& lights,
                              float time) {
    fogDensity = fogDens;
    SetShaderValue(shader, locViewPos, &viewPos, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, locAmbient, &ambient, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, locSunDir, &sunDir, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, locSunColor, &sunColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, locFogColor, &fogColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, locFogDensity, &fogDens, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, locTime, &time, SHADER_UNIFORM_FLOAT);
    int n = (int)std::min<size_t>(lights.size(), MAX_LIGHTS);
    Vector3 pos[MAX_LIGHTS], col[MAX_LIGHTS];
    float rad[MAX_LIGHTS];
    for (int i = 0; i < n; i++) {
        pos[i] = lights[i].pos;
        col[i] = lights[i].color;
        rad[i] = lights[i].radius;
    }
    SetShaderValue(shader, locLightCount, &n, SHADER_UNIFORM_INT);
    if (n > 0) {
        SetShaderValueV(shader, locLightPos, pos, SHADER_UNIFORM_VEC3, n);
        SetShaderValueV(shader, locLightColor, col, SHADER_UNIFORM_VEC3, n);
        SetShaderValueV(shader, locLightRadius, rad, SHADER_UNIFORM_FLOAT, n);
    }
}

void DrawMeshTex(const Mesh& m, TexId t, Color c, Matrix xf, float emissive) {
    G.SetEmissive(emissive);
    G.mat.maps[MATERIAL_MAP_DIFFUSE].texture = G.tex[t];
    G.mat.maps[MATERIAL_MAP_DIFFUSE].color = c;
    DrawMesh(m, G.mat, xf);
}

void DrawPart(MeshId m, TexId t, Color c, Matrix xf, float emissive) {
    if (g_partSink) {
        g_partSink->push_back(PartRec{m, t, c, xf, emissive});
        return;
    }
    DrawMeshTex(G.mesh[m], t, c, xf, fminf(1.0f, emissive + g_emissiveBoost));
}
