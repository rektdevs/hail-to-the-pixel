// Level loading (ASCII maps), static mesh generation, collision and raycasts.
#include "Level.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <sstream>

namespace {

bool IsWallChar(char c) { return c == '#' || c == 'M' || c == 'T' || c == 'K' || c == 'V'; }
bool IsKnownFloor(char c) { return c == '.' || c == ':' || c == ',' || c == ';'; }
bool OutdoorFloor(char c) { return c == ',' || c == ';'; }

TexId WallTexFor(char c) {
    switch (c) {
        case 'M': return TX_METAL;
        case 'T': return TX_CONCRETE;
        case 'K': return TX_TECH;
        case 'V': return TX_HIVE;
        default: return TX_BRICK;
    }
}
float WallHeightFor(char c) { return c == 'T' ? 16.0f : 9.0f; }

TexId FloorTexFor(char c) {
    switch (c) {
        case ':': return TX_GRATE;
        case ',': return TX_ASPHALT;
        case ';': return TX_SIDEWALK;
        default: return TX_FLOOR;
    }
}

// Accumulates non-indexed triangles; winding is fixed up from the normal.
struct MeshBuilder {
    std::vector<float> v, n, t;
    std::vector<unsigned char> c;
    void vert(Vector3 p, Vector3 nn, Vector2 uv, float shade) {
        v.insert(v.end(), {p.x, p.y, p.z});
        n.insert(n.end(), {nn.x, nn.y, nn.z});
        t.insert(t.end(), {uv.x, uv.y});
        unsigned char s = (unsigned char)Clamp(shade * 255.0f, 0, 255);
        c.insert(c.end(), {s, s, s, 255});
    }
    void quad(Vector3 a, Vector3 b, Vector3 cc, Vector3 d, Vector3 nn, Vector2 ta, Vector2 tb, Vector2 tc,
              Vector2 td, float sa = 1, float sb = 1, float sc = 1, float sd = 1) {
        Vector3 cr = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(cc, a));
        if (Vector3DotProduct(cr, nn) >= 0) {
            vert(a, nn, ta, sa); vert(b, nn, tb, sb); vert(cc, nn, tc, sc);
            vert(a, nn, ta, sa); vert(cc, nn, tc, sc); vert(d, nn, td, sd);
        } else {
            vert(a, nn, ta, sa); vert(cc, nn, tc, sc); vert(b, nn, tb, sb);
            vert(a, nn, ta, sa); vert(d, nn, td, sd); vert(cc, nn, tc, sc);
        }
    }
    bool empty() const { return v.empty(); }
    Mesh build() {
        Mesh m{};
        m.vertexCount = (int)(v.size() / 3);
        m.triangleCount = m.vertexCount / 3;
        m.vertices = (float*)MemAlloc((unsigned)(v.size() * sizeof(float)));
        m.normals = (float*)MemAlloc((unsigned)(n.size() * sizeof(float)));
        m.texcoords = (float*)MemAlloc((unsigned)(t.size() * sizeof(float)));
        m.colors = (unsigned char*)MemAlloc((unsigned)c.size());
        memcpy(m.vertices, v.data(), v.size() * sizeof(float));
        memcpy(m.normals, n.data(), n.size() * sizeof(float));
        memcpy(m.texcoords, t.data(), t.size() * sizeof(float));
        memcpy(m.colors, c.data(), c.size());
        UploadMesh(&m, false);
        return m;
    }
};

// Wall face between two corners on the XZ plane, from y0 to y1.
void WallFace(MeshBuilder& mb, Vector2 p0, Vector2 p1, float y0, float y1, Vector3 nrm, float ao0 = 0.55f) {
    float len = Vector2Distance(p0, p1) / TILE;
    float u0 = 0, u1 = len;
    float v0 = -y0 / TILE, v1 = -y1 / TILE;
    float s0 = y0 < 0.1f ? ao0 : 1.0f;
    mb.quad(V3(p0.x, y0, p0.y), V3(p1.x, y0, p1.y), V3(p1.x, y1, p1.y), V3(p0.x, y1, p0.y), nrm,
            Vector2{u0, v0}, Vector2{u1, v0}, Vector2{u1, v1}, Vector2{u0, v1}, s0, s0, 1, 1);
}

