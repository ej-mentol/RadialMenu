#include <metahook.h>
#include <cvardef.h>
#include <vector>
#include <string>
#include <map>
#include <math.h>
#include <float.h>
#include <stdarg.h>
#include <chrono>

#define IMGUI_DEFINE_MATH_OPERATORS
#include "../IMGUIExtension/thirdparty/imgui/imgui.h"
#include "../IMGUIExtension/thirdparty/imgui/imgui_internal.h"

#include "exportfuncs.h"
#include "plugins.h"
#include "shared_state.h"
#include "config.h"
#include "geometry.h"
#include "rendering.h"

std::map<std::string, RadialMenu> g_Menus;
std::vector<std::string> g_MenuHistory;
std::string g_ActiveMenuName = "root";
bool g_bConfigLoaded = false;
bool s_bWarpOnOpen = false;
bool g_bRadialMenuVisible = false;
bool g_bOpenedViaHold = false;
std::chrono::steady_clock::time_point g_MenuOpenTime;
std::chrono::steady_clock::time_point g_MenuCloseTime;
std::string g_JsonErrorMsg;
cvar_t* cl_radialmenu_close_on_select = nullptr;
ImVec2 g_vStickOffset = { 0, 0 };
int g_iSelectedSector = -1;
bool g_bMouseMovedSinceOpen = false;
StyleConfig g_Style;
int g_CurrentMenuPage = 0;



void DebugLog(const char* fmt, ...)
{
	char buffer[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buffer, sizeof(buffer), fmt, args);
	va_end(args);

	if (gEngfuncs.Con_Printf)
	{
		gEngfuncs.Con_Printf("%s", buffer);
	}
}

static void LogDebug(const char* fmt, ...)
{
#ifdef _DEBUG
	char buffer[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buffer, sizeof(buffer), fmt, args);
	va_end(args);

	DWORD ticks = GetTickCount();
	char finalMsg[1200];
	sprintf(finalMsg, "[RadialMenu] [%lu ms] %s\n", ticks, buffer);
	OutputDebugStringA(finalMsg);
#endif
}

struct FindWindowData {
	DWORD processId;
	HWND hWnd;
};

static BOOL CALLBACK EnumWindowsProc(HWND hwnd, LPARAM lParam)
{
	FindWindowData* data = (FindWindowData*)lParam;
	DWORD processId = 0;
	GetWindowThreadProcessId(hwnd, &processId);
	if (processId == data->processId)
	{
		char className[256];
		if (GetClassNameA(hwnd, className, sizeof(className)))
		{
			if (strcmp(className, "SDL_app") == 0 || strcmp(className, "ValveHalfLifeWindow") == 0)
			{
				data->hWnd = hwnd;
				return FALSE; // Stop enumerating
			}
		}
	}
	return TRUE;
}

HWND GetGameHWND()
{
	static HWND s_hGameWnd = NULL;
	if (s_hGameWnd)
		return s_hGameWnd;

	FindWindowData data = { GetCurrentProcessId(), NULL };
	EnumWindows(EnumWindowsProc, (LPARAM)&data);
	if (data.hWnd)
	{
		s_hGameWnd = data.hWnd;
		return s_hGameWnd;
	}

	HWND h = FindWindowA("SDL_app", NULL);
	if (!h) h = FindWindowA("ValveHalfLifeWindow", NULL);
	if (h)
	{
		s_hGameWnd = h;
		return s_hGameWnd;
	}

	return GetForegroundWindow();
}

std::string GetFirstUTF8Char(const std::string& str)
{
	if (str.empty()) return "";
	unsigned char b = (unsigned char)str[0];
	size_t len = 1;
	if ((b & 0x80) == 0) len = 1;
	else if ((b & 0xE0) == 0xC0) len = 2;
	else if ((b & 0xF0) == 0xE0) len = 3;
	else if ((b & 0xF8) == 0xF0) len = 4;

	if (str.length() < len) len = str.length();
	return str.substr(0, len);
}

void NavigateTo(const std::string& menuName)
{
	if (g_Menus.find(menuName) != g_Menus.end())
	{
		g_MenuHistory.push_back(g_ActiveMenuName);
		g_ActiveMenuName = menuName;
		g_CurrentMenuPage = 0;
		ClearItemAnglesCache();
		g_MenuOpenTime = std::chrono::steady_clock::now();
	}
}

