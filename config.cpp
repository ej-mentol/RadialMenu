#include <metahook.h>
#include <fstream>
#include <sstream>
#include <set>
#include <rapidjson/document.h>
#include <rapidjson/error/en.h>
#include "config.h"
#include "plugins.h"

static void WriteDefaultConfig(const char* szPath)
{
	std::ofstream file(szPath);
	if (!file.is_open()) return;

	file << R"({
  "style": {
    "hover_color": [0, 150, 136, 220],
    "sector_color": [33, 33, 33, 220],
    "service_color": [70, 80, 95, 220],
    "service_hover_color": [100, 120, 140, 250],
    "deadzone_ratio": 0.4,
    "radius_min": 55.0,
    "radius_max": 190.0,
    "click_cooldown_ms": 100,
    "animation_duration_ms": 75,
    "move_threshold_px": 15.0
  },
  "menus": {
    "root": {
      "autoclose": false,
      "center": {
        "left": {
          "label": "AMMO",
          "symbolic_icon": "\uf05b",
          "icon_scale": 1.2,
          "command": "say /buyammo",
          "autoclose": false
        },
        "right": {
          "label": "HE",
          "symbolic_icon": "\uf1e2",
          "icon_scale": 1.2,
          "command": "say /buyhe",
          "autoclose": true
        }
      },
      "items": [
        {
          "label": "Weapons",
          "symbolic_icon": "\uf07a",
          "icon_scale": 1.2,
          "submenu": "weapons"
        },
        {
          "label": "Equipment",
          "symbolic_icon": "\uf469",
          "icon_scale": 1.2,
          "submenu": "equipment"
        }
      ]
    },
    "weapons": {
      "autoclose": true,
      "items": [
        {
          "label": "Glock",
          "symbolic_icon": "\uf05b",
          "command": "say /buy glock"
        },
        {
          "label": "Shotgun",
          "symbolic_icon": "\uf06d",
          "command": "say /buy shotgun"
        }
      ]
    },
    "equipment": {
      "autoclose": false,
      "items": [
        {
          "label": "HE Grenade",
          "symbolic_icon": "\uf1e2",
          "command": "say /buy he",
          "autoclose": true
        },
        {
          "label": "Kevlar",
          "symbolic_icon": "\uf3ed",
          "command": "say /buy kevlar",
          "autoclose": false
        }
      ]
    }
  }
})" << std::endl;
}

static void ParseMenuEntry(const rapidjson::Value& obj, RadialMenuEntry& entry, const std::string& menuName, const std::string& entryType)
{
	if (obj.HasMember("label") && obj["label"].IsString())
		entry.label = obj["label"].GetString();
	if (obj.HasMember("command") && obj["command"].IsString())
		entry.command = obj["command"].GetString();
	if (obj.HasMember("submenu") && obj["submenu"].IsString())
		entry.submenu = obj["submenu"].GetString();
	if (obj.HasMember("autoclose") && obj["autoclose"].IsBool())
		entry.close_override_type = obj["autoclose"].GetBool() ? 2 : 1;
	if (obj.HasMember("symbolic_icon") && obj["symbolic_icon"].IsString())
	{
		entry.symbolic_icon = GetFirstUTF8Char(obj["symbolic_icon"].GetString());
	}
	if (obj.HasMember("icon_scale") && obj["icon_scale"].IsNumber())
		entry.icon_scale = obj["icon_scale"].GetFloat();
	if (obj.HasMember("disabled") && obj["disabled"].IsBool())
		entry.disabled = obj["disabled"].GetBool();

	// Parse overrides
	if (obj.HasMember("description") && obj["description"].IsString())
	{
		entry.description = obj["description"].GetString();
	}
	if (obj.HasMember("icon_color") && obj["icon_color"].IsArray() && obj["icon_color"].Size() >= 4)
	{
		entry.icon_color = IM_COL32(
			obj["icon_color"][0].GetInt(),
			obj["icon_color"][1].GetInt(),
			obj["icon_color"][2].GetInt(),
			obj["icon_color"][3].GetInt()
		);
		entry.has_icon_color = true;
	}
	if (obj.HasMember("description_color") && obj["description_color"].IsArray() && obj["description_color"].Size() >= 4)
	{
		entry.description_color = IM_COL32(
			obj["description_color"][0].GetInt(),
			obj["description_color"][1].GetInt(),
			obj["description_color"][2].GetInt(),
			obj["description_color"][3].GetInt()
		);
		entry.has_description_color = true;
	}
	if (obj.HasMember("color_override") && obj["color_override"].IsArray() && obj["color_override"].Size() >= 4)
	{
		entry.color_override = IM_COL32(
			obj["color_override"][0].GetInt(),
			obj["color_override"][1].GetInt(),
			obj["color_override"][2].GetInt(),
			obj["color_override"][3].GetInt()
		);
	}
	if (obj.HasMember("hover_color_override") && obj["hover_color_override"].IsArray() && obj["hover_color_override"].Size() >= 4)
	{
		entry.hover_color_override = IM_COL32(
			obj["hover_color_override"][0].GetInt(),
			obj["hover_color_override"][1].GetInt(),
			obj["hover_color_override"][2].GetInt(),
			obj["hover_color_override"][3].GetInt()
		);
	}
}