Mesh BuildBox(float w, float hgt, float d, float uvScale) {
    MeshBuilder mb;
    float x0 = -w / 2, x1 = w / 2, z0 = -d / 2, z1 = d / 2;
    WallFace(mb, {x0, z1}, {x1, z1}, 0, hgt, {0, 0, 1}, 1);
    WallFace(mb, {x1, z0}, {x0, z0}, 0, hgt, {0, 0, -1}, 1);
    WallFace(mb, {x1, z1}, {x1, z0}, 0, hgt, {1, 0, 0}, 1);
    WallFace(mb, {x0, z0}, {x0, z1}, 0, hgt, {-1, 0, 0}, 1);
    mb.quad(V3(x0, hgt, z0), V3(x1, hgt, z0), V3(x1, hgt, z1), V3(x0, hgt, z1), {0, 1, 0}, {0, 0},
            {w / TILE, 0}, {w / TILE, d / TILE}, {0, d / TILE});
    mb.quad(V3(x0, 0, z0), V3(x1, 0, z0), V3(x1, 0, z1), V3(x0, 0, z1), {0, -1, 0}, {0, 0}, {w / TILE, 0},
            {w / TILE, d / TILE}, {0, d / TILE});
    (void)uvScale;
    return mb.build();
}

}  // namespace

static Tile g_solidTile;

const Tile& Level::At(int x, int z) const {
    if (!In(x, z)) return g_solidTile;
    return tiles[z * w + x];
}
Tile& Level::At(int x, int z) {
    if (!In(x, z)) { g_solidTile = Tile{}; return g_solidTile; }
    return tiles[z * w + x];
}

