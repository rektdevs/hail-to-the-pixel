#pragma once
#include "Audio.h"
#include "Level.h"

enum WeaponId { WP_FIST, WP_PISTOL, WP_SHOTGUN, WP_MINIGUN, WP_ROCKET, WP_COUNT };
enum AmmoId { AM_NONE = -1, AM_BULLETS = 0, AM_SHELLS = 1, AM_ROCKETS = 2, AM_COUNT = 3 };

struct WeaponDef {
    const char* name;
    AmmoId ammo;
    float fireDelay;
    int ammoPerShot;
};
extern const WeaponDef kWeapons[WP_COUNT];
extern const int kAmmoMax[AM_COUNT];

struct Player {
    Vector3 pos{};   // feet
    float velY = 0;
    Vector3 vel{};   // horizontal velocity (x,z used)
    float yaw = 0, pitch = 0;
    bool onGround = true;
    float health = 100, armor = 0;
    bool has[WP_COUNT] = {true, true, false, false, false};
    int ammo[AM_COUNT] = {48, 0, 0};
    int weapon = WP_PISTOL, pendingWeapon = -1;
    float switchT = 0;        // 0..1 lower/raise animation
    float fireCd = 0;
    float fireAnim = 0;       // recoil/punch animation 0..1
    float flashT = 0;         // muzzle flash timer
    float spin = 0, spinAngle = 0;  // minigun
    float bobPhase = 0, bobAmt = 0;
    bool keys[4] = {false, false, false, false};
    float damageFlash = 0, pickupFlash = 0;
    float slimeTick = 0;
    float landKick = 0;
    bool dead = false;
    float deadT = 0;
    float shake = 0;
    int kills = 0, secrets = 0;
    bool god = false;
    bool jetpack = false;
    float fuel = 0;          // 0..100, recharges while standing on something
    bool jetting = false;
    float jetSoundT = 0, rechargeDelay = 0;
    Vector3 eye() const { return V3(pos.x, pos.y + 1.62f + bobOffset(), pos.z); }
    float bobOffset() const { return sinf(bobPhase * 2) * 0.06f * bobAmt; }
    Vector3 forward() const {
        return V3(sinf(yaw) * cosf(pitch), sinf(pitch), cosf(yaw) * cosf(pitch));
    }
};

enum EnemyType { EN_TROOPER, EN_BRUTE, EN_DRONE, EN_WARLORD, EN_CORE };
enum AIState { AI_IDLE, AI_CHASE, AI_ATTACK, AI_PAIN, AI_DEAD };

struct Enemy {
    EnemyType type;
    Vector3 pos;
    float yaw = 0;
    float hp = 50, maxHp = 50;
    AIState state = AI_IDLE;
    float stateT = 0;
    float attackCd = 1.0f;
    float walkPhase = 0, walkAmt = 0;
    float radius = 0.45f, height = 1.9f;
    bool alerted = false;
    float hitFlash = 0;
    int burst = 0;
    float burstT = 0;
    float deathT = 0;
    bool gibbed = false;
    float strafe = 1, strafeT = 0;
    float hover = 0;
    float aim = 0;           // 0..1 raise-weapon blend
    float muzzle = 0;        // muzzle flash timer
    int attackKind = 0;
    bool summoned = false;
    float thinkT = 0;
    float speed = 3.5f;
    bool sees = false;
    float seeT = 0;
    float lastAttackT = 0;
    Vector3 knock{};
};

enum ProjType { PJ_ROCKET, PJ_BOLT, PJ_ZAP, PJ_FIREBALL };

struct Projectile {
    ProjType type;
    Vector3 pos, vel;
    float damage, splash, splashR;
    bool fromPlayer;
    float life;
    bool alive = true;
    float trailT = 0;
};

enum PickupType {
    PK_HEALTH, PK_MEDKIT, PK_OVERCHARGE, PK_ARMOR, PK_BULLETS, PK_SHELLS, PK_ROCKETS,
    PK_SHOTGUN, PK_MINIGUN, PK_LAUNCHER, PK_KEY_RED, PK_KEY_BLUE, PK_KEY_YELLOW, PK_JETPACK
};

struct Pickup {
    PickupType type;
    Vector3 pos;
    bool alive = true;
    float phase = 0;
};

struct Barrel {
    Vector3 pos;
    float hp = 20;
    bool alive = true;
    float fuse = -1;  // >0 means about to blow
};

enum PartType { PT_SPARK, PT_SMOKE, PT_BLOOD, PT_FIRE, PT_SHELL, PT_GLOW };

struct Particle {
    PartType type;
    Vector3 pos, vel;
    float life, maxLife;
    float size;
    Color color;
};

