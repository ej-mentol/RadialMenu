#pragma once

#include <metahook.h>
#include "../IMGUIExtension/IImGuiExtension.h"

extern cl_exportfuncs_t gExportfuncs;
extern cl_enginefunc_t gEngfuncs;
extern metahook_api_t* g_pMetaHookAPI;
extern mh_interface_t* g_pInterface;
extern mh_enginesave_t* g_pMetaSave;

extern IFileSystem* g_pFileSystem;
extern IFileSystem_HL25* g_pFileSystem_HL25;
extern IImGuiExtension* g_pImGuiExtension;

extern int glwidth, glheight;
extern bool g_bRadialMenuVisible;

void ToggleRadialMenu(bool active);
void HUD_Init(void);