bool Level::Load(const std::string& path) {
    std::ifstream f(path);
    if (!f) {
        TraceLog(LOG_ERROR, "Cannot open level %s", path.c_str());
        return false;
    }
    std::vector<std::string> rows;
    std::vector<std::string> placements;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line[0] == '@') {
            std::istringstream ss(line.substr(1));
            std::string key;
            ss >> key;
            if (key == "name") { std::getline(ss, name); name.erase(0, name.find_first_not_of(' ')); }
            else if (key == "subtitle") { std::getline(ss, subtitle); subtitle.erase(0, subtitle.find_first_not_of(' ')); }
            else if (key == "fog") ss >> fogColor.x >> fogColor.y >> fogColor.z >> fogDensity;
            else if (key == "ambient") ss >> ambient.x >> ambient.y >> ambient.z;
            else if (key == "sun") ss >> sunColor.x >> sunColor.y >> sunColor.z;
            else if (key == "boss") bossLevel = true;
            else if (key == "maxheight") ss >> maxFly;
            else if (key == "place") placements.push_back(line);
            else if (key == "yaw") { ss >> playerYaw; playerYaw *= DEG2RAD; }
        } else if (line[0] != '/') {
            rows.push_back(line);
        }
    }
    h = (int)rows.size();
    w = 0;
    for (auto& r : rows) w = std::max(w, (int)r.size());
    tiles.assign(w * h, Tile{});
    clearColor = Color{(unsigned char)(fogColor.x * 255), (unsigned char)(fogColor.y * 255),
                       (unsigned char)(fogColor.z * 255), 255};

    // Pass 1: classify characters.
    std::vector<int> unknown;
    for (int z = 0; z < h; z++)
        for (int x = 0; x < w; x++) {
            char c = x < (int)rows[z].size() ? rows[z][x] : 'T';
            if (c == ' ') c = 'T';
            Tile& t = At(x, z);
            t.ch = c;
            if (IsWallChar(c)) {
                t.kind = TK_WALL;
                t.wallTex = WallTexFor(c);
                t.wallH = WallHeightFor(c);
                continue;
            }
            t.kind = TK_FLOOR;
            t.floorCh = '?';
            if (IsKnownFloor(c)) t.floorCh = c;
            else if (c == 'l') t.floorCh = '.';
            else if (c == 'n') t.floorCh = ';';
            switch (c) {
                case 'D': case 'R': case 'B': case 'Y': case 'S': t.kind = c == 'S' ? TK_SECRET : TK_DOOR; break;
                case 'E': t.kind = TK_EXIT; t.wallTex = TX_EXIT; t.wallH = 9.0f; break;
                case 'c': t.kind = TK_CRATE; t.floorH = 1.1f; break;
                case 'C': t.kind = TK_CRATE; t.floorH = 2.2f; break;
                case '[': t.kind = TK_CRATE; t.floorH = 3.3f; break;   // metal pillars (jetpack territory)
                case ']': t.kind = TK_CRATE; t.floorH = 5.5f; break;
                case '{': t.kind = TK_CRATE; t.floorH = 8.8f; break;
                case '~': t.slime = true; break;
                default: break;
            }
            if (t.kind == TK_EXIT) continue;
            if (t.floorCh == '?') unknown.push_back(z * w + x);
            if (!IsKnownFloor(c) && c != 'l' && c != 'n' && c != '~' && t.kind != TK_CRATE && t.kind != TK_DOOR &&
                t.kind != TK_SECRET)
                spawns.push_back(Spawn{c, x, z});
        }

    // Pass 2: unknown tiles inherit the dominant neighbouring floor type.
    for (int iter = 0; iter < 64 && !unknown.empty(); iter++) {
        std::vector<int> still;
        std::vector<std::pair<int, char>> assign;
        for (int idx : unknown) {
            int x = idx % w, z = idx / w;
            std::map<char, int> votes;
            const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; k++) {
                const Tile& n = At(x + dx[k], z + dz[k]);
                if (n.kind == TK_WALL || n.kind == TK_EXIT) continue;
                if (n.floorCh != '?') votes[n.floorCh] += (n.kind == TK_DOOR ? 0 : 2) + 1;
            }
            if (votes.empty()) { still.push_back(idx); continue; }
            char best = votes.begin()->first;
            int bv = -1;
            for (auto& kv : votes)
                if (kv.second > bv) { bv = kv.second; best = kv.first; }
            assign.push_back({idx, best});
        }
        for (auto& a : assign) tiles[a.first].floorCh = a.second;
        unknown.swap(still);
        if (assign.empty()) break;
    }
    for (auto& t : tiles) {
        if (t.floorCh == '?') t.floorCh = '.';
        if (t.kind != TK_WALL && t.kind != TK_EXIT) t.outdoor = OutdoorFloor(t.floorCh);
        if (t.kind == TK_DOOR || t.kind == TK_SECRET) t.outdoor = false;
    }

    // Doors & secrets.
    for (int z = 0; z < h; z++)
        for (int x = 0; x < w; x++) {
            Tile& t = At(x, z);
            if (t.kind != TK_DOOR && t.kind != TK_SECRET) continue;
            Door d;
            d.x = x; d.z = z;
            d.secret = t.kind == TK_SECRET;
            auto solid = [&](int xx, int zz) { const Tile& n = At(xx, zz); return n.kind == TK_WALL || n.kind == TK_EXIT; };
            d.alongX = solid(x - 1, z) || solid(x + 1, z);
            switch (t.ch) {
                case 'R': d.key = KEY_RED; d.tex = TX_DOOR_RED; break;
                case 'B': d.key = KEY_BLUE; d.tex = TX_DOOR_BLUE; break;
                case 'Y': d.key = KEY_YELLOW; d.tex = TX_DOOR_YELLOW; break;
                default: d.tex = TX_DOOR; break;
            }
            if (d.secret) {
                // camouflage as the most common neighbouring wall
                std::map<int, int> votes;
                const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
                for (int k = 0; k < 4; k++) {
                    const Tile& n = At(x + dx[k], z + dz[k]);
                    if (n.kind == TK_WALL) votes[n.wallTex]++;
                }
                int best = TX_BRICK, bv = -1;
                for (auto& kv : votes) if (kv.second > bv) { bv = kv.second; best = kv.first; }
                d.tex = (TexId)best;
                secretsTotal++;
            }
            t.door = (int)doors.size();
            doors.push_back(d);
        }

    // Extra placements: "@place <ch> <x> <z>"
    for (auto& p : placements) {
        char key[32], ch;
        int x, z;
        if (sscanf(p.c_str(), "@%31s %c %d %d", key, &ch, &x, &z) == 4) spawns.push_back(Spawn{ch, x, z});
    }

    // Lights & props.
    for (int z = 0; z < h; z++)
        for (int x = 0; x < w; x++) {
            const Tile& t = At(x, z);
            Vector3 c = Center(x, z);
            if (t.ch == 'l') {
                lights.push_back(LightSrc{V3(c.x, CEIL_H - 0.7f, c.z), V3(1.7f, 1.45f, 1.1f), 15.0f});
                props.push_back(Prop{'l', V3(c.x, CEIL_H, c.z), Color{255, 230, 180, 255}});
            } else if (t.ch == 'n') {
                bool pink = ((x + z) & 1) == 0;
                Vector3 col = pink ? V3(1.6f, 0.4f, 1.2f) : V3(0.4f, 1.3f, 1.6f);
                lights.push_back(LightSrc{V3(c.x, 5.2f, c.z), col, 15.0f});
                props.push_back(Prop{'n', c, pink ? Color{255, 80, 220, 255} : Color{80, 230, 255, 255}});
            } else if (t.kind == TK_EXIT) {
                const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
                for (int k = 0; k < 4; k++) {
                    const Tile& n = At(x + dx[k], z + dz[k]);
                    if (n.kind == TK_FLOOR)
                        lights.push_back(LightSrc{V3(c.x + dx[k] * 2.6f, 2.0f, c.z + dz[k] * 2.6f), V3(1.4f, 0.3f, 0.2f), 7.0f});
                }
            } else if (t.slime && ((x + z) % 3 == 0)) {
                lights.push_back(LightSrc{V3(c.x, 0.6f, c.z), V3(0.3f, 0.9f, 0.2f), 6.5f});
            }
        }

    for (auto& s : spawns)
        if (s.ch == 'P') playerStart = Center(s.x, s.z);

    BuildMeshes();
    return true;
}

