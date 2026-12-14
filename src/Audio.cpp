// Every sound in the game is synthesised at start-up: no audio files needed.
#include "Audio.h"

#include <algorithm>
#include <atomic>
#include <functional>

namespace {

constexpr int SR = 22050;
constexpr int ALIASES = 4;

bool g_ready = false;
Sound g_snd[SFX_COUNT][ALIASES];
int g_next[SFX_COUNT];
Vector3 g_listener{};
float g_listenerYaw = 0;
float g_sfxVol = 0.8f;

AudioStream g_stream{};
bool g_streamOk = false;
std::vector<short> g_music[2];
std::atomic<int> g_track{-1};
size_t g_musicPos = 0;

Rng g_arng{0xA0D10u};
float Noise() { return g_arng.f() * 2.0f - 1.0f; }

float Saw(float ph) { return 2.0f * (ph - floorf(ph + 0.5f)); }
float Sq(float ph) { return (ph - floorf(ph)) < 0.5f ? 1.0f : -1.0f; }

Sound MakeSound(float seconds, const std::function<float(float, int)>& gen) {
    int n = (int)(seconds * SR);
    std::vector<short> data(n);
    float peak = 0.001f;
    std::vector<float> tmp(n);
    for (int i = 0; i < n; i++) {
        tmp[i] = gen((float)i / SR, i);
        peak = std::max(peak, fabsf(tmp[i]));
    }
    float norm = 0.9f / peak;
    for (int i = 0; i < n; i++) {
        float fade = std::min(1.0f, (n - i) / (0.01f * SR));  // de-click tail
        data[i] = (short)(Clamp(tmp[i] * norm * fade, -1.f, 1.f) * 32000);
    }
    Wave w{};
    w.frameCount = (unsigned)n;
    w.sampleRate = SR;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = data.data();
    return LoadSoundFromWave(w);
}

// One-pole low pass that keeps its state between samples.
struct LP {
    float y = 0;
    float operator()(float x, float a) { y += a * (x - y); return y; }
};

void BuildSounds() {
    auto add = [](SfxId id, float sec, std::function<float(float, int)> g) { g_snd[id][0] = MakeSound(sec, g); };

    { LP lp; add(SFX_PISTOL, 0.3f, [lp](float t, int) mutable {
        return lp(Noise(), 0.45f) * expf(-t * 28) + sinf(2 * PI_F * 110 * t) * expf(-t * 30) * 0.9f; }); }
    { LP lp; add(SFX_SHOTGUN, 0.7f, [lp](float t, int) mutable {
        return lp(Noise(), 0.25f) * expf(-t * 8) * 1.2f + sinf(2 * PI_F * 65 * t) * expf(-t * 12); }); }
    { LP lp; add(SFX_MINIGUN, 0.11f, [lp](float t, int) mutable {
        return lp(Noise(), 0.5f) * expf(-t * 45) + Sq(170 * t) * 0.25f * expf(-t * 60); }); }
    { LP lp; add(SFX_ROCKET, 0.8f, [lp](float t, int) mutable {
        float env = std::min(1.0f, t * 25) * expf(-t * 3.5f);
        return lp(Noise(), 0.05f + t * 0.25f) * env + sinf(2 * PI_F * (90 - 40 * t) * t) * env * 0.4f; }); }
    { LP lp, lp2; add(SFX_EXPLODE, 1.6f, [lp, lp2](float t, int) mutable {
        float n = lp(Noise(), 0.08f) * 3.0f;
        float boom = sinf(2 * PI_F * (55 - 25 * t) * t);
        return tanhf((n + boom) * 1.5f) * expf(-t * 2.8f) + lp2(Noise(), 0.6f) * expf(-t * 20) * 0.6f; }); }
    { LP lp; add(SFX_PUNCH, 0.18f, [lp](float t, int) mutable {
        return sinf(2 * PI_F * (140 - 300 * t) * t) * expf(-t * 22) + lp(Noise(), 0.4f) * expf(-t * 60) * 0.7f; }); }
    add(SFX_ENEMY_SHOT, 0.3f, [](float t, int) {
        float f = 1300 * expf(-t * 7) + 200;
        return Sq(f * t) * 0.6f * expf(-t * 9); });
    add(SFX_DRONE_SHOT, 0.16f, [](float t, int) {
        float f = 2200 - 7000 * t;
        return sinf(2 * PI_F * f * t) * expf(-t * 14); });
    { LP lp; add(SFX_ENEMY_PAIN, 0.35f, [lp](float t, int) mutable {
        float f = 230 - 160 * t + sinf(t * 70) * 15;
        return lp(Saw(f * t), 0.25f) * expf(-t * 6) * 1.5f; }); }
    { LP lp; add(SFX_ENEMY_DIE, 0.9f, [lp](float t, int) mutable {
        float f = 320 * expf(-t * 2.5f) + 40;
        float am = 0.6f + 0.4f * sinf(2 * PI_F * 28 * t);
        return lp(Saw(f * t) + Noise() * 0.3f, 0.2f) * am * expf(-t * 3.2f) * 1.6f; }); }
    { LP lp; add(SFX_BRUTE_ROAR, 1.1f, [lp](float t, int) mutable {
        float f = 85 + sinf(t * 9) * 8;
        float env = std::min(1.0f, t * 8) * expf(-t * 2.2f);
        return tanhf(lp(Saw(f * t) + Saw(f * 1.5f * t) * 0.5f + Noise() * 0.4f, 0.18f) * 4) * env; }); }
    { LP lp; add(SFX_PLAYER_PAIN, 0.3f, [lp](float t, int) mutable {
        float f = 170 - 110 * t;
        return lp(Saw(f * t), 0.18f) * std::min(1.f, t * 40) * expf(-t * 7) * 2; }); }
    add(SFX_PICKUP, 0.25f, [](float t, int) {
        float f = t < 0.07f ? 660 : t < 0.14f ? 880 : 1320;
        return Sq(f * t) * 0.4f * expf(-t * 6); });
    add(SFX_WEAPON_PICKUP, 0.55f, [](float t, int) {
        if (t < 0.05f) return Noise() * expf(-t * 80);
        float notes[4] = {440, 554, 659, 880};
        int k = std::min(3, (int)((t - 0.05f) / 0.1f));
        return (Sq(notes[k] * t) * 0.3f + Saw(notes[k] * 0.5f * t) * 0.3f) * expf(-(t - 0.05f) * 3); });
    { LP lp; add(SFX_DOOR, 1.1f, [lp](float t, int) mutable {
        float env = std::min(1.f, t * 10) * std::min(1.f, (1.1f - t) * 4);
        return lp(Saw(55 * t) + Noise() * 0.5f, 0.06f) * env * 2; }); }
    add(SFX_SWITCH, 0.15f, [](float t, int) { return (Noise() * 0.5f + Sq(900 * t) * 0.5f) * expf(-t * 40); });
    add(SFX_SECRET, 0.9f, [](float t, int) {
        float notes[4] = {880, 1108, 1318, 1760};
        int k = std::min(3, (int)(t / 0.12f));
        return sinf(2 * PI_F * notes[k] * t) * expf(-fmodf(t, 0.12f) * 6) * expf(-t * 1.5f); });
    add(SFX_EMPTY, 0.06f, [](float t, int) { return Sq(1800 * t) * expf(-t * 90); });
    { LP lp; add(SFX_GIB, 0.55f, [lp](float t, int) mutable {
        float am = 0.5f + 0.5f * sinf(2 * PI_F * 18 * t);
        return lp(Noise(), 0.12f) * am * expf(-t * 5) * 2.5f; }); }
    add(SFX_RICOCHET, 0.3f, [](float t, int) {
        return sinf(2 * PI_F * (3200 - 4000 * t) * t) * expf(-t * 12) * 0.5f + Noise() * expf(-t * 70) * 0.5f; });
    add(SFX_PUMP, 0.35f, [](float t, int) {
        float a = expf(-t * 70), b = t > 0.17f ? expf(-(t - 0.17f) * 70) : 0;
        return Noise() * (a + b) + Sq(400 * t) * (a + b) * 0.3f; });
    add(SFX_SPINUP, 0.45f, [](float t, int) {
        float f = 200 + 900 * t;
        return (Saw(f * t) * 0.3f + Noise() * 0.1f) * std::min(1.f, t * 10) * (1 - t / 0.45f); });
    add(SFX_ALERT, 0.45f, [](float t, int) {
        float f = 520 + sinf(t * 90) * 120 + t * 300;
        return (Sq(f * t) * 0.3f + Saw(f * 0.5f * t) * 0.3f) * expf(-t * 4); });
    { LP lp, lp2; add(SFX_JETPACK, 0.22f, [lp, lp2](float t, int) mutable {
        float env = std::min(1.0f, t * 30) * std::min(1.0f, (0.22f - t) * 20);
        return (lp(Noise(), 0.18f) * 1.4f + lp2(Noise(), 0.6f) * 0.3f + sinf(2 * PI_F * 70 * t) * 0.3f) * env; }); }
    add(SFX_MENU, 0.08f, [](float t, int) { return Sq(990 * t) * 0.4f * expf(-t * 30); });

    for (int i = 0; i < SFX_COUNT; i++)
        for (int a = 1; a < ALIASES; a++) g_snd[i][a] = LoadSoundAlias(g_snd[i][0]);
}

// ---------------------------------------------------------------------------
// A small procedurally composed rock loop.
// ---------------------------------------------------------------------------
std::vector<short> ComposeTrack(int track) {
    const float bpm = track == 0 ? 140.0f : 156.0f;
    const float step = 60.0f / bpm / 4.0f;  // sixteenth note
    const int steps = 128;
    int n = (int)(steps * step * SR);
    std::vector<float> mix(n, 0.0f);

    const float root = track == 0 ? 82.41f : 73.42f;  // E2 / D2
    // riff: semitone offsets, -99 = rest
    const int riffA[16] = {0, 0, -99, 0, 3, -99, 0, -99, 5, -99, 0, -99, 6, 5, 3, -99};
    const int riffB[16] = {0, 0, -99, 0, -2, -99, 0, -99, 3, -99, 5, -99, 3, -99, -2, -99};
    const int riffC[16] = {0, -99, 0, 0, 7, -99, 6, -99, 5, -99, 3, -99, 0, 3, 5, 6};
    const int* bars[4] = {riffA, riffA, riffB, track == 0 ? riffA : riffC};
    const int lead[32] = {12, -99, 15, -99, 17, -99, 15, 12, 19, -99, 17, -99, 15, -99, 12, -99,
                          12, -99, 15, -99, 17, -99, 18, 17, 15, -99, 12, -99, 10, -99, 12, -99};

    auto addTone = [&](int start, float dur, const std::function<float(float)>& f) {
        int len = (int)(dur * SR);
        for (int i = 0; i < len && start + i < n; i++) mix[start + i] += f((float)i / SR);
    };

    for (int s = 0; s < steps; s++) {
        int start = (int)(s * step * SR);
        int inBar = s % 16;
        int bar = (s / 16) % 4;
        // drums
        if (inBar == 0 || inBar == 8 || inBar == 10 || (track == 1 && inBar == 3))
            addTone(start, 0.3f, [](float t) { return sinf(2 * PI_F * (45 + 90 * expf(-t * 25)) * t) * expf(-t * 10) * 0.9f; });
        if (inBar == 4 || inBar == 12) {
            LP lp;
            addTone(start, 0.25f, [lp](float t) mutable {
                return (lp(Noise(), 0.5f) * 0.6f + sinf(2 * PI_F * 190 * t) * 0.3f) * expf(-t * 16); });
        }
        if (inBar % 2 == 0) {
            LP lp;
            addTone(start, 0.06f, [lp](float t) mutable { float x = Noise(); return (x - lp(x, 0.5f)) * 0.25f * expf(-t * 60); });
        }
        // rhythm guitar power chords (distorted saws)
        int note = bars[bar][inBar];
        if (note != -99) {
            float f = root * powf(2.0f, note / 12.0f);
            LP lp;
            addTone(start, step * 1.9f, [f, lp](float t) mutable {
                float x = Saw(f * t) + Saw(f * 1.4983f * t) * 0.8f + Saw(f * 2 * t) * 0.4f;
                return lp(tanhf(x * 2.5f), 0.35f) * expf(-t * 7) * 0.32f; });
        }
        // lead on the second half
        if (s >= 64 && (s % 2 == 0)) {
            int ln = lead[(s - 64) / 2];
            if (ln != -99) {
                float f = root * 2 * powf(2.0f, ln / 12.0f);
                addTone(start, step * 2.2f, [f](float t) {
                    float vib = 1 + 0.006f * sinf(t * 35);
                    return (Sq(f * vib * t) * 0.5f + Saw(f * vib * t) * 0.5f) * std::min(1.f, t * 60) * expf(-t * 3) * 0.12f; });
            }
        }
    }
    std::vector<short> out(n);
    for (int i = 0; i < n; i++) out[i] = (short)(tanhf(mix[i] * 0.9f) * 26000);
    return out;
}

void MusicCallback(void* buffer, unsigned int frames) {
    short* out = (short*)buffer;
    int tr = g_track.load();
    if (tr < 0 || g_music[tr].empty()) {
        for (unsigned i = 0; i < frames; i++) out[i] = 0;
        return;
    }
    const auto& m = g_music[tr];
    for (unsigned i = 0; i < frames; i++) {
        out[i] = m[g_musicPos];
        if (++g_musicPos >= m.size()) g_musicPos = 0;
    }
}

}  // namespace

