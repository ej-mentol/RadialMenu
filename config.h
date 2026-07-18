#pragma once
#include "shared_state.h"

void LoadMenuConfig();
std::vector<RadialMenuEntry> GetActivePageItems(const RadialMenu& menu, int& outNumPages, int& outCurrentPage);
bool IsCenterEmpty(const RadialMenuEntry& center);