float Level::LintelHeight(int x, int z) const {
    float hgt = CEIL_H;
    const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
    for (int k = 0; k < 4; k++) {
        const Tile& n = At(x + dx[k], z + dz[k]);
        if (n.kind == TK_WALL || n.kind == TK_EXIT) hgt = std::max(hgt, n.wallH);
    }
    return hgt;
}

void Level::BuildMeshes() {
    std::map<std::pair<int, int>, MeshBuilder> mbs;  // (tex, emissive*10)
    auto mb = [&](TexId t, int em = 0) -> MeshBuilder& { return mbs[{(int)t, em}]; };

    auto solidCorner = [&](int vx, int vz) {
        int cnt = 0;
        for (int dz = -1; dz <= 0; dz++)
            for (int dx = -1; dx <= 0; dx++) {
                const Tile& t = At(vx + dx, vz + dz);
                if (t.kind == TK_WALL || t.kind == TK_EXIT || t.kind == TK_CRATE) cnt++;
            }
        return 1.0f - 0.14f * cnt;
    };

    const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
    for (int z = 0; z < h; z++)
        for (int x = 0; x < w; x++) {
            const Tile& t = At(x, z);
            float x0 = x * TILE, x1 = x0 + TILE, z0 = z * TILE, z1 = z0 + TILE;
            bool solid = t.kind == TK_WALL || t.kind == TK_EXIT;
            if (solid) {
                // top cap: walls can be flown over and stood on
                mb(t.kind == TK_EXIT ? TX_METAL : t.wallTex)
                    .quad(V3(x0, t.wallH, z0), V3(x1, t.wallH, z0), V3(x1, t.wallH, z1), V3(x0, t.wallH, z1), {0, 1, 0},
                          {0, 0}, {1, 0}, {1, 1}, {0, 1}, 0.85f, 0.85f, 0.85f, 0.85f);
                for (int k = 0; k < 4; k++) {
                    const Tile& n = At(x + dx[k], z + dz[k]);
                    if (!In(x + dx[k], z + dz[k])) continue;
                    float y0 = 0, y1 = t.wallH;
                    bool nSolid = n.kind == TK_WALL || n.kind == TK_EXIT;
                    if (nSolid) {
                        if (n.wallH >= t.wallH) continue;
                        y0 = n.wallH;  // taller wall peeking above a shorter one
                    } else if (!n.outdoor && n.kind != TK_DOOR && n.kind != TK_SECRET) {
                        y1 = CEIL_H;
                    }
                    Vector2 p0, p1;
                    Vector3 nrm = V3((float)dx[k], 0, (float)dz[k]);
                    if (k == 0) { p0 = {x1, z1}; p1 = {x1, z0}; }
                    else if (k == 1) { p0 = {x0, z0}; p1 = {x0, z1}; }
                    else if (k == 2) { p0 = {x0, z1}; p1 = {x1, z1}; }
                    else { p0 = {x1, z0}; p1 = {x0, z0}; }
                    if (t.kind == TK_EXIT && !nSolid) {
                        WallFace(mb(TX_EXIT, 3), p0, p1, 0, TILE, nrm);
                        WallFace(mb(TX_METAL), p0, p1, TILE, y1, nrm);
                    } else {
                        WallFace(mb(t.wallTex), p0, p1, y0, y1, nrm);
                    }
                }
                continue;
            }

            // floor / crate top
            float a00 = solidCorner(x, z), a10 = solidCorner(x + 1, z), a11 = solidCorner(x + 1, z + 1),
                  a01 = solidCorner(x, z + 1);
            TexId ft = t.slime ? TX_SLIME : FloorTexFor(t.floorCh);
            int em = t.slime ? 6 : 0;
            if (t.kind == TK_CRATE) {
                float fy = t.floorH;
                bool pillar = fy > 3.0f;
                if (pillar)
                    mb(TX_GRATE).quad(V3(x0, fy, z0), V3(x1, fy, z0), V3(x1, fy, z1), V3(x0, fy, z1), {0, 1, 0}, {0, 0},
                                      {1, 0}, {1, 1}, {0, 1});
                else
                    mb(TX_CRATE).quad(V3(x0, fy, z0), V3(x1, fy, z0), V3(x1, fy, z1), V3(x0, fy, z1), {0, 1, 0}, {0, 0},
                                      {1, 0}, {1, 1}, {0, 1});
                for (int k = 0; k < 4; k++) {
                    const Tile& n = At(x + dx[k], z + dz[k]);
                    if (n.kind == TK_WALL || n.kind == TK_EXIT) continue;
                    float ny = n.kind == TK_CRATE ? n.floorH : 0.0f;
                    if (ny >= fy) continue;
                    Vector2 p0, p1;
                    if (k == 0) { p0 = {x1, z1}; p1 = {x1, z0}; }
                    else if (k == 1) { p0 = {x0, z0}; p1 = {x0, z1}; }
                    else if (k == 2) { p0 = {x0, z1}; p1 = {x1, z1}; }
                    else { p0 = {x1, z0}; p1 = {x0, z0}; }
                    Vector3 nrm = V3((float)dx[k], 0, (float)dz[k]);
                    if (pillar) {
                        WallFace(mb(TX_METAL), p0, p1, ny, fy, nrm);
                        continue;
                    }
                    // one crate texture per 1.1 units of height
                    MeshBuilder& m = mb(TX_CRATE);
                    for (float yy = ny; yy < fy - 0.01f; yy += 1.1f) {
                        float ye = std::min(fy, yy + 1.1f);
                        m.quad(V3(p0.x, yy, p0.y), V3(p1.x, yy, p1.y), V3(p1.x, ye, p1.y), V3(p0.x, ye, p0.y), nrm,
                               {0, 1}, {1, 1}, {1, 0}, {0, 0}, 0.8f, 0.8f, 1, 1);
                    }
                }
            } else {
                mb(ft, em).quad(V3(x0, 0, z0), V3(x1, 0, z0), V3(x1, 0, z1), V3(x0, 0, z1), {0, 1, 0}, {0, 0}, {1, 0},
                                {1, 1}, {0, 1}, a00, a10, a11, a01);
            }
            if (!t.outdoor) {
                mb(TX_CEILING).quad(V3(x0, CEIL_H, z0), V3(x1, CEIL_H, z0), V3(x1, CEIL_H, z1), V3(x0, CEIL_H, z1),
                                    {0, -1, 0}, {0, 0}, {1, 0}, {1, 1}, {0, 1}, a00, a10, a11, a01);
                // Indoor tile next to an outdoor one: close the gap above the ceiling line.
                for (int k = 0; k < 4; k++) {
                    const Tile& n = At(x + dx[k], z + dz[k]);
                    if (!n.outdoor || n.kind == TK_WALL || n.kind == TK_EXIT) continue;
                    float top = LintelHeight(x, z);
                    Vector2 p0, p1;
                    Vector3 nrm = V3((float)dx[k], 0, (float)dz[k]);
                    if (k == 0) { p0 = {x1, z1}; p1 = {x1, z0}; }
                    else if (k == 1) { p0 = {x0, z0}; p1 = {x0, z1}; }
                    else if (k == 2) { p0 = {x0, z1}; p1 = {x1, z1}; }
                    else { p0 = {x1, z0}; p1 = {x0, z0}; }
                    WallFace(mb(TX_CONCRETE), p0, p1, CEIL_H, std::max(top, CEIL_H + 1.0f), nrm);
                }
            }
        }

    for (auto& kv : mbs) {
        if (kv.second.empty()) continue;
        groups_.push_back(Group{kv.second.build(), (TexId)kv.first.first, kv.first.second / 10.0f});
    }
    doorMeshX_ = BuildBox(TILE, CEIL_H, 0.6f, 1);
    doorMeshZ_ = BuildBox(0.6f, CEIL_H, TILE, 1);
    secretMesh_ = BuildBox(TILE, CEIL_H, TILE, 1);
}