void NavigateBack()
{
	if (!g_MenuHistory.empty())
	{
		g_ActiveMenuName = g_MenuHistory.back();
		g_MenuHistory.pop_back();
		g_CurrentMenuPage = 0;
		ClearItemAnglesCache();
		g_MenuOpenTime = std::chrono::steady_clock::now();
	}
	else
	{
		ToggleRadialMenu(false);
	}
}

static void ExecuteSelected()
{
	LogDebug("ExecuteSelected: selectedSector = %d, activeMenu = %s", g_iSelectedSector, g_ActiveMenuName.c_str());

	auto mIt = g_Menus.find(g_ActiveMenuName);
	if (mIt == g_Menus.end())
	{
		ToggleRadialMenu(false);
		return;
	}

	const auto& menu = mIt->second;
	bool hasSelection = false;
	RadialMenuEntry selectedEntry;

	int num_pages = 1;
	int current_page = 0;
	std::vector<RadialMenuEntry> active_items = GetActivePageItems(menu, num_pages, current_page);

	// Handle pagination switches first - these now have their own sector IDs
	// (-5/-6), physically distinct from center_split's -3/-4, so no risk of
	// misreading a center click as a page-turn.
	if (g_iSelectedSector == -5)
	{
		if (current_page > 0)
		{
			g_CurrentMenuPage--;
			ClearItemAnglesCache();
		}
		return;
	}
	else if (g_iSelectedSector == -6)
	{
		if (current_page < num_pages - 1)
		{
			g_CurrentMenuPage++;
			ClearItemAnglesCache();
		}
		return;
	}

	bool isBackAction = false;

	if (g_iSelectedSector == -2)
	{
		selectedEntry = menu.center;
		if (!g_MenuHistory.empty() && IsCenterEmpty(selectedEntry))
		{
			isBackAction = true;
			hasSelection = true;
		}
		else
		{
			hasSelection = !selectedEntry.label.empty() || !selectedEntry.command.empty() || !selectedEntry.submenu.empty();
		}
	}
	else if (g_iSelectedSector == -3)
	{
		selectedEntry = menu.center_left;
		hasSelection = !selectedEntry.label.empty() || !selectedEntry.command.empty() || !selectedEntry.submenu.empty();
	}
	else if (g_iSelectedSector == -4)
	{
		selectedEntry = menu.center_right;
		hasSelection = !selectedEntry.label.empty() || !selectedEntry.command.empty() || !selectedEntry.submenu.empty();
	}
	else if (g_iSelectedSector >= 0 && g_iSelectedSector < (int)active_items.size())
	{
		selectedEntry = active_items[g_iSelectedSector];
		if (!selectedEntry.disabled)
		{
			hasSelection = true;
		}
	}

	if (!hasSelection) return;

	if (isBackAction)
	{
		NavigateBack();
		return;
	}

	if (!selectedEntry.submenu.empty())
	{
		NavigateTo(selectedEntry.submenu);
		return;
	}

	if (!selectedEntry.command.empty())
	{
		if (gEngfuncs.pfnClientCmd)
			gEngfuncs.pfnClientCmd((char*)selectedEntry.command.c_str());
	}
	else
	{
		return; // Label-only sector, nothing to execute or close on
	}

	// autoclose: per-item override, falling back to the menu default, falling
	// back to the cl_radialmenu_close_on_select cvar.
	int autoclose_type = selectedEntry.close_override_type != 0 ? selectedEntry.close_override_type : menu.close_default_type;
	bool shouldClose;
	if (autoclose_type == 1) // autoclose: false
		shouldClose = false;
	else if (autoclose_type == 2) // autoclose: true
		shouldClose = true;
	else
		shouldClose = !(cl_radialmenu_close_on_select && cl_radialmenu_close_on_select->value == 0.0f);

	if (shouldClose)
	{
		ToggleRadialMenu(false);
	}
}

class CRadialMenuCallbacks : public IImGuiExtensionCallbacks
{
public:
	int GetAltitude() const override { return 600; }
	const char* GetModuleName() const override { return "RadialMenu"; }

	void Initialize() override
	{
		if (!g_bConfigLoaded)
		{
			LoadMenuConfig();
		}
	}

