#include "stdafx.h"
#include "Hooking.h"
#include "Notify.h"
#include "Log.h"

// xam.xex ordinal 0x290 (XNotifyQueueUI).
static const DWORD kOrdinalXNotifyQueueUI = 0x290;

// Generic notification with the default icon.
static const DWORD     kNotifyType     = 14;
static const ULONGLONG kNotifyPriority = 2;

typedef VOID (*PFN_XNotifyQueueUI)(DWORD dwType, DWORD dwUserIndex, ULONGLONG qwAreas,
                                   PWCHAR wszText, PVOID pvContext);

static PFN_XNotifyQueueUI g_pfnNotify = NULL;

void Notify_Init()
{
    g_pfnNotify = (PFN_XNotifyQueueUI)ResolveFunction("xam.xex", kOrdinalXNotifyQueueUI);
    if (g_pfnNotify == NULL)
        Log_Write("XNotifyQueueUI not found, notifications disabled");
}

BOOL Notify_IsAvailable()
{
    return g_pfnNotify != NULL;
}

void Notify_Show(LPCWSTR text)
{
    char ascii[256];
    wcstombs_s(NULL, ascii, sizeof(ascii), text, _TRUNCATE);
    Log_Write("Notify: %s", ascii);

    if (g_pfnNotify != NULL)
        g_pfnNotify(kNotifyType, 0, kNotifyPriority, (PWCHAR)text, NULL);
}

void Notify_Format(LPCWSTR format, ...)
{
    WCHAR text[256];
    va_list args;
    va_start(args, format);
    _vsnwprintf_s(text, _countof(text), _TRUNCATE, format, args);
    va_end(args);
    Notify_Show(text);
}
