// CooldownXbox360.cpp : DashLaunch plugin entry point.
//
// Adds "Cool down and power off" to the guide: forces both fans, waits until
// CPU and GPU reach the target temperature (or a timeout) and powers off.

#include "stdafx.h"
#include "Config.h"
#include "Cooldown.h"
#include "HudHook.h"
#include "Kernel.h"
#include "Lang.h"
#include "Log.h"
#include "Notify.h"

static const DWORD kPollIntervalMs  = 100;
static const DWORD kComboHoldMs     = 2000;
static const WORD  kComboButtons    = XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER | XINPUT_GAMEPAD_BACK;
static const DWORD kPluginProcessor = 4;
static const DWORD kLoadedNotifyDelayMs = 20000;

static volatile BOOL  g_running = TRUE;
static HANDLE         g_hThread = NULL;
static CooldownConfig g_config;

// Returns TRUE once when LB + RB + BACK have been held on any pad for kComboHoldMs.
static BOOL PollCombo(DWORD* comboUser)
{
    static DWORD heldSince = 0;
    static BOOL  fired     = FALSE;

    BOOL held = FALSE;
    for (DWORD user = 0; user < XUSER_MAX_COUNT && !held; user++)
    {
        XINPUT_STATE state;
        if (XInputGetState(user, &state) == ERROR_SUCCESS)
        {
            held = (state.Gamepad.wButtons & kComboButtons) == kComboButtons;
            if (held)
                *comboUser = user;
        }
    }

    if (!held)
    {
        heldSince = 0;
        fired = FALSE;
        return FALSE;
    }

    const DWORD now = GetTickCount();
    if (heldSince == 0)
        heldSince = now;
    if (!fired && now - heldSince >= kComboHoldMs)
    {
        fired = TRUE; // re-arms only after the buttons are released
        return TRUE;
    }
    return FALSE;
}

static void TraceModuleInfo()
{
    HANDLE hSelf = NULL;
    if (NT_SUCCESS(XexGetModuleHandle("CooldownXbox360.xex", &hSelf)) && hSelf != NULL)
    {
        PLDR_DATA_TABLE_ENTRY entry = (PLDR_DATA_TABLE_ENTRY)hSelf;
        char path[128] = "?";
        if (entry->FullDllName.Buffer != NULL && entry->FullDllName.Length > 0)
        {
            WCHAR wide[128];
            const int chars = min((int)(entry->FullDllName.Length / sizeof(WCHAR)), 127);
            memcpy(wide, entry->FullDllName.Buffer, chars * sizeof(WCHAR));
            wide[chars] = L'\0';
            wcstombs_s(NULL, path, sizeof(path), wide, _TRUNCATE);
        }
        Log_BootTrace("Module: loaded at 0x%08X, size 0x%X, from %s", (DWORD)entry->ImageBase,
                      entry->SizeOfNtImage, path);
    }
    else
    {
        Log_BootTrace("Module: XexGetModuleHandle(CooldownXbox360.xex) failed");
    }

    HANDLE hHud = NULL;
    BOOL hudLoaded = NT_SUCCESS(XexGetModuleHandle("hud.xex", &hHud)) && hHud != NULL;
    Log_BootTrace("hud.xex loaded at startup: %s", hudLoaded ? "yes" : "no");
}

static void TraceFirstInputPoll()
{
    for (DWORD user = 0; user < XUSER_MAX_COUNT; user++)
    {
        XINPUT_STATE state;
        DWORD result = XInputGetState(user, &state);
        Log_BootTrace("XInputGetState(%u) = %u, buttons 0x%04X", user, result,
                      result == ERROR_SUCCESS ? state.Gamepad.wButtons : 0);
    }
}

static DWORD WINAPI PluginThread(LPVOID)
{
    Config_MountDrives();
    Log_BootTrace("Plugin thread started");
    TraceModuleInfo();

    Lang_Init();
    Notify_Init();
    Log_BootTrace("Language %u, XNotifyQueueUI %s", XGetLanguage(), Notify_IsAvailable() ? "found" : "NOT found");

    Config_Load(&g_config);
    Log_SetFile(g_config.logPath, g_config.logEnabled);
    Log_Write("Started (storage: %s)", g_config.drive[0] ? g_config.drive : "none");
    Log_BootTrace("Storage: %s, log file %s", g_config.drive[0] ? g_config.drive : "none",
                  g_config.logEnabled ? g_config.logPath : "disabled");

    BOOL hudReady = HudHook_Init(&g_config);
    Log_BootTrace("XUI exports in xam.xex: %s", hudReady ? "resolved" : "NOT resolved");

    const DWORD loopStart = GetTickCount();
    BOOL loadedNotified = FALSE;
    Log_BootTrace("Main loop running");

    while (g_running)
    {
        // Notifications queued during boot are lost: announce once the dashboard is up.
        if (!loadedNotified && GetTickCount() - loopStart >= kLoadedNotifyDelayMs)
        {
            Notify_Show(Lang_Get(STR_LOADED));
            TraceFirstInputPoll();
            Log_BootTrace("Loaded notification sent");
            loadedNotified = TRUE;
        }

        HudHook_Poll();

        DWORD comboUser = 0;
        if (g_config.comboEnabled && !Cooldown_IsActive() && PollCombo(&comboUser))
        {
            Log_Write("Button combo detected");
            Log_BootTrace("Button combo detected");
            Cooldown_Request(comboUser);
        }

        DWORD requestUser = 0;
        if (Cooldown_ConsumeRequest(&requestUser))
            Cooldown_Run(&g_config, requestUser); // powers off, or returns if cancelled

        Sleep(kPollIntervalMs);
    }
    return 0;
}

static BOOL StartPluginThread()
{
    DWORD threadId = 0;
    ExCreateThread(&g_hThread, 0, &threadId, (PVOID)XapiThreadStartup, PluginThread, NULL,
                   EX_CREATE_FLAG_SYSTEM | CREATE_SUSPENDED);
    if (g_hThread == NULL)
        return FALSE;

    XSetThreadProcessor(g_hThread, kPluginProcessor);
    ResumeThread(g_hThread);
    return TRUE;
}

BOOL APIENTRY DllMain(HANDLE hInstDLL, DWORD dwReason, LPVOID lpReserved)
{
    switch (dwReason)
    {
    case DLL_PROCESS_ATTACH:
        Log_Init();
        return StartPluginThread();

    case DLL_PROCESS_DETACH:
        // hud.xex must never keep pointers into an unloaded plugin.
        g_running = FALSE;
        HudHook_Shutdown();
        if (g_hThread != NULL)
        {
            WaitForSingleObject(g_hThread, kPollIntervalMs * 5);
            CloseHandle(g_hThread);
            g_hThread = NULL;
        }
        break;
    }
    return TRUE;
}