	void OnImGuiFrame() override
	{
		if (!g_bRadialMenuVisible) return;

		ImGui::SetCurrentContext(g_pImGuiExtension->GetImGuiContext());
		auto& io = ImGui::GetIO();

		glwidth = (int)io.DisplaySize.x;
		glheight = (int)io.DisplaySize.y;
		if (glwidth <= 0 || glheight <= 0) return;

		ImVec2 center = ImVec2(glwidth / 2.0f, glheight / 2.0f);

		if (s_bWarpOnOpen)
		{
			s_bWarpOnOpen = false;
			HWND hwnd = GetGameHWND();
			if (hwnd)
			{
				POINT pt = { (int)center.x, (int)center.y };
				ClientToScreen(hwnd, &pt);
				SetCursorPos(pt.x, pt.y);
			}
			io.MousePos = center;
		}

		ImVec2 mouseOffset = io.MousePos - center;
		float dist = sqrtf(mouseOffset.x * mouseOffset.x + mouseOffset.y * mouseOffset.y);
		if (dist > g_Style.move_threshold_px)
		{
			g_bMouseMovedSinceOpen = true;
		}

		g_vStickOffset = mouseOffset;
		io.MouseDrawCursor = true;

		auto mIt = g_Menus.find(g_ActiveMenuName);
		if (mIt != g_Menus.end())
		{
			const auto& menu = mIt->second;
			if (!menu.items.empty())
			{
				int num_pages = 1;
				int current_page = 0;
				std::vector<RadialMenuEntry> active_items = GetActivePageItems(menu, num_pages, current_page);
				UpdateItemAnglesCache(active_items);

				bool isCenterAutoBack = !g_MenuHistory.empty() && IsCenterEmpty(menu.center);

				g_iSelectedSector = -1;

				// Pagination arrows now live outside the ring, as their own hit-test
				// anchors independent of the center circle - no longer competes with
				// center_split/BACK for the same pixels.
				if (num_pages > 1)
				{
					ImVec2 leftArrowPos = center - ImVec2(g_Style.radius_max + g_Style.pagination_arrow_offset, 0.0f);
					ImVec2 rightArrowPos = center + ImVec2(g_Style.radius_max + g_Style.pagination_arrow_offset, 0.0f);

					ImVec2 dLeftVec = io.MousePos - leftArrowPos;
					float dLeft = sqrtf(dLeftVec.x * dLeftVec.x + dLeftVec.y * dLeftVec.y);
					ImVec2 dRightVec = io.MousePos - rightArrowPos;
					float dRight = sqrtf(dRightVec.x * dRightVec.x + dRightVec.y * dRightVec.y);

					if (dLeft <= g_Style.pagination_arrow_radius && current_page > 0)
						g_iSelectedSector = -5; // PREV (was -3 - collided with center_split left)
					else if (dRight <= g_Style.pagination_arrow_radius && current_page < num_pages - 1)
						g_iSelectedSector = -6; // NEXT (was -4 - collided with center_split right)
				}

				if (g_iSelectedSector != -1)
				{
					// Pagination arrow already claimed this frame's sector - skip
					// the ring-distance logic entirely so it can't overwrite it.
				}
				else if (dist <= g_Style.radius_min)
				{
					if (menu.center_split)
					{
						if (mouseOffset.x < 0)
						{
							if ((!menu.center_left.label.empty() || !menu.center_left.command.empty() || !menu.center_left.submenu.empty()) && !menu.center_left.disabled)
								g_iSelectedSector = -3;
							else
								g_iSelectedSector = -1;
						}
						else
						{
							if ((!menu.center_right.label.empty() || !menu.center_right.command.empty() || !menu.center_right.submenu.empty()) && !menu.center_right.disabled)
								g_iSelectedSector = -4;
							else
								g_iSelectedSector = -1;
						}
					}
					else
					{
						if (((!menu.center.label.empty() || !menu.center.command.empty() || !menu.center.submenu.empty()) && !menu.center.disabled) || (isCenterAutoBack && !menu.center.disabled))
						{
							g_iSelectedSector = -2;
						}
						else
						{
							g_iSelectedSector = -1;
						}
					}
				}
				else if (dist >= g_Style.radius_max)
				{
					g_iSelectedSector = -1;
				}
				else
				{
					float angle = atan2f(mouseOffset.y, mouseOffset.x);
					if (angle < 0) angle += 2.0f * IM_PI;

					g_iSelectedSector = -1;
					std::vector<ItemAngle> item_angles = g_CachedItemAngles;
					for (int i = 0; i < (int)item_angles.size(); i++)
					{
						float start = item_angles[i].start;
						float end = item_angles[i].end;

						while (start < 0) start += 2.0f * IM_PI;
						while (start >= 2.0f * IM_PI) start -= 2.0f * IM_PI;
						while (end < 0) end += 2.0f * IM_PI;
						while (end >= 2.0f * IM_PI) end -= 2.0f * IM_PI;

						bool in_range = false;
						if (start <= end)
						{
							in_range = (angle >= start && angle <= end);
						}
						else
						{
							in_range = (angle >= start || angle <= end);
						}

						if (in_range)
						{
							if (!active_items[i].disabled)
							{
								g_iSelectedSector = i;
							}
							break;
						}
					}
				}
			}
			else
			{
				g_iSelectedSector = -1;
			}
		}

		auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_MenuOpenTime).count();