void LoadMenuConfig()
{
	g_Menus.clear();
	g_bConfigLoaded = true;

	// Set hardcoded default style config
	g_Style.hover_color = IM_COL32(255, 160, 0, 250);
	g_Style.sector_color = IM_COL32(45, 45, 45, 200);
	g_Style.deadzone_ratio = 0.4f;
	g_Style.radius_min = 55.0f;
	g_Style.radius_max = 190.0f;
	g_Style.click_cooldown_ms = 100;
	g_Style.animation_duration_ms = 75;
	g_Style.move_threshold_px = 15.0f;
	g_Style.service_color = IM_COL32(70, 80, 95, 220);
	g_Style.service_hover_color = IM_COL32(100, 120, 140, 250);

	char szPath[MAX_PATH] = {};
	FILESYSTEM_ANY_CREATEDIR("radialmenu", "GAME");
	if (!FILESYSTEM_ANY_GETLOCALPATH("radialmenu/radialmenu.json", szPath, sizeof(szPath)))
	{
		DebugLog("[RadialMenu] Failed to resolve radialmenu.json path via IFileSystem\n");
		return;
	}

	for (char* p = szPath; *p; ++p)
		if (*p == '\\') *p = '/';

	std::ifstream file(szPath);
	if (!file.is_open())
	{
		WriteDefaultConfig(szPath);
		file.open(szPath);
		if (!file.is_open())
		{
			DebugLog("[RadialMenu] Config file not found and failed to create default config at: %s\n", szPath);
			return;
		}
	}

	std::stringstream buffer;
	buffer << file.rdbuf();
	std::string content = buffer.str();

	rapidjson::Document doc;
	doc.Parse(content.c_str());

	if (doc.HasParseError())
	{
		char errBuf[256];
		sprintf(errBuf, "%s (offset %u)",
			rapidjson::GetParseError_En(doc.GetParseError()),
			(unsigned)doc.GetErrorOffset());
		g_JsonErrorMsg = errBuf;

		DebugLog("[RadialMenu] JSON parse error: %s at: %s\n", errBuf, szPath);
		return;
	}
	g_JsonErrorMsg.clear();

	if (doc.HasMember("style") && doc["style"].IsObject())
	{
		const auto& style = doc["style"];
		if (style.HasMember("hover_color") && style["hover_color"].IsArray() && style["hover_color"].Size() >= 4)
		{
			g_Style.hover_color = IM_COL32(
				style["hover_color"][0].GetInt(),
				style["hover_color"][1].GetInt(),
				style["hover_color"][2].GetInt(),
				style["hover_color"][3].GetInt()
			);
		}
		if (style.HasMember("sector_color") && style["sector_color"].IsArray() && style["sector_color"].Size() >= 4)
		{
			g_Style.sector_color = IM_COL32(
				style["sector_color"][0].GetInt(),
				style["sector_color"][1].GetInt(),
				style["sector_color"][2].GetInt(),
				style["sector_color"][3].GetInt()
			);
		}
		if (style.HasMember("service_color") && style["service_color"].IsArray() && style["service_color"].Size() >= 4)
		{
			g_Style.service_color = IM_COL32(
				style["service_color"][0].GetInt(),
				style["service_color"][1].GetInt(),
				style["service_color"][2].GetInt(),
				style["service_color"][3].GetInt()
			);
		}
		if (style.HasMember("service_hover_color") && style["service_hover_color"].IsArray() && style["service_hover_color"].Size() >= 4)
		{
			g_Style.service_hover_color = IM_COL32(
				style["service_hover_color"][0].GetInt(),
				style["service_hover_color"][1].GetInt(),
				style["service_hover_color"][2].GetInt(),
				style["service_hover_color"][3].GetInt()
			);
		}
		if (style.HasMember("deadzone_ratio") && style["deadzone_ratio"].IsNumber())
		{
			g_Style.deadzone_ratio = style["deadzone_ratio"].GetFloat();
		}
		if (style.HasMember("radius_min") && style["radius_min"].IsNumber())
		{
			g_Style.radius_min = style["radius_min"].GetFloat();
		}
		if (style.HasMember("radius_max") && style["radius_max"].IsNumber())
		{
			g_Style.radius_max = style["radius_max"].GetFloat();
		}
		if (style.HasMember("click_cooldown_ms") && style["click_cooldown_ms"].IsInt())
		{
			g_Style.click_cooldown_ms = style["click_cooldown_ms"].GetInt();
		}
		if (style.HasMember("animation_duration_ms") && style["animation_duration_ms"].IsInt())
		{
			g_Style.animation_duration_ms = style["animation_duration_ms"].GetInt();
		}
		if (style.HasMember("move_threshold_px") && style["move_threshold_px"].IsNumber())
		{
			g_Style.move_threshold_px = style["move_threshold_px"].GetFloat();
		}
	}

	if (doc.HasMember("menus") && doc["menus"].IsObject())
	{
		const auto& menusObj = doc["menus"];
		for (auto mIt = menusObj.MemberBegin(); mIt != menusObj.MemberEnd(); ++mIt)
		{
			std::string menuName = mIt->name.GetString();
			if (!mIt->value.IsObject()) continue;

			const auto& menuObj = mIt->value;
			RadialMenu menu;

			if (menuObj.HasMember("autoclose") && menuObj["autoclose"].IsBool())
				menu.close_default_type = menuObj["autoclose"].GetBool() ? 2 : 1;

			if (menuObj.HasMember("center") && menuObj["center"].IsObject())
			{
				const auto& centerObj = menuObj["center"];
				if (centerObj.HasMember("left") && centerObj["left"].IsObject())
				{
					menu.center_split = true;
					menu.center_left.is_center = true;
					ParseMenuEntry(centerObj["left"], menu.center_left, menuName, "center_left");
				}
				if (centerObj.HasMember("right") && centerObj["right"].IsObject())
				{
					menu.center_split = true;
					menu.center_right.is_center = true;
					ParseMenuEntry(centerObj["right"], menu.center_right, menuName, "center_right");
				}

				if (!menu.center_split)
				{
					menu.center.is_center = true;
					ParseMenuEntry(centerObj, menu.center, menuName, "center");
				}
			}

			if (menuObj.HasMember("items") && menuObj["items"].IsArray())
			{
				const auto& itemsArr = menuObj["items"];
				for (rapidjson::SizeType i = 0; i < itemsArr.Size(); ++i)
				{
					if (!itemsArr[i].IsObject()) continue;
					const auto& itemObj = itemsArr[i];
					RadialMenuEntry item;
					item.is_center = false;
					ParseMenuEntry(itemObj, item, menuName, "item");
					menu.items.push_back(item);
				}
			}			

			g_Menus[menuName] = menu;
		}
	}
	DebugLog("[RadialMenu] Configuration loaded successfully. Loaded %d menus.\n", (int)g_Menus.size());
}