struct Debris {  // physical model chunk (gibs, shell casings, crate bits)
    MeshId mesh;
    TexId tex;
    Color color;
    Matrix base;  // rotation+scale at the origin
    Vector3 pos, vel, axis;
    float angle, angVel;
    float life;
    float emissive;
    float radius;
};

struct DynLight {
    Vector3 pos;
    Vector3 color;
    float radius;
    float life, maxLife;
};

struct Decal {
    Vector3 pos, normal;
    float life;
    float size;
    Color color;
};

struct HudMessage {
    std::string text;
    float t;
};

struct InputState {
    Vector2 look{0, 0};   // mouse delta (pixels)
    float turn = 0;       // keyboard turn (-1..1, + = left)
    float lookUp = 0;     // keyboard pitch
    Vector2 move{0, 0};   // x = strafe right, y = forward
    bool jump = false, jumpHeld = false, use = false, fire = false, walk = false;
    int weaponSlot = -1;  // 0..4 or -1
    float wheel = 0;
};

class Game {
public:
    InputState in;
    Level level;
    Player player;
    std::vector<Enemy> enemies;
    std::vector<Projectile> projectiles;
    std::vector<Pickup> pickups;
    std::vector<Barrel> barrels;
    std::vector<Particle> particles;
    std::vector<Debris> debris;
    std::vector<DynLight> dlights;
    std::vector<Decal> decals;
    std::vector<HudMessage> messages;
    std::string quip;
    float quipT = 0, quipCooldown = 0;
    int levelIndex = 0;
    float levelTime = 0;
    int enemiesTotal = 0;
    bool levelComplete = false;
    float completeT = 0;
    float time = 0;
    float idleT = 0;
    float multiKillT = 0;
    int multiKillCount = 0;
    std::vector<int> flowGround, flowAir;
    float flowT = 0;
    Camera3D camera{};
    float mouseSens = 0.0025f;
    bool bossDefeated = false;
    Enemy* boss = nullptr;
    bool bossAwake = false;

    bool LoadLevel(int index, const std::string& dir, const Player* carry);
    void Unload();
    void Update(float dt, bool inputEnabled);
    void Draw3D();
    void DrawViewModel();
    void DrawEnemy(const Enemy& e);
    void UpdateCamera();

    // helpers used across files
    void Message(const std::string& s);
    void Quip(const std::string& s, bool force = false);
    void RandomQuip(const char* const* list, int n, float chance = 1.0f);
    void DamagePlayer(float dmg, Vector3 from);
    void DamageEnemy(Enemy& e, float dmg, Vector3 dir, bool explosive);
    void Explode(Vector3 at, float damage, float radius, bool fromPlayer);
    void SpawnParticles(PartType t, Vector3 at, int n, float speed, Color c, float life = 0.6f, float size = 0.12f);
    void SpawnBlood(Vector3 at, int n, Color c);
    void AddLight(Vector3 at, Vector3 color, float radius, float life);
    void Gib(Enemy& e, Vector3 dir);
    void AlertNear(Vector3 at, float radius);
    void SpawnEnemy(EnemyType t, Vector3 pos, bool alerted);

private:
    void UpdatePlayer(float dt, bool input);
    void UpdateWeapons(float dt, bool input);
    void FireWeapon();
    void HitScan(Vector3 origin, Vector3 dir, float damage, float range, bool sparks);
    void UpdateEnemies(float dt);
    void UpdateEnemy(Enemy& e, float dt);
    void EnemyAttack(Enemy& e);
    void UpdateCore(Enemy& e, float dt);
    void UpdateProjectiles(float dt);
    void UpdatePickups(float dt);
    void UpdateBarrels(float dt);
    void UpdateEffects(float dt);
    void TryUse();
    bool CollectPickup(Pickup& p);
    void DrawPickup(const Pickup& p);
    void DrawWeaponModel(int weapon, Matrix base, float spinAngle, float pump, bool inWorld);
    void GatherLights(std::vector<LightSrc>& out);
};

// Model drawing (Models.cpp)
struct CharPose {
    float walk, walkAmt, aim, death, time, muzzle, pain, hover;
    bool attackSwing;
};
void DrawTrooper(Vector3 pos, float yaw, const CharPose& p, float flash);
void DrawBrute(Vector3 pos, float yaw, const CharPose& p, float flash, bool warlord);
void DrawDrone(Vector3 pos, float yaw, const CharPose& p, float flash);
void DrawCore(Vector3 pos, float time, float flash, float hpFrac);
void DrawJetpack(Matrix base, bool lit);

CharPose PoseOf(const Enemy& e, float time);