void Level::Unload() {
    for (auto& g : groups_) UnloadMesh(g.mesh);
    groups_.clear();
    if (doorMeshX_.vertexCount) UnloadMesh(doorMeshX_);
    if (doorMeshZ_.vertexCount) UnloadMesh(doorMeshZ_);
    if (secretMesh_.vertexCount) UnloadMesh(secretMesh_);
    doorMeshX_ = doorMeshZ_ = secretMesh_ = Mesh{};
}

void Level::DrawStatic() const {
    for (auto& g : groups_) DrawMeshTex(g.mesh, g.tex, WHITE, MatrixIdentity(), g.emissive);
}

void Level::DrawDynamic() const {
    for (auto& d : doors) {
        Vector3 c = Center(d.x, d.z);
        if (d.secret) {
            if (d.open >= 0.999f) continue;
            DrawMeshTex(secretMesh_, d.tex, WHITE, T(c.x, -d.open * CEIL_H, c.z));
        } else {
            if (d.open >= 0.999f) continue;
            DrawMeshTex(d.alongX ? doorMeshX_ : doorMeshZ_, d.tex, WHITE, T(c.x, d.open * (CEIL_H - 0.25f), c.z));
        }
    }
    for (auto& p : props) {
        if (p.kind == 'l') {
            Matrix base = T(p.pos);
            DrawPart(MS_CYL, TX_WHITE, Color{30, 30, 30, 255}, Mul(S(0.03f, 0.35f, 0.03f), T(0, -0.35f, 0), base));
            DrawPart(MS_CONE, TX_GRUNGE, Color{60, 70, 60, 255}, Mul(S(0.45f, 0.3f, 0.45f), T(0, -0.62f, 0), base));
            DrawPart(MS_SPHERE, TX_WHITE, p.color, Mul(S(0.18f), T(0, -0.65f, 0), base), 1.0f);
        } else if (p.kind == 'n') {
            Matrix base = T(p.pos);
            DrawPart(MS_CYL, TX_GRUNGE, Color{50, 50, 60, 255}, Mul(S(0.12f, 5.6f, 0.12f), base));
            DrawPart(MS_CUBE, TX_GRUNGE, Color{50, 50, 60, 255}, Mul(S(0.15f, 0.15f, 1.2f), T(0, 5.5f, 0.5f), base));
            DrawPart(MS_CUBE, TX_WHITE, p.color, Mul(S(0.35f, 0.18f, 0.7f), T(0, 5.35f, 0.8f), base), 1.0f);
            DrawPart(MS_CYL, TX_GRUNGE, Color{40, 40, 46, 255}, Mul(S(0.3f, 0.2f, 0.3f), base));
        }
    }
}

