#include "stdafx.h"
#include "Dialog.h"
#include "Hooking.h"
#include "HudHook.h"
#include "Log.h"

// XamShowMessageBoxUI: same signature as XShowMessageBoxUI.
static const DWORD kOrdXamShowMessageBoxUI = 0x2CA;
typedef DWORD (*PFN_XamShowMessageBoxUI)(DWORD dwUserIndex, LPCWSTR wszTitle, LPCWSTR wszText,
                                         DWORD cButtons, LPCWSTR* pwszButtons, DWORD dwFocusButton,
                                         DWORD dwFlags, PMESSAGEBOX_RESULT pResult, PXOVERLAPPED pOverlapped);

static const DWORD kOpenRetryMs    = 250;
static const DWORD kOpenTimeoutMs  = 8000;
static const DWORD kAnyUser        = 0xFF; // XUSER_INDEX_ANY

static XOVERLAPPED        g_overlapped;
static MESSAGEBOX_RESULT  g_result;
static LPCWSTR            g_buttons[1];
static BOOL               g_open;

BOOL Dialog_Open(DWORD userIndex, LPCWSTR title, LPCWSTR text, LPCWSTR cancelButton)
{
    PFN_XamShowMessageBoxUI show = (PFN_XamShowMessageBoxUI)ResolveFunction("xam.xex", kOrdXamShowMessageBoxUI);
    if (show == NULL)
    {
        Log_BootTrace("XamShowMessageBoxUI not found");
        return FALSE;
    }

    g_buttons[0] = cancelButton;
    HudHook_DialogBegin(text);

    const DWORD start = GetTickCount();
    DWORD attempt = 0;
    for (;;)
    {
        ZeroMemory(&g_overlapped, sizeof(g_overlapped));
        ZeroMemory(&g_result, sizeof(g_result));

        // Alternate between the pad that asked and "any user".
        const DWORD user = (attempt & 1) ? kAnyUser : userIndex;
        const DWORD rc = show(user, title, text, 1, g_buttons, 0, XMB_WARNINGICON, &g_result, &g_overlapped);
        attempt++;

        if (rc == ERROR_IO_PENDING || rc == ERROR_SUCCESS)
        {
            Log_BootTrace("Dialog shown (user 0x%X, attempt %u)", user, attempt);
            g_open = TRUE;
            return TRUE;
        }
        if (GetTickCount() - start >= kOpenTimeoutMs)
        {
            Log_BootTrace("Dialog could not be shown, last error %u", rc);
            HudHook_DialogEnd();
            return FALSE;
        }
        Sleep(kOpenRetryMs);
    }
}

BOOL Dialog_WasCancelled()
{
    if (!g_open || !XHasOverlappedIoCompleted(&g_overlapped))
        return FALSE;

    DWORD result = 0;
    const DWORD rc = XGetOverlappedResult(&g_overlapped, &result, FALSE);
    Log_BootTrace("Dialog closed by the user (result %u, button %d)", rc, (int)g_result.dwButtonPressed);
    g_open = FALSE;
    HudHook_DialogEnd();
    return TRUE;
}

BOOL Dialog_IsLive()
{
    return g_open && HudHook_DialogIsBound();
}

void Dialog_SetText(LPCWSTR text)
{
    if (g_open)
        HudHook_DialogSetText(text);
}

void Dialog_Close()
{
    if (!g_open)
        return;
    HudHook_DialogEnd();
    if (!XHasOverlappedIoCompleted(&g_overlapped))
        XCancelOverlapped(&g_overlapped);
    g_open = FALSE;
}