		DrawRadialMenu(elapsedMs);

		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			if (elapsedMs > g_Style.click_cooldown_ms)
			{
				ExecuteSelected();
			}
		}
		else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
		{
			if (elapsedMs > g_Style.click_cooldown_ms)
			{
				NavigateBack();
			}
		}
	}

	bool WantsInputCapture() const override
	{
		return g_bRadialMenuVisible;
	}

	bool AllowKeyPassthrough(int keynum, const char* pszCurrentBinding) const override
	{
		if (pszCurrentBinding && strstr(pszCurrentBinding, "rm_show") != nullptr)
			return true;
		return IImGuiExtensionCallbacks::AllowKeyPassthrough(keynum, pszCurrentBinding);
	}

	void OnForceRelease() override
	{
		g_bRadialMenuVisible = false;
		g_vStickOffset = { 0, 0 };
	}
};

static CRadialMenuCallbacks g_RadialMenuCallbacks;

IImGuiExtensionCallbacks* GetRadialMenuCallbacks()
{
	return &g_RadialMenuCallbacks;
}

void ToggleRadialMenu(bool active)
{
	LogDebug("ToggleRadialMenu: active = %d, current = %d", active, g_bRadialMenuVisible);
	if (g_bRadialMenuVisible == active) return;

	if (active)
	{
		auto elapsedSinceCloseMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_MenuCloseTime).count();
		if (elapsedSinceCloseMs < 100)
		{
			gEngfuncs.Con_DPrintf("[RadialMenu] Blocked open request due to cooldown (%lldms < 100ms)\n", elapsedSinceCloseMs);
			return;
		}

		g_bRadialMenuVisible = active;
		g_vStickOffset = { 0, 0 };
		g_iSelectedSector = -1;
		g_bMouseMovedSinceOpen = false;
		g_CurrentMenuPage = 0;
		g_ActiveMenuName = "root";
		g_MenuHistory.clear();
		LoadMenuConfig();
		ClearItemAnglesCache();
		s_bWarpOnOpen = true;
		g_MenuOpenTime = std::chrono::steady_clock::now();
	}
	else
	{
		g_bRadialMenuVisible = active;
		g_MenuCloseTime = std::chrono::steady_clock::now();
	}
}

static void IN_RadialMenuDown(void)
{
	LogDebug("IN_RadialMenuDown called");
	g_bOpenedViaHold = true;
	ToggleRadialMenu(true);
}
static void IN_RadialMenuUp(void)
{
	LogDebug("IN_RadialMenuUp: visible = %d, openedViaHold = %d", g_bRadialMenuVisible, g_bOpenedViaHold);
	if (g_bRadialMenuVisible && g_bOpenedViaHold)
	{
		// Releasing the hold-key never executes a selection - only an explicit
		// mouse click (left-click, see OnImGuiFrame) does. Release just closes
		// the menu, same as before but unconditionally, no accidental commits.
		ToggleRadialMenu(false);
	}
}

static void IN_RadialMenuToggle(void)
{
	LogDebug("IN_RadialMenuToggle called, visible = %d", g_bRadialMenuVisible);
	if (g_bRadialMenuVisible)
	{
		ToggleRadialMenu(false);
	}
	else
	{
		g_bOpenedViaHold = false;
		ToggleRadialMenu(true);
	}
}

void HUD_Init(void)
{
	gExportfuncs.HUD_Init();
	gEngfuncs.pfnAddCommand("+rm_show", IN_RadialMenuDown);
	gEngfuncs.pfnAddCommand("-rm_show", IN_RadialMenuUp);
	gEngfuncs.pfnAddCommand("rm_show", IN_RadialMenuToggle);

	cl_radialmenu_close_on_select = gEngfuncs.pfnRegisterVariable("cl_radialmenu_close_on_select", "1", FCVAR_CLIENTDLL | FCVAR_ARCHIVE);
}