// ---------------------------------------------------------------------------
// Collision
// ---------------------------------------------------------------------------
bool Level::Blocks(int x, int z, float feetY, float step) const {
    if (!In(x, z)) return true;
    const Tile& t = At(x, z);
    switch (t.kind) {
        case TK_WALL: case TK_EXIT: return t.wallH > feetY + step;  // fly over / stand on top
        case TK_DOOR: return doors[t.door].open < 0.85f;
        case TK_SECRET: return doors[t.door].open < 0.95f;
        case TK_CRATE: return t.floorH > feetY + step;
        default: return false;
    }
}

void Level::MoveBox(Vector3& pos, float r, float dx, float dz, float step) const {
    const float eps = 0.001f;
    // X axis
    if (dx != 0) {
        float nx = pos.x + dx;
        int z0 = Cell(pos.z - r + eps), z1 = Cell(pos.z + r - eps);
        int xc = Cell(dx > 0 ? nx + r : nx - r);
        for (int z = z0; z <= z1; z++)
            if (Blocks(xc, z, pos.y, step)) {
                nx = dx > 0 ? xc * TILE - r - eps : (xc + 1) * TILE + r + eps;
                break;
            }
        pos.x = nx;
    }
    if (dz != 0) {
        float nz = pos.z + dz;
        int x0 = Cell(pos.x - r + eps), x1 = Cell(pos.x + r - eps);
        int zc = Cell(dz > 0 ? nz + r : nz - r);
        for (int x = x0; x <= x1; x++)
            if (Blocks(x, zc, pos.y, step)) {
                nz = dz > 0 ? zc * TILE - r - eps : (zc + 1) * TILE + r + eps;
                break;
            }
        pos.z = nz;
    }
}

