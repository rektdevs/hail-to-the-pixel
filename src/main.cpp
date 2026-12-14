// Hail to the Pixel - entry point, game states and the low-res render pipeline.
//
// Test/automation flags (handy for headless runs):
//   --level N         start directly on level N (1-based), skipping the title
//   --title           stay on the title screen
//   --frames N        quit after N frames (fixed 60 Hz timestep)
//   --shot FILE       save a screenshot when quitting
//   --shotat F:FILE   save a screenshot at frame F (repeatable)
//   --pos X Z YAW     teleport the player to map cell X,Z facing YAW degrees
//   --pitch DEG       initial look pitch
//   --input SPEC      constant input, e.g. "fire,move=0:1,turn=0.2,weapon=3"
//   --god --allweapons --alert --size WxH --scale N
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include <functional>

#include "Hud.h"
#include "rlgl.h"

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#include <emscripten/html5.h>

// raylib's web port derives locked-mouse motion from cursor positions, which drifts;
// read the browser's raw movementX/Y instead.
static float g_webMouseDX = 0, g_webMouseDY = 0;
static EM_BOOL OnWebMouseMove(int, const EmscriptenMouseEvent* e, void*) {
    // Some browsers occasionally report a bogus giant jump (e.g. right after pointer lock): drop it.
    if (abs((int)e->movementX) > 250 || abs((int)e->movementY) > 250) return 0;
    g_webMouseDX += (float)e->movementX;
    g_webMouseDY += (float)e->movementY;
    return 0;  // let raylib see the event too
}
static Vector2 WebTakeMouseDelta() {
    Vector2 d{g_webMouseDX, g_webMouseDY};
    g_webMouseDX = g_webMouseDY = 0;
    return d;
}
#endif

namespace {

enum State { ST_TITLE, ST_PLAYING, ST_PAUSED, ST_LEVEL_DONE, ST_VICTORY };

struct Options {
    int level = 0;
    bool title = false;
    int frames = -1;
    std::string shot;
    std::map<int, std::string> shotsAt;
    bool hasPos = false;
    float posX = 0, posZ = 0, posYaw = 0, pitch = 0;
    bool hasPitch = false;
    std::string input;
    bool god = false, allWeapons = false, alert = false;
    int width = 1280, height = 720;
    int scale = 3;
};

Options ParseArgs(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--level") o.level = atoi(next().c_str());
        else if (a == "--title") o.title = true;
        else if (a == "--frames") o.frames = atoi(next().c_str());
        else if (a == "--shot") o.shot = next();
        else if (a == "--shotat") {
            std::string v = next();
            size_t c = v.find(':');
            if (c != std::string::npos) o.shotsAt[atoi(v.substr(0, c).c_str())] = v.substr(c + 1);
        } else if (a == "--pos") {
            o.hasPos = true;
            o.posX = (float)atof(next().c_str());
            o.posZ = (float)atof(next().c_str());
            o.posYaw = (float)atof(next().c_str());
        } else if (a == "--pitch") { o.hasPitch = true; o.pitch = (float)atof(next().c_str()); }
        else if (a == "--input") o.input = next();
        else if (a == "--god") o.god = true;
        else if (a == "--allweapons") o.allWeapons = true;
        else if (a == "--alert") o.alert = true;
        else if (a == "--size") sscanf(next().c_str(), "%dx%d", &o.width, &o.height);
        else if (a == "--scale") o.scale = atoi(next().c_str());
    }
    return o;
}

void ApplyScriptInput(const std::string& spec, InputState& in) {
    size_t start = 0;
    while (start < spec.size()) {
        size_t end = spec.find(',', start);
        if (end == std::string::npos) end = spec.size();
        std::string tok = spec.substr(start, end - start);
        start = end + 1;
        if (tok == "fire") in.fire = true;
        else if (tok == "jump") in.jump = true;
        else if (tok == "jet") { in.jump = true; in.jumpHeld = true; }
        else if (tok == "use") in.use = true;
        else if (tok.rfind("move=", 0) == 0) sscanf(tok.c_str() + 5, "%f:%f", &in.move.x, &in.move.y);
        else if (tok.rfind("turn=", 0) == 0) in.turn = (float)atof(tok.c_str() + 5);
        else if (tok.rfind("weapon=", 0) == 0) in.weaponSlot = atoi(tok.c_str() + 7) - 1;
    }
}