// Returns items for the current page.
// Pagination is automatic: if the menu has more than 8 items, they are split
// across pages, never more than 8 per page, but balanced so no page ends up
// with a single leftover item (e.g. 9 items -> 5+4, not 8+1).
// PREV/NEXT are NOT injected here — they live in the center zone.
std::vector<RadialMenuEntry> GetActivePageItems(const RadialMenu& menu, int& outNumPages, int& outCurrentPage)
{
	int M = (int)menu.items.size();
	const int PAGE_SIZE = 8;

	if (M <= PAGE_SIZE)
	{
		outNumPages = 1;
		outCurrentPage = 0;
		return menu.items;
	}

	int num_pages = (M + PAGE_SIZE - 1) / PAGE_SIZE;
	int base = M / num_pages;
	int extra = M % num_pages; // first `extra` pages get one extra item

	if (g_CurrentMenuPage < 0) g_CurrentMenuPage = 0;
	if (g_CurrentMenuPage >= num_pages) g_CurrentMenuPage = num_pages - 1;

	outNumPages = num_pages;
	outCurrentPage = g_CurrentMenuPage;

	int start_idx = 0;
	for (int p = 0; p < g_CurrentMenuPage; p++)
		start_idx += base + (p < extra ? 1 : 0);

	int this_page_size = base + (g_CurrentMenuPage < extra ? 1 : 0);
	int end_idx = start_idx + this_page_size;

	return std::vector<RadialMenuEntry>(menu.items.begin() + start_idx, menu.items.begin() + end_idx);
}

bool IsCenterEmpty(const RadialMenuEntry& center)
{
	return (center.label.empty() || center.label == "BACK") && center.command.empty() && center.submenu.empty();
}