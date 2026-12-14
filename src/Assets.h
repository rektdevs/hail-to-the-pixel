#pragma once
#include "Common.h"

enum TexId {
    TX_WHITE, TX_GRUNGE, TX_BRICK, TX_METAL, TX_CONCRETE, TX_TECH, TX_HIVE,
    TX_FLOOR, TX_GRATE, TX_ASPHALT, TX_SIDEWALK, TX_CEILING, TX_SLIME,
    TX_DOOR, TX_DOOR_RED, TX_DOOR_BLUE, TX_DOOR_YELLOW, TX_CRATE, TX_EXIT,
    TX_SKY, TX_BARREL, TX_MEDKIT, TX_SKIN, TX_ARMOR, TX_COUNT
};

enum MeshId { MS_CUBE, MS_SPHERE, MS_CYL, MS_CONE, MS_TORUS, MS_SKY, MS_COUNT };

constexpr int MAX_LIGHTS = 16;

struct LightSrc {
    Vector3 pos;
    Vector3 color;   // linear rgb, may exceed 1
    float radius;
};

struct Assets {
    Texture2D tex[TX_COUNT];
    Mesh mesh[MS_COUNT];
    Shader shader;
    Material mat;
    int locViewPos, locAmbient, locSunDir, locSunColor, locLightCount, locLightPos, locLightColor,
        locLightRadius, locFogColor, locFogDensity, locEmissive, locTime;
    float curEmissive = -1.0f;

    void Load();
    void Unload();
    void SetEmissive(float e);
    void SetFrameUniforms(Vector3 viewPos, Vector3 ambient, Vector3 sunDir, Vector3 sunColor,
                          Vector3 fogColor, float fogDensity, const std::vector<LightSrc>& lights,
                          float time);
    void SetFog(float density);
    float fogDensity = 0.02f;
};

extern Assets G;

// Optional sink: when set, model parts are recorded instead of drawn (used to
// turn a body into flying gibs at the exact pose it died in).
struct PartRec { MeshId mesh; TexId tex; Color color; Matrix xf; float emissive; };
extern std::vector<PartRec>* g_partSink;
extern float g_emissiveBoost;  // added to every part's emissive (first-person weapon)

void DrawPart(MeshId m, TexId t, Color c, Matrix xf, float emissive = 0.0f);
void DrawMeshTex(const Mesh& m, TexId t, Color c, Matrix xf, float emissive = 0.0f);

// Convenience: draw a mesh with a local scale/rotation/offset relative to a parent.
// Cube/sphere are centred; cylinder/cone grow from y=0 up to y=1.
inline void Box(Matrix parent, Vector3 off, Vector3 size, Color c, TexId t = TX_GRUNGE, float em = 0) {
    DrawPart(MS_CUBE, t, c, Mul(S(size.x, size.y, size.z), T(off), parent), em);
}
inline void Ball(Matrix parent, Vector3 off, Vector3 size, Color c, TexId t = TX_GRUNGE, float em = 0) {
    DrawPart(MS_SPHERE, t, c, Mul(S(size.x, size.y, size.z), T(off), parent), em);
}