std::string FindLevelDir() {
    const char* candidates[] = {"levels", "../levels", "../../levels"};
    std::string app = GetApplicationDirectory();
    if (FileExists((app + "levels/level1.txt").c_str())) return app + "levels";
    for (auto c : candidates)
        if (FileExists((std::string(c) + "/level1.txt").c_str())) return c;
    return "levels";
}

int CountLevels(const std::string& dir) {
    int n = 0;
    while (FileExists((dir + "/level" + std::to_string(n + 1) + ".txt").c_str())) n++;
    return n;
}

void SaveScreenshot(const std::string& path) {
    Image img = LoadImageFromScreen();
    ExportImage(img, path.c_str());
    UnloadImage(img);
    TraceLog(LOG_INFO, "Saved screenshot %s", path.c_str());
}

}  // namespace

// One frame of the game; returns false when the game should quit.
static std::function<bool()> g_frame;
#if defined(__EMSCRIPTEN__)
static void WebFrame() { g_frame(); }
#endif

int main(int argc, char** argv) {
    // Everything below lives in static storage: in the browser, main() returns
    // and the frame callback keeps running.
    static Options opt = ParseArgs(argc, argv);
    static const bool testMode = opt.frames > 0;
#if defined(__EMSCRIPTEN__)
    opt.width = EM_ASM_INT({ return window.innerWidth; });
    opt.height = EM_ASM_INT({ return window.innerHeight; });
    const bool web = true;
#else
    const bool web = false;
#endif

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | (testMode ? 0 : FLAG_VSYNC_HINT));
    InitWindow(opt.width, opt.height, "Hail to the Pixel");
    SetExitKey(KEY_NULL);
#if defined(__EMSCRIPTEN__)
    emscripten_set_mousemove_callback(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, nullptr, 0, OnWebMouseMove);