namespace Audio {

void Init() {
    InitAudioDevice();
    g_ready = IsAudioDeviceReady();
    if (!g_ready) {
        TraceLog(LOG_WARNING, "Audio device unavailable - running silent");
        return;
    }
    BuildSounds();
    g_music[0] = ComposeTrack(0);
    g_music[1] = ComposeTrack(1);
    SetAudioStreamBufferSizeDefault(4096);
    g_stream = LoadAudioStream(SR, 16, 1);
    SetAudioStreamCallback(g_stream, MusicCallback);
    SetAudioStreamVolume(g_stream, 0.45f);
    PlayAudioStream(g_stream);
    g_streamOk = true;
}

void Shutdown() {
    if (!g_ready) return;
    if (g_streamOk) UnloadAudioStream(g_stream);
    for (int i = 0; i < SFX_COUNT; i++) {
        for (int a = 1; a < ALIASES; a++) UnloadSoundAlias(g_snd[i][a]);
        UnloadSound(g_snd[i][0]);
    }
    CloseAudioDevice();
    g_ready = false;
}

bool Ready() { return g_ready; }

void Play(SfxId id, float volume, float pitch) {
    if (!g_ready) return;
    Sound& s = g_snd[id][g_next[id]];
    g_next[id] = (g_next[id] + 1) % ALIASES;
    SetSoundVolume(s, Clamp(volume * g_sfxVol, 0, 1));
    SetSoundPitch(s, pitch);
    SetSoundPan(s, 0.5f);
    PlaySound(s);
}

void PlayAt(SfxId id, Vector3 at, float volume, float pitch) {
    if (!g_ready) return;
    Vector3 d = Vector3Subtract(at, g_listener);
    float dist = Vector3Length(d);
    float att = Clamp(1.0f - dist / 45.0f, 0.0f, 1.0f);
    att *= att;
    if (att <= 0.01f) return;
    Vector3 right = V3(-cosf(g_listenerYaw), 0, sinf(g_listenerYaw));
    float side = dist > 0.1f ? Vector3DotProduct(Vector3Scale(d, 1.0f / dist), right) : 0.0f;
    Sound& s = g_snd[id][g_next[id]];
    g_next[id] = (g_next[id] + 1) % ALIASES;
    SetSoundVolume(s, Clamp(volume * att * g_sfxVol, 0, 1));
    SetSoundPitch(s, pitch);
    SetSoundPan(s, 0.5f - side * 0.4f);
    PlaySound(s);
}

void SetListener(Vector3 pos, float yaw) {
    g_listener = pos;
    g_listenerYaw = yaw;
}

void StartMusic(int track) {
    if (g_track.load() != track) g_musicPos = 0;
    g_track.store(track);
}
void StopMusic() { g_track.store(-1); }
void SetMusicVolume(float v) { if (g_streamOk) SetAudioStreamVolume(g_stream, v); }
void SetSfxVolume(float v) { g_sfxVol = v; }

}  // namespace Audio