float Level::GroundHeight(Vector3 pos, float r) const {
    float g = 0;
    int x0 = Cell(pos.x - r), x1 = Cell(pos.x + r), z0 = Cell(pos.z - r), z1 = Cell(pos.z + r);
    for (int z = z0; z <= z1; z++)
        for (int x = x0; x <= x1; x++) {
            const Tile& t = At(x, z);
            if (t.kind == TK_CRATE && t.floorH <= pos.y + 0.36f) g = std::max(g, t.floorH);
            if ((t.kind == TK_WALL || t.kind == TK_EXIT) && In(x, z) && t.wallH <= pos.y + 0.36f) g = std::max(g, t.wallH);
        }
    return g;
}

bool Level::InSlime(Vector3 pos) const {
    const Tile& t = At(Cell(pos.x), Cell(pos.z));
    return t.slime && pos.y < 0.05f;
}

bool Level::IsOutdoorAt(Vector3 pos) const { return At(Cell(pos.x), Cell(pos.z)).outdoor; }

bool Level::UnderCeiling(Vector3 pos) const {
    const Tile& t = At(Cell(pos.x), Cell(pos.z));
    return !t.outdoor && t.kind != TK_WALL && t.kind != TK_EXIT && pos.y < CEIL_H;
}

int Level::DoorAt(int x, int z) const {
    if (!In(x, z)) return -1;
    return At(x, z).door;
}

// ---------------------------------------------------------------------------
// Raycast through the grid (DDA), testing tile boxes, floors and ceilings.
// ---------------------------------------------------------------------------
RayHit Level::Raycast(Vector3 o, Vector3 dir, float maxDist) const {
    RayHit best;
    dir = Vector3Normalize(dir);
    int cx = Cell(o.x), cz = Cell(o.z);
    int stepX = dir.x > 0 ? 1 : -1, stepZ = dir.z > 0 ? 1 : -1;
    float tDeltaX = fabsf(dir.x) > 1e-6f ? TILE / fabsf(dir.x) : 1e30f;
    float tDeltaZ = fabsf(dir.z) > 1e-6f ? TILE / fabsf(dir.z) : 1e30f;
    float nextX = (cx + (stepX > 0 ? 1 : 0)) * TILE, nextZ = (cz + (stepZ > 0 ? 1 : 0)) * TILE;
    float tMaxX = fabsf(dir.x) > 1e-6f ? (nextX - o.x) / dir.x : 1e30f;
    float tMaxZ = fabsf(dir.z) > 1e-6f ? (nextZ - o.z) / dir.z : 1e30f;
    float tEnter = 0;
    Ray ray{o, dir};
    for (int guard = 0; guard < 256; guard++) {
        float tExit = std::min(tMaxX, tMaxZ);
        float bestT = 1e30f;
        Vector3 bestN{};
        auto consider = [&](float t, Vector3 n) {
            if (t >= tEnter - 1e-4f && t <= tExit + 1e-4f && t < bestT && t >= 0) { bestT = t; bestN = n; }
        };
        const Tile& t = At(cx, cz);
        if (!In(cx, cz)) {
            consider(tEnter, V3(-stepX * (tMaxX <= tMaxZ ? 0.f : 1.f), 0, 0));
            best.hit = true; best.dist = tEnter; best.point = Vector3Add(o, Vector3Scale(dir, tEnter));
            best.normal = V3(0, 1, 0);
            return best;
        }
        float x0 = cx * TILE, z0 = cz * TILE;
        auto boxTest = [&](BoundingBox bb) {
            RayCollision rc = GetRayCollisionBox(ray, bb);
            if (rc.hit) consider(rc.distance, rc.normal);
        };
        switch (t.kind) {
            case TK_WALL: case TK_EXIT:
                boxTest(BoundingBox{V3(x0, -1, z0), V3(x0 + TILE, t.wallH, z0 + TILE)});
                break;
            case TK_CRATE:
                boxTest(BoundingBox{V3(x0, -1, z0), V3(x0 + TILE, t.floorH, z0 + TILE)});
                break;
            case TK_DOOR: {
                const Door& d = doors[t.door];
                float y0 = d.open * (CEIL_H - 0.25f);
                Vector3 c = Center(cx, cz);
                if (d.alongX) boxTest(BoundingBox{V3(x0, y0, c.z - 0.3f), V3(x0 + TILE, y0 + CEIL_H, c.z + 0.3f)});
                else boxTest(BoundingBox{V3(c.x - 0.3f, y0, z0), V3(c.x + 0.3f, y0 + CEIL_H, z0 + TILE)});
                break;
            }
            case TK_SECRET: {
                const Door& d = doors[t.door];
                float y0 = -d.open * CEIL_H;
                boxTest(BoundingBox{V3(x0, y0, z0), V3(x0 + TILE, y0 + CEIL_H, z0 + TILE)});
                break;
            }
            default: break;
        }
        if (dir.y < -1e-6f) consider((0.0f - o.y) / dir.y, V3(0, 1, 0));
        if (dir.y > 1e-6f && !t.outdoor) consider((CEIL_H - o.y) / dir.y, V3(0, -1, 0));
        if (bestT < 1e29f) {
            if (bestT > maxDist) return best;
            best.hit = true;
            best.dist = bestT;
            best.point = Vector3Add(o, Vector3Scale(dir, bestT));
            best.normal = bestN;
            best.tx = cx;
            best.tz = cz;
            return best;
        }
        if (tExit > maxDist) return best;
        tEnter = tExit;
        if (tMaxX < tMaxZ) { cx += stepX; tMaxX += tDeltaX; }
        else { cz += stepZ; tMaxZ += tDeltaZ; }
    }
    return best;
}

