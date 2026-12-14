#pragma once
#include "Assets.h"
#include "Common.h"

#include <functional>

enum TileKind : uint8_t { TK_FLOOR, TK_WALL, TK_DOOR, TK_SECRET, TK_EXIT, TK_CRATE };

struct Tile {
    TileKind kind = TK_WALL;
    char ch = '#';
    char floorCh = '.';
    bool outdoor = false;
    bool slime = false;
    float floorH = 0.0f;   // top of the walkable surface (crates)
    float wallH = 9.0f;
    TexId wallTex = TX_BRICK;
    int door = -1;
};

enum DoorKey { KEY_NONE = 0, KEY_RED = 1, KEY_BLUE = 2, KEY_YELLOW = 3 };

struct Door {
    int x = 0, z = 0;
    int key = KEY_NONE;
    bool secret = false;
    bool alongX = true;     // slab spans the X axis
    float open = 0.0f;      // 0 closed .. 1 open
    bool wantOpen = false;
    float timer = 0.0f;
    TexId tex = TX_DOOR;
    float height = CEIL_H;
};

struct Spawn {
    char ch;
    int x, z;
};

struct RayHit {
    bool hit = false;
    float dist = 0;
    Vector3 point{};
    Vector3 normal{};
    int tx = -1, tz = -1;
};

struct Prop {  // static decorative models (lamps, neon posts)
    char kind;
    Vector3 pos;
    Color color;
};

class Level {
public:
    std::string name = "Untitled";
    std::string subtitle;
    int w = 0, h = 0;
    std::vector<Tile> tiles;
    std::vector<Door> doors;
    std::vector<Spawn> spawns;
    std::vector<LightSrc> lights;
    std::vector<Prop> props;
    Vector3 fogColor{0.08f, 0.04f, 0.12f};
    float fogDensity = 0.018f;
    Vector3 ambient{0.28f, 0.26f, 0.34f};
    Vector3 sunColor{0.25f, 0.22f, 0.35f};
    Vector3 sunDir{0.3f, -1.0f, 0.4f};
    Color clearColor{20, 10, 30, 255};
    bool bossLevel = false;
    float maxFly = 40.0f;  // highest the jetpack can take you (outdoors)
    bool hasSky = true;
    int secretsTotal = 0;
    Vector3 playerStart{};
    float playerYaw = 0.0f;

    bool Load(const std::string& path);
    void Unload();
    void DrawStatic() const;
    void DrawDynamic() const;  // doors, secret walls, props

    bool In(int x, int z) const { return x >= 0 && z >= 0 && x < w && z < h; }
    const Tile& At(int x, int z) const;
    Tile& At(int x, int z);
    static int Cell(float v) { return (int)floorf(v / TILE); }
    static Vector3 Center(int x, int z, float y = 0) { return Vector3{(x + 0.5f) * TILE, y, (z + 0.5f) * TILE}; }

    // collision
    bool Blocks(int x, int z, float feetY, float step) const;
    void MoveBox(Vector3& pos, float r, float dx, float dz, float step) const;
    float GroundHeight(Vector3 pos, float r) const;
    bool InSlime(Vector3 pos) const;
    bool IsOutdoorAt(Vector3 pos) const;
    bool UnderCeiling(Vector3 pos) const;  // indoor floor tile, below the ceiling

    RayHit Raycast(Vector3 o, Vector3 dir, float maxDist) const;
    bool LineOfSight(Vector3 a, Vector3 b) const;

    // pathfinding: BFS distance field to a target cell
    void BuildFlow(int tx, int tz, bool flyer, std::vector<int>& out) const;
    bool Passable(int x, int z, bool flyer) const;

    void UpdateDoors(float dt, const std::function<bool(int, int)>& occupied,
                     const std::function<void(Vector3, bool)>& onMove);
    // Returns door index at the cell or -1.
    int DoorAt(int x, int z) const;

private:
    struct Group { Mesh mesh; TexId tex; float emissive; };
    std::vector<Group> groups_;
    Mesh doorMeshX_{}, doorMeshZ_{}, secretMesh_{};
    TexId secretTex_ = TX_BRICK;
    void BuildMeshes();
    float LintelHeight(int x, int z) const;
};