#endif
    SetTargetFPS(testMode ? 0 : 240);
    Audio::Init();
    G.Load();

    static const std::string levelDir = FindLevelDir();
    static const int levelCount = CountLevels(levelDir);
    if (levelCount == 0) {
        TraceLog(LOG_ERROR, "No levels found in %s", levelDir.c_str());
        CloseWindow();
        return 1;
    }

    static Game game;
    static int pixelScale = Clamp(opt.scale, 1, 6);
    static int mouseSpeed = 5;
    static bool music = true;
    static RenderTexture2D target{};
    static int targetW = 0, targetH = 0;

    static State state = ST_TITLE;
    static int menuSel = 0;
    static Player carry;
    static bool hasCarry = false;
    static float stateTime = 0;
    static bool mouseLocked = false;  // browser: pointer lock was granted in this play session

    static std::function<void(int, const Player*)> startLevel = [](int idx, const Player* c) {
        game.LoadLevel(idx, levelDir, c);
        if (c) { carry = *c; hasCarry = true; } else hasCarry = false;
        if (opt.god) game.player.god = true;
        if (opt.allWeapons) {
            for (int i = 0; i < WP_COUNT; i++) game.player.has[i] = true;
            for (int a = 0; a < AM_COUNT; a++) game.player.ammo[a] = kAmmoMax[a];
            game.player.jetpack = true;
            game.player.fuel = 100;
        }
        state = ST_PLAYING;
        stateTime = 0;
        mouseLocked = false;
        if (!testMode) DisableCursor();
    };

    if (opt.title || opt.level <= 0) {
        game.LoadLevel(0, levelDir, nullptr);  // attract-mode backdrop
        game.quipT = 0;
        state = ST_TITLE;
    } else {
        startLevel(Clamp(opt.level - 1, 0, levelCount - 1), nullptr);
        if (opt.hasPos) {
            game.player.pos = V3(opt.posX * TILE, 0.0f, opt.posZ * TILE);
            const Tile& tt = game.level.At(Level::Cell(game.player.pos.x), Level::Cell(game.player.pos.z));
            game.player.pos.y = tt.kind == TK_WALL ? tt.wallH : tt.kind == TK_CRATE ? tt.floorH : 0.0f;  // stand on top
            game.player.yaw = opt.posYaw * DEG2RAD;
        }
        if (opt.hasPitch) game.player.pitch = opt.pitch * DEG2RAD;
        if (opt.alert)
            for (auto& e : game.enemies) { e.alerted = true; e.state = AI_CHASE; }
        game.UpdateCamera();
    }

    static int frame = 0;
    auto cleanup = []() {
        if (targetW) UnloadRenderTexture(target);
        game.Unload();
        G.Unload();
        Audio::Shutdown();
        CloseWindow();
    };
    g_frame = [web]() -> bool {
        float dt = testMode ? 1.0f / 60.0f : fminf(GetFrameTime(), 1.0f / 20.0f);
        stateTime += dt;
        const int sw = GetScreenWidth(), sh = GetScreenHeight();
        game.mouseSens = 0.0006f * mouseSpeed;
        Audio::SetMusicVolume(music ? 0.45f : 0.0f);

        bool confirm = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
        bool up = IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W);
        bool down = IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S);
        bool left = IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A);
        bool right = IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D);

        // ------------------------------------------------------------- update
        std::vector<std::string> menu;
        auto optionItems = [&](std::vector<std::string>& m) {
            m.push_back("PIXEL SIZE: " + std::to_string(pixelScale));
            m.push_back("MOUSE SPEED: " + std::to_string(mouseSpeed));
            m.push_back(std::string("MUSIC: ") + (music ? "ON" : "OFF"));
        };
        auto adjustOption = [&](int idx, int dir) {
            if (idx == 0) pixelScale = (pixelScale - 1 + dir + 6) % 6 + 1;
            if (idx == 1) mouseSpeed = Clamp(mouseSpeed + dir, 1, 15);
            if (idx == 2) music = !music;
            Audio::Play(SFX_MENU, 0.6f);
        };

        switch (state) {
            case ST_TITLE: {
                menu.push_back("NEW GAME");
                optionItems(menu);
                if (!web) menu.push_back("QUIT");
                if (up) { menuSel = (menuSel + (int)menu.size() - 1) % (int)menu.size(); Audio::Play(SFX_MENU, 0.6f); }
                if (down) { menuSel = (menuSel + 1) % (int)menu.size(); Audio::Play(SFX_MENU, 0.6f); }
                if ((left || right) && menuSel >= 1 && menuSel <= 3) adjustOption(menuSel - 1, right ? 1 : -1);
                if (confirm) {
                    Audio::Play(SFX_SWITCH, 0.8f);
                    if (menuSel == 0) startLevel(0, nullptr);
                    else if (menuSel == 4) { if (!web) return false; }
                    else adjustOption(menuSel - 1, 1);
                }
                game.time += dt;
                float a = game.time * 0.15f;
                Vector3 c = game.level.playerStart;
                game.camera.position = V3(c.x + 6 + sinf(a) * 4, 2.6f + sinf(a * 0.7f) * 0.6f, c.z + 6 + sinf(a * 0.5f) * 3);
                game.camera.target = V3(c.x + 60, 7.0f, c.z + 10 + sinf(a) * 14);
                game.camera.up = V3(0, 1, 0);
                game.camera.fovy = 70;
                break;
            }
            case ST_PLAYING: {
                InputState& in = game.in;
                in = InputState{};
                if (testMode) {
                    ApplyScriptInput(opt.input, in);
                } else {
#if defined(__EMSCRIPTEN__)
                    in.look = WebTakeMouseDelta();
#else
                    in.look = GetMouseDelta();
#endif
                    // Ignore the first moments of play (stale cursor jump) and, in the browser,
                    // any movement while the mouse isn't captured.
                    if (stateTime < 0.25f || (web && !IsCursorHidden())) in.look = Vector2{0, 0};
                    in.turn = (IsKeyDown(KEY_LEFT) ? 1.f : 0.f) - (IsKeyDown(KEY_RIGHT) ? 1.f : 0.f);
                    in.lookUp = (IsKeyDown(KEY_PAGE_UP) ? 1.f : 0.f) - (IsKeyDown(KEY_PAGE_DOWN) ? 1.f : 0.f);
                    in.move.y = (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP) ? 1.f : 0.f) - (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN) ? 1.f : 0.f);
                    in.move.x = (IsKeyDown(KEY_D) ? 1.f : 0.f) - (IsKeyDown(KEY_A) ? 1.f : 0.f);
                    in.jump = IsKeyPressed(KEY_SPACE);
                    in.jumpHeld = IsKeyDown(KEY_SPACE);
                    in.use = IsKeyPressed(KEY_E) || IsKeyPressed(KEY_F);
                    in.fire = IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
                    in.walk = IsKeyDown(KEY_LEFT_SHIFT);
                    in.wheel = GetMouseWheelMove();
                    for (int i = 0; i < WP_COUNT; i++)
                        if (IsKeyPressed(KEY_ONE + i)) in.weaponSlot = i;
                    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P)) {
                        state = ST_PAUSED;
                        menuSel = 0;
                        EnableCursor();
                        break;
                    }
                }
                if (web && !testMode) {
                    // Browsers release the mouse on Esc; treat that as a pause.
                    if (IsCursorHidden()) mouseLocked = true;
                    else if (mouseLocked && !game.player.dead) { state = ST_PAUSED; menuSel = 0; break; }
                    else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) DisableCursor();
                }
                if (IsKeyPressed(KEY_F2)) pixelScale = pixelScale % 6 + 1;
                game.Update(dt, !game.levelComplete);
                if (game.player.dead && game.player.deadT > 1.5f &&
                    (confirm || IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsKeyPressed(KEY_SPACE))) {
                    startLevel(game.levelIndex, hasCarry ? &carry : nullptr);
                }
                if (game.levelComplete) {
                    state = ST_LEVEL_DONE;
                    stateTime = 0;
                    EnableCursor();
                }
                break;
            }
            case ST_PAUSED: {
                menu.push_back("RESUME");
                optionItems(menu);
                menu.push_back("QUIT TO TITLE");
                if (up) { menuSel = (menuSel + (int)menu.size() - 1) % (int)menu.size(); Audio::Play(SFX_MENU, 0.6f); }
                if (down) { menuSel = (menuSel + 1) % (int)menu.size(); Audio::Play(SFX_MENU, 0.6f); }
                if ((left || right) && menuSel >= 1 && menuSel <= 3) adjustOption(menuSel - 1, right ? 1 : -1);
                bool resume = IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P) || (confirm && menuSel == 0) ||
                              (web && IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
                if (resume) { state = ST_PLAYING; mouseLocked = false; DisableCursor(); }
                else if (confirm && menuSel == 4) {
                    game.LoadLevel(0, levelDir, nullptr);
                    game.quipT = 0;
                    state = ST_TITLE;
                    menuSel = 0;
                } else if (confirm) adjustOption(menuSel - 1, 1);
                break;
            }
            case ST_LEVEL_DONE: {
                game.time += dt;
                if (stateTime > 1.0f && (confirm || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))) {
                    Audio::Play(SFX_SWITCH, 0.8f);
                    if (game.levelIndex + 1 < levelCount) {
                        Player p = game.player;
                        startLevel(game.levelIndex + 1, &p);
                    } else {
                        state = ST_VICTORY;
                        stateTime = 0;
                    }
                }
                break;
            }
            case ST_VICTORY: {
                game.time += dt;
                if (stateTime > 2.0f && (confirm || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))) {
                    game.LoadLevel(0, levelDir, nullptr);
                    game.quipT = 0;
                    state = ST_TITLE;
                    menuSel = 0;
                }
                break;
            }
        }

        // ------------------------------------------------------------- render
        int rw = std::max(64, sw / pixelScale), rh = std::max(36, sh / pixelScale);
        if (rw != targetW || rh != targetH) {
            if (targetW) UnloadRenderTexture(target);
            target = LoadRenderTexture(rw, rh);
            SetTextureFilter(target.texture, TEXTURE_FILTER_POINT);
            targetW = rw;
            targetH = rh;
        }
        BeginTextureMode(target);
        ClearBackground(game.level.clearColor);
        game.Draw3D();
        if (state == ST_PLAYING || state == ST_PAUSED) game.DrawViewModel();
        EndTextureMode();

        BeginDrawing();
        ClearBackground(BLACK);
        DrawTexturePro(target.texture, Rectangle{0, 0, (float)rw, (float)-rh}, Rectangle{0, 0, (float)sw, (float)sh},
                       Vector2{0, 0}, 0, WHITE);
        float u = sh / 720.0f;
        switch (state) {
            case ST_TITLE:
                DrawRectangle(0, 0, sw, sh, Color{0, 0, 0, 90});
                DrawTitleLogo(sw, sh, game.time);
                DrawMenu(menu, menuSel, sw, (int)(400 * u), (int)(30 * u));
                DrawTextCentered("WASD move  MOUSE aim  CLICK fire  SPACE jump (hold to jetpack)  E use  1-5 weapons  ESC pause",
                                 sw / 2, sh - (int)(34 * u), (int)(20 * u), Color{180, 180, 200, 255}, 2);
                break;
            case ST_PLAYING:
                DrawHud(game, sw, sh);
                if (web && !testMode && !IsCursorHidden() && !game.player.dead)
                    DrawTextCentered("CLICK TO CAPTURE THE MOUSE", sw / 2, sh / 2 + (int)(60 * u), (int)(30 * u),
                                     Fade01(Color{255, 210, 60, 255}, 0.6f + 0.4f * sinf(stateTime * 5)), 3);
                if (stateTime < 4.0f) {
                    float a = Clamp(4.0f - stateTime, 0, 1);
                    DrawTextCentered(game.level.name.c_str(), sw / 2, (int)(200 * u), (int)(50 * u), Fade01(Color{255, 210, 60, 255}, a), 4);
                    DrawTextCentered(game.level.subtitle.c_str(), sw / 2, (int)(262 * u), (int)(20 * u), Fade01(WHITE, a), 2);
                }
                break;
            case ST_PAUSED:
                DrawHud(game, sw, sh);
                DrawRectangle(0, 0, sw, sh, Color{0, 0, 0, 150});
                DrawTextCentered("PAUSED", sw / 2, (int)(180 * u), (int)(80 * u), Color{255, 210, 60, 255}, 4);
                DrawMenu(menu, menuSel, sw, (int)(320 * u), (int)(30 * u));
                if (web) DrawTextCentered("Click to resume", sw / 2, (int)(560 * u), (int)(20 * u), WHITE, 2);
                break;
            case ST_LEVEL_DONE: {
                DrawRectangle(0, 0, sw, sh, Color{0, 0, 0, 170});
                DrawTextCentered("LEVEL COMPLETE", sw / 2, (int)(120 * u), (int)(70 * u), Color{255, 210, 60, 255}, 4);
                DrawTextCentered(game.level.name.c_str(), sw / 2, (int)(210 * u), (int)(30 * u), WHITE, 3);
                char buf[128];
                snprintf(buf, sizeof buf, "KILLS    %d / %d", game.player.kills, game.enemiesTotal);
                DrawTextCentered(buf, sw / 2, (int)(300 * u), (int)(30 * u), WHITE, 3);
                snprintf(buf, sizeof buf, "SECRETS  %d / %d", game.player.secrets, game.level.secretsTotal);
                DrawTextCentered(buf, sw / 2, (int)(350 * u), (int)(30 * u), WHITE, 3);
                snprintf(buf, sizeof buf, "TIME     %02d:%02d", (int)game.levelTime / 60, (int)game.levelTime % 60);
                DrawTextCentered(buf, sw / 2, (int)(400 * u), (int)(30 * u), WHITE, 3);
                if (stateTime > 1.0f)
                    DrawTextCentered("Press ENTER to continue", sw / 2, (int)(500 * u), (int)(30 * u),
                                     Fade01(Color{255, 210, 60, 255}, 0.6f + 0.4f * sinf(stateTime * 5)), 3);
                break;
            }
            case ST_VICTORY:
                DrawRectangle(0, 0, sw, sh, Color{0, 0, 0, 170});
                DrawTitleLogo(sw, sh, game.time);
                DrawTextCentered("The Warlord is scrap and the mothership is space junk. Earth's frame rate is safe.", sw / 2, (int)(420 * u),
                                 (int)(30 * u), WHITE, 3);
                DrawTextCentered("Thanks for playing!", sw / 2, (int)(470 * u), (int)(30 * u), Color{255, 210, 60, 255}, 3);
                break;
        }
        frame++;
        bool last = testMode && frame >= opt.frames;
        if (opt.shotsAt.count(frame) || (last && !opt.shot.empty())) {
            rlDrawRenderBatchActive();
            SaveScreenshot(opt.shotsAt.count(frame) ? opt.shotsAt[frame] : opt.shot);
        }
        EndDrawing();
        if (last) {
            TraceLog(LOG_INFO, "TEST: frames=%d wall=%.2fs state=%d kills=%d/%d hp=%.0f bossDefeated=%d", frame,
                     GetTime(), (int)state, game.player.kills, game.enemiesTotal, game.player.health, (int)game.bossDefeated);
            return false;
        }
        return true;
    };

#if defined(__EMSCRIPTEN__)
    (void)cleanup;
    emscripten_set_main_loop(WebFrame, 0, 1);
#else
    while (!WindowShouldClose() && g_frame()) {
    }
    cleanup();
#endif
    return 0;
}
