#pragma once
#include "Game.h"

void DrawTextOutlined(const char* text, int x, int y, int size, Color col, int outline = 2);
void DrawTextCentered(const char* text, int cx, int y, int size, Color col, int outline = 2);
void DrawHud(const Game& g, int sw, int sh);
void DrawTitleLogo(int sw, int sh, float time);
void DrawMenu(const std::vector<std::string>& items, int selected, int sw, int y0, int size);
