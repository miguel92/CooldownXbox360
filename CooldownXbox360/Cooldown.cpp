#include "stdafx.h"
#include "Config.h"
#include "Cooldown.h"
#include "Dialog.h"
#include "Lang.h"
#include "Log.h"
#include "Notify.h"
#include "Smc.h"

static const DWORD kLoopStepMs          = 1000;
static const DWORD kCancelPollMs        = 100;
static const DWORD kFanRefreshMs        = 10000;  // re-send the override in case something resets it
static const DWORD kFinalMessageDelayMs = 3000;   // let the last message be read
static const int   kTextChars           = 512;

static volatile LONG g_requested = 0;
static volatile LONG g_requestUser = 0;
static volatile LONG g_active    = 0;

void Cooldown_Request(DWORD userIndex)
{
    if (g_active)
    {
        Notify_Show(Lang_Get(STR_ALREADY_RUNNING));
        return;
    }
    InterlockedExchange(&g_requestUser, (LONG)userIndex);
    InterlockedExchange(&g_requested, 1);
}

BOOL Cooldown_ConsumeRequest(DWORD* userIndex)
{
    if (InterlockedExchange(&g_requested, 0) == 0)
        return FALSE;
    *userIndex = (DWORD)g_requestUser;
    return TRUE;
}

BOOL Cooldown_IsActive()
{
    return g_active != 0;
}

// Sleeps for ms; returns TRUE as soon as the user cancels the dialog.
static BOOL WaitOrCancel(DWORD ms)
{
    const DWORD start = GetTickCount();
    for (;;)
    {
        if (Dialog_WasCancelled())
            return TRUE;
        const DWORD elapsed = GetTickCount() - start;
        if (elapsed >= ms)
            return FALSE;
        Sleep(min(kCancelPollMs, ms - elapsed));
    }
}

static void FormatProgress(WCHAR* text, const CooldownConfig* config, BOOL haveTemps,
                           const SmcTemperatures* temps, int secondsLeft)
{
    if (haveTemps)
        _snwprintf_s(text, kTextChars, _TRUNCATE, Lang_Get(STR_DIALOG_BODY), temps->cpu, temps->gpu,
                     config->targetTempC, config->fanSpeedPercent, secondsLeft);
    else
        _snwprintf_s(text, kTextChars, _TRUNCATE, Lang_Get(STR_DIALOG_BODY_NO_TEMP),
                     config->fanSpeedPercent, secondsLeft);
}

static void Cancel()
{
    Log_Write("Cooldown cancelled by the user");
    Smc_RestoreAutoFans();
    Notify_Show(Lang_Get(STR_CANCELLED));
    InterlockedExchange(&g_active, 0);
}

void Cooldown_Run(const CooldownConfig* config, DWORD userIndex)
{
    InterlockedExchange(&g_active, 1);

    const DWORD timeoutMs  = (DWORD)config->timeoutSeconds * 1000;
    const DWORD notifyMs   = (DWORD)config->notifyIntervalSeconds * 1000;
    const float targetTemp = (float)config->targetTempC;

    Log_Write("Cooldown started: target %d C, fans %d%%, timeout %d s",
              config->targetTempC, config->fanSpeedPercent, config->timeoutSeconds);

    Smc_SetFanSpeed(config->fanSpeedPercent);

    WCHAR text[kTextChars];
    SmcTemperatures temps;
    BOOL haveTemps = Smc_GetTemperatures(&temps);
    FormatProgress(text, config, haveTemps, &temps, config->timeoutSeconds);

    const BOOL dialog = Dialog_Open(userIndex, Lang_Get(STR_DIALOG_TITLE), text, Lang_Get(STR_DIALOG_CANCEL));
    if (!dialog)
        Notify_Format(Lang_Get(STR_STARTED), config->fanSpeedPercent);

    // The countdown starts once the dialog is up (opening may wait for the guide to close).
    const DWORD start = GetTickCount();
    DWORD lastNotify  = start;
    DWORD lastFanSet  = start;
    StringId finalMessage = STR_TIMEOUT;

    for (;;)
    {
        if (WaitOrCancel(kLoopStepMs))
        {
            Cancel();
            return;
        }

        const DWORD now     = GetTickCount();
        const DWORD elapsed = now - start;

        haveTemps = Smc_GetTemperatures(&temps);

        if (haveTemps && temps.cpu <= targetTemp && temps.gpu <= targetTemp)
        {
            Log_Write("Target reached: CPU %.1f C, GPU %.1f C after %u ms", temps.cpu, temps.gpu, elapsed);
            finalMessage = STR_TARGET_REACHED;
            break;
        }
        if (elapsed >= timeoutMs)
        {
            if (haveTemps)
                Log_Write("Timeout: CPU %.1f C, GPU %.1f C", temps.cpu, temps.gpu);
            finalMessage = STR_TIMEOUT;
            break;
        }

        const int secondsLeft = (int)((timeoutMs - elapsed + 999) / 1000);
        FormatProgress(text, config, haveTemps, &temps, secondsLeft);
        Dialog_SetText(text);

        // Without in-place updates the dialog shows the first values: report
        // progress with notifications as well.
        if (!Dialog_IsLive() && now - lastNotify >= notifyMs)
        {
            if (haveTemps)
                Notify_Format(Lang_Get(STR_PROGRESS), temps.cpu, temps.gpu, secondsLeft);
            else
                Notify_Format(Lang_Get(STR_PROGRESS_NO_TEMP), secondsLeft);
            lastNotify = now;
        }

        if (now - lastFanSet >= kFanRefreshMs)
        {
            Smc_SetFanSpeed(config->fanSpeedPercent);
            lastFanSet = now;
        }
    }

    if (Dialog_IsLive())
        Dialog_SetText(Lang_Get(finalMessage));
    else
        Notify_Show(Lang_Get(finalMessage));

    if (WaitOrCancel(kFinalMessageDelayMs))
    {
        Cancel();
        return;
    }

    Log_Write("Powering off");
    Dialog_Close();
    Smc_PowerOff();
}
