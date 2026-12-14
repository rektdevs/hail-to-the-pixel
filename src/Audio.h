#pragma once
#include "Common.h"

enum SfxId {
    SFX_PISTOL, SFX_SHOTGUN, SFX_MINIGUN, SFX_ROCKET, SFX_EXPLODE, SFX_PUNCH, SFX_ENEMY_SHOT,
    SFX_DRONE_SHOT, SFX_ENEMY_PAIN, SFX_ENEMY_DIE, SFX_BRUTE_ROAR, SFX_PLAYER_PAIN, SFX_PICKUP,
    SFX_WEAPON_PICKUP, SFX_DOOR, SFX_SWITCH, SFX_SECRET, SFX_EMPTY, SFX_GIB, SFX_RICOCHET,
    SFX_PUMP, SFX_SPINUP, SFX_ALERT, SFX_MENU, SFX_JETPACK, SFX_COUNT
};

namespace Audio {
void Init();
void Shutdown();
bool Ready();
// Play a sound. If `at` is given the volume/pan are derived from the listener.
void Play(SfxId id, float volume = 1.0f, float pitch = 1.0f);
void PlayAt(SfxId id, Vector3 at, float volume = 1.0f, float pitch = 1.0f);
void SetListener(Vector3 pos, float yaw);
void StartMusic(int track);
void StopMusic();
void SetMusicVolume(float v);
void SetSfxVolume(float v);
}
