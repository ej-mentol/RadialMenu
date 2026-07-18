#pragma once
#include "shared_state.h"

#ifndef IM_PI
#define IM_PI 3.14159265358979323846f
#endif

struct ItemAngle {
	float start;
	float end;
};

// Items are distributed evenly around the circle (2*PI / N per sector).
std::vector<ItemAngle> GetItemAngles(const std::vector<RadialMenuEntry>& active_items);
void UpdateItemAnglesCache(const std::vector<RadialMenuEntry>& active_items);
void ClearItemAnglesCache();

extern std::vector<ItemAngle> g_CachedItemAngles;