bool Level::LineOfSight(Vector3 a, Vector3 b) const {
    Vector3 d = Vector3Subtract(b, a);
    float len = Vector3Length(d);
    if (len < 0.01f) return true;
    RayHit h = Raycast(a, d, len);
    return !h.hit;
}

// ---------------------------------------------------------------------------
bool Level::Passable(int x, int z, bool flyer) const {
    if (!In(x, z)) return false;
    const Tile& t = At(x, z);
    switch (t.kind) {
        case TK_WALL: case TK_EXIT: return false;
        case TK_SECRET: return doors[t.door].open > 0.95f;
        case TK_DOOR: return doors[t.door].key == KEY_NONE || doors[t.door].open > 0.85f;
        case TK_CRATE: return flyer;
        default: return true;
    }
}

void Level::BuildFlow(int tx, int tz, bool flyer, std::vector<int>& out) const {
    out.assign(w * h, 9999);
    if (!In(tx, tz)) return;
    std::deque<int> q;
    out[tz * w + tx] = 0;
    q.push_back(tz * w + tx);
    const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
    while (!q.empty()) {
        int i = q.front();
        q.pop_front();
        int x = i % w, z = i / w;
        for (int k = 0; k < 4; k++) {
            int nx = x + dx[k], nz = z + dz[k];
            if (!Passable(nx, nz, flyer)) continue;
            int ni = nz * w + nx;
            if (out[ni] <= out[i] + 1) continue;
            out[ni] = out[i] + 1;
            q.push_back(ni);
        }
    }
}

void Level::UpdateDoors(float dt, const std::function<bool(int, int)>& occupied,
                        const std::function<void(Vector3, bool)>& onMove) {
    for (auto& d : doors) {
        float prev = d.open;
        if (d.secret) {
            if (d.wantOpen) d.open = Approach(d.open, 1.0f, dt * 0.45f);
        } else {
            if (d.wantOpen) {
                d.open = Approach(d.open, 1.0f, dt * 1.6f);
                if (d.open >= 1.0f) {
                    d.timer += dt;
                    if (d.timer > 4.0f && !occupied(d.x, d.z)) { d.wantOpen = false; d.timer = 0; }
                }
            } else {
                if (occupied(d.x, d.z) && d.open > 0) d.wantOpen = true;
                else d.open = Approach(d.open, 0.0f, dt * 1.6f);
            }
        }
        if ((prev == 0.0f && d.open > 0.0f) || (prev == 1.0f && d.open < 1.0f))
            onMove(Center(d.x, d.z, 2.0f), d.open > prev);
    }
}
