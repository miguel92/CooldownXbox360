#include "stdafx.h"
#include <math.h>
#include "Config.h"
#include "Cooldown.h"
#include "Hooking.h"
#include "HudHook.h"
#include "Lang.h"
#include "Log.h"

// Same definition as xuibase.h; the XUI headers are not included because the
// plugin must call XAM's XUI (the one the guide uses), not a static xui.lib.
struct _XUIOBJ;
typedef struct _XUIOBJ* HXUIOBJ;

// xam.xex export ordinals (verified against the XAM export table).
enum XamXuiOrdinal
{
    ORD_XuiElementGetFirstChild = 0x32B,
    ORD_XuiElementGetId         = 0x32E,
    ORD_XuiElementGetNext       = 0x330,
    ORD_XuiElementGetParent     = 0x331,
    ORD_XuiGetClass             = 0x33D,
    ORD_XuiGetObjectClass       = 0x33E,
    ORD_XuiControlGetVisual     = 0x395,
    ORD_XuiControlGetNavigation = 0x396,
    ORD_XuiElementGetPosition   = 0x3DF,
    ORD_XuiElementSetPosition   = 0x3B1,
    ORD_XuiElementGetUserFocus  = 0x332,
    ORD_XuiProcessInput         = 0x349,
    ORD_XuiSceneCreate          = 0x357,
    ORD_XuiSendMessage          = 0x35F,
    ORD_XuiTextElementSetText   = 0x363,
    ORD_XuiTimersRun            = 0x365,
    ORD_XuiHandleIsValid        = 0x368,
};

typedef HRESULT (*PFN_XuiSceneCreate)(LPCWSTR szBasePath, LPCWSTR szScenePath, void* pvInitData, HXUIOBJ* phScene);
typedef HRESULT (*PFN_XuiProcessInput)(XINPUT_KEYSTROKE* pKeystroke);
typedef HRESULT (*PFN_XuiTextElementSetText)(HXUIOBJ hObj, LPCWSTR szText);
typedef HRESULT (*PFN_XuiElementGetFirstChild)(HXUIOBJ hObj, HXUIOBJ* phChild);
typedef HRESULT (*PFN_XuiElementGetNext)(HXUIOBJ hObj, HXUIOBJ* phNext);
typedef HRESULT (*PFN_XuiElementGetParent)(HXUIOBJ hObj, HXUIOBJ* phParent);
typedef HRESULT (*PFN_XuiElementGetId)(HXUIOBJ hObj, LPCWSTR* pszId);
typedef HXUIOBJ (*PFN_XuiElementGetUserFocus)(BYTE UserIndex);

// Layouts from xuibase.h / xuimessage.h.
struct XuiMessageHeader
{
    DWORD  cbSize;
    DWORD  dwMessage;
    BOOL   bHandled;
    size_t cbData;
    void*  pvData;
};

struct XuiSourceTextData
{
    int     iItem;
    int     iData;
    BOOL    bItemData;
    LPCWSTR szText;
    float   fPointSizeOverride;
    BOOL    bDisplay;
    float   fVScroll;
    DWORD   dwStyleFlags;
    int     nTextFormatInfo;
    void*   pTextFormatInfo;
};

static const DWORD kXmGetSourceText = 2015; // XM_GET_SOURCE_TEXT: a control asks for its caption
static const DWORD kXmSetSourceText = 2016; // XM_SET_SOURCE_TEXT
static const DWORD kXmPress         = 2021; // XM_PRESS: the control is being pressed
static const DWORD kXmGetBounds     = 6;    // XM_GET_BOUNDS
static const DWORD kXmGetShowState  = 17;   // XM_GET_SHOWSTATE
static const DWORD kXmSetShowState  = 18;   // XM_SET_SHOWSTATE

// Layout diagnostics (xuibase.h / xuielement.h).
struct XuiClassInfo
{
    DWORD   cbSize;
    LPCWSTR szClassName;
    LPCWSTR szBaseClassName;
    LPCWSTR szClassDetails;
    void*   reserved[8];    // further fields not used; room in case the struct is larger
};
struct XuiVector3 { float x, y, z; };
typedef void*   HXUICLASS;
typedef HXUICLASS (*PFN_XuiGetObjectClass)(HXUIOBJ hObj);
typedef HRESULT   (*PFN_XuiGetClass)(HXUICLASS hClass, XuiClassInfo* pClass);
typedef HRESULT   (*PFN_XuiControlGetVisual)(HXUIOBJ hObj, HXUIOBJ* phVisual);
typedef HXUIOBJ   (*PFN_XuiControlGetNavigation)(HXUIOBJ hObj, int eDirection, BOOL bSkipNotEnabled, BOOL bSkipNotShown);
typedef HRESULT   (*PFN_XuiElementGetPosition)(HXUIOBJ hObj, XuiVector3* pvPos);
typedef HRESULT   (*PFN_XuiElementSetPosition)(HXUIOBJ hObj, const XuiVector3* pvPos);
static const int kNavUp = 0, kNavDown = 1;  // XUI_CONTROL_NAVIGATE_UP / _DOWN
typedef HRESULT (*PFN_XuiSendMessage)(HXUIOBJ hObj, XuiMessageHeader* pMessage);
typedef HRESULT (*PFN_XuiTimersRun)();
typedef BOOL    (*PFN_XuiHandleIsValid)(HXUIOBJ hObj);

static const char*  const kXamModule    = "xam.xex";
static const WCHAR* const kLabelId      = L"text_Label";   // caption inside the guide button visual
static const int kMaxTreeDepth          = 24;
static const int kMaxEntries            = 8;               // copies of the button within one scene
static const int kMaxSceneTraces        = 40;
static const int kMaxInputTraces        = 20;

// Detoured XAM functions; call the originals through the trampolines.
static Detour g_detourSceneCreate;
static Detour g_detourProcessInput;
static Detour g_detourSetText;
static Detour g_detourSendMessage;
static Detour g_detourTimersRun;
#define Original_XuiSceneCreate        ((PFN_XuiSceneCreate)g_detourSceneCreate.original)
#define Original_XuiProcessInput       ((PFN_XuiProcessInput)g_detourProcessInput.original)
#define Original_XuiTextElementSetText ((PFN_XuiTextElementSetText)g_detourSetText.original)
#define Original_XuiSendMessage        ((PFN_XuiSendMessage)g_detourSendMessage.original)
#define Original_XuiTimersRun          ((PFN_XuiTimersRun)g_detourTimersRun.original)

static PFN_XuiElementGetFirstChild g_XuiElementGetFirstChild;
static PFN_XuiElementGetNext       g_XuiElementGetNext;
static PFN_XuiElementGetParent     g_XuiElementGetParent;
static PFN_XuiElementGetId         g_XuiElementGetId;
static PFN_XuiElementGetUserFocus  g_XuiElementGetUserFocus;
static PFN_XuiHandleIsValid        g_XuiHandleIsValid;
static PFN_XuiGetObjectClass       g_XuiGetObjectClass;
static PFN_XuiGetClass             g_XuiGetClass;
static PFN_XuiControlGetVisual     g_XuiControlGetVisual;
static PFN_XuiControlGetNavigation g_XuiControlGetNavigation;
static PFN_XuiElementGetPosition   g_XuiElementGetPosition;
static PFN_XuiElementSetPosition   g_XuiElementSetPosition;

static const CooldownConfig* g_config;
static BOOL             g_ready;
static volatile LONG    g_closeGuidePending; // send B from the input path, outside message dispatch
static LONG             g_sceneTraces;
static LONG             g_inputTraces;
static LONG             g_textTraces;
static const int        kMaxTextTraces = 5;

// ---------------------------------------------------------------------------
// Element tree helpers

static BOOL IdEquals(HXUIOBJ hObj, LPCWSTR id)
{
    LPCWSTR elementId = NULL;
    return SUCCEEDED(g_XuiElementGetId(hObj, &elementId)) && elementId != NULL && wcscmp(elementId, id) == 0;
}

static void ElementIdToAscii(HXUIOBJ hObj, char* out, size_t size)
{
    LPCWSTR id = NULL;
    strcpy_s(out, size, "(no id)");
    if (hObj == NULL)
        strcpy_s(out, size, "(none)");
    else if (SUCCEEDED(g_XuiElementGetId(hObj, &id)) && id != NULL && id[0] != L'\0')
        wcstombs_s(NULL, out, size, id, _TRUNCATE);
}

// Collects every descendant with the given id (depth-first).
static int FindElementsById(HXUIOBJ hParent, LPCWSTR id, HXUIOBJ* found, int maxFound, int count, int depth)
{
    if (depth > kMaxTreeDepth)
        return count;

    HXUIOBJ hChild = NULL;
    g_XuiElementGetFirstChild(hParent, &hChild);
    while (hChild != NULL && count < maxFound)
    {
        if (IdEquals(hChild, id))
            found[count++] = hChild;
        else
            count = FindElementsById(hChild, id, found, maxFound, count, depth + 1);

        if (FAILED(g_XuiElementGetNext(hChild, &hChild)))
            break;
    }
    return count;
}

static HXUIOBJ FindElementById(HXUIOBJ hParent, LPCWSTR id)
{
    HXUIOBJ found = NULL;
    FindElementsById(hParent, id, &found, 1, 0, 0);
    return found;
}

static void DumpTree(HXUIOBJ hParent, int depth)
{
    if (depth > kMaxTreeDepth)
        return;

    HXUIOBJ hChild = NULL;
    g_XuiElementGetFirstChild(hParent, &hChild);
    while (hChild != NULL)
    {
        char id[96];
        ElementIdToAscii(hChild, id, sizeof(id));
        Log_Write("%*s%s", depth * 2, "", id);

        DumpTree(hChild, depth + 1);
        if (FAILED(g_XuiElementGetNext(hChild, &hChild)))
            break;
    }
}

// ---------------------------------------------------------------------------
// Entry recognition. No XUI handles are stored: the guide destroys and
// recreates its scenes (e.g. when Aurora starts), and touching a handle of a
// destroyed element can crash. Everything is checked on live elements by id.

static const int kMaxCaptionDepth = 4; // text_Label -> visual -> button

static BOOL IsEntryButton(HXUIOBJ hObj)
{
    return hObj != NULL && IdEquals(hObj, g_config->guideButtonId);
}

// TRUE for our button or the caption element inside its visual.
static BOOL IsEntryElement(HXUIOBJ hObj)
{
    if (hObj == NULL)
        return FALSE;
    if (IsEntryButton(hObj))
        return TRUE;
    if (!IdEquals(hObj, kLabelId))
        return FALSE;

    HXUIOBJ hParent = hObj;
    for (int depth = 0; depth < kMaxCaptionDepth; depth++)
    {
        if (FAILED(g_XuiElementGetParent(hParent, &hParent)) || hParent == NULL)
            return FALSE;
        if (IsEntryButton(hParent))
            return TRUE;
    }
    return FALSE;
}
static void ApplyLabel(HXUIOBJ hButton, HXUIOBJ hLabel)
{
    LPCWSTR text = Lang_Get(STR_MENU_ENTRY);
    Original_XuiTextElementSetText(hButton, text);
    if (hLabel != NULL)
        Original_XuiTextElementSetText(hLabel, text);
}

static void SendKey(WORD virtualKey, BYTE userIndex)
{
    XINPUT_KEYSTROKE key;
    ZeroMemory(&key, sizeof(key));
    key.VirtualKey = virtualKey;
    key.UserIndex  = userIndex;

    key.Flags = XINPUT_KEYSTROKE_KEYDOWN;
    Original_XuiProcessInput(&key);
    key.Flags = XINPUT_KEYSTROKE_KEYUP;
    Original_XuiProcessInput(&key);
}

// ---------------------------------------------------------------------------
// Layout diagnostics (DumpGuideLayout=1): position, size, visibility and
// navigation of the buttons next to GuideButtonId, to plan adding an entry.

static const int kMaxLayoutDumps = 8;
static LONG      g_layoutDumps;
static HXUIOBJ   g_lastLayoutParent; // compared by value only, never dereferenced

static BOOL QueryMessage(HXUIOBJ hObj, DWORD message, void* data, size_t size)
{
    XuiMessageHeader msg;
    ZeroMemory(&msg, sizeof(msg));
    ZeroMemory(data, size);
    msg.cbSize    = sizeof(msg);
    msg.dwMessage = message;
    msg.cbData    = size;
    msg.pvData    = data;
    return SUCCEEDED(Original_XuiSendMessage(hObj, &msg)) && msg.bHandled;
}

static void ClassToAscii(HXUIOBJ hObj, char* out, size_t size)
{
    strcpy_s(out, size, "?");
    if (hObj == NULL || g_XuiGetObjectClass == NULL || g_XuiGetClass == NULL)
        return;
    HXUICLASS hClass = g_XuiGetObjectClass(hObj);
    XuiClassInfo info;
    ZeroMemory(&info, sizeof(info));
    info.cbSize = sizeof(info);
    if (hClass != NULL && SUCCEEDED(g_XuiGetClass(hClass, &info)) && info.szClassName != NULL)
        wcstombs_s(NULL, out, size, info.szClassName, _TRUNCATE);
}

static void DescribeElement(HXUIOBJ hObj, int depth)
{
    char id[64], cls[64], up[64], down[64], visualId[64], visualCls[64];
    ElementIdToAscii(hObj, id, sizeof(id));
    ClassToAscii(hObj, cls, sizeof(cls));

    BOOL shown = FALSE;
    const BOOL haveShown = QueryMessage(hObj, kXmGetShowState, &shown, sizeof(shown));

    float bounds[2] = { 0.0f, 0.0f };
    QueryMessage(hObj, kXmGetBounds, bounds, sizeof(bounds));

    XuiVector3 pos = { 0.0f, 0.0f, 0.0f };
    if (g_XuiElementGetPosition != NULL)
        g_XuiElementGetPosition(hObj, &pos);

    strcpy_s(up, sizeof(up), "-");
    strcpy_s(down, sizeof(down), "-");
    const BOOL isButton = depth >= 2; // navigation and visual are control-only queries
    if (isButton && g_XuiControlGetNavigation != NULL)
    {
        ElementIdToAscii(g_XuiControlGetNavigation(hObj, kNavUp, FALSE, FALSE), up, sizeof(up));
        ElementIdToAscii(g_XuiControlGetNavigation(hObj, kNavDown, FALSE, FALSE), down, sizeof(down));
    }

    strcpy_s(visualId, sizeof(visualId), "-");
    strcpy_s(visualCls, sizeof(visualCls), "-");
    HXUIOBJ hVisual = NULL;
    if (isButton && g_XuiControlGetVisual != NULL && SUCCEEDED(g_XuiControlGetVisual(hObj, &hVisual)) && hVisual != NULL)
    {
        ElementIdToAscii(hVisual, visualId, sizeof(visualId));
        ClassToAscii(hVisual, visualCls, sizeof(visualCls));
    }

    Log_Write("%*s%s [%s] shown=%s pos=(%.1f, %.1f, %.1f) size=%.1fx%.1f nav up=%s down=%s visual=%s [%s]",
              depth * 2, "", id, cls, haveShown ? (shown ? "1" : "0") : "?", pos.x, pos.y, pos.z,
              bounds[0], bounds[1], up, down, visualId, visualCls);
}

static void DumpLayout(HXUIOBJ hParent, PCSTR reason)
{
    if (hParent == NULL || InterlockedIncrement(&g_layoutDumps) > kMaxLayoutDumps)
        return;

    Log_Write("Guide layout (%s):", reason);
    HXUIOBJ hGrandParent = NULL;
    if (SUCCEEDED(g_XuiElementGetParent(hParent, &hGrandParent)) && hGrandParent != NULL)
        DescribeElement(hGrandParent, 0);
    DescribeElement(hParent, 1);

    HXUIOBJ hChild = NULL;
    g_XuiElementGetFirstChild(hParent, &hChild);
    for (int i = 0; hChild != NULL && i < 32; i++)
    {
        DescribeElement(hChild, 2);
        if (FAILED(g_XuiElementGetNext(hChild, &hChild)))
            break;
    }
    g_lastLayoutParent = hParent;
}

// Dumps the button column the focused element belongs to, if it holds our entry.
static void DumpFocusedLayout(BYTE userIndex)
{
    HXUIOBJ hFocus = g_XuiElementGetUserFocus(userIndex);
    HXUIOBJ hParent = NULL;
    if (hFocus == NULL || FAILED(g_XuiElementGetParent(hFocus, &hParent)) || hParent == NULL)
        return;
    if (hParent == g_lastLayoutParent || FindElementById(hParent, g_config->guideButtonId) == NULL)
        return;
    DumpLayout(hParent, "focus in the column, guide on screen");
}

// ---------------------------------------------------------------------------
// Entry placement. Only for a spare entry: a button the guide keeps hidden (the
// default, btnXamShutdown). A visible button (e.g. btnFamilySettings) is left
// where it is. A spare entry is shown and kept right below the lowest visible
// button of its column: XAM compacts the column after creating it (e.g. it
// hides the Kinect button and moves "Turn off console" up), so the placement
// is re-checked from the UI frame hook. Columns are remembered by handle and
// every use is checked with XuiHandleIsValid, on the UI thread only.

static const float kDefaultRowPitch  = 28.0f;
static const DWORD kPlacementCheckMs = 100;
static const int   kMaxColumns       = 4;
static const int   kMaxPlacementTraces = 12;

static HXUIOBJ g_entryColumns[kMaxColumns];
static DWORD   g_lastPlacementCheck;
static LONG    g_placementTraces;

static BOOL IsElementShown(HXUIOBJ hObj)
{
    BOOL shown = FALSE;
    return QueryMessage(hObj, kXmGetShowState, &shown, sizeof(shown)) && shown;
}

static void ShowElement(HXUIOBJ hObj)
{
    XuiMessageHeader msg;
    BOOL show = TRUE;
    ZeroMemory(&msg, sizeof(msg));
    msg.cbSize    = sizeof(msg);
    msg.dwMessage = kXmSetShowState;
    msg.cbData    = sizeof(show);
    msg.pvData    = &show;
    Original_XuiSendMessage(hObj, &msg);
}

// Shows the entry and moves it one row below the lowest visible sibling.
static void PlaceEntry(HXUIOBJ hColumn, HXUIOBJ hEntry, PCSTR when)
{
    if (g_XuiElementGetPosition == NULL || g_XuiElementSetPosition == NULL)
        return;

    if (!IsElementShown(hEntry))
        ShowElement(hEntry);

    // Lowest visible sibling, and the row pitch (smallest gap between rows).
    float ys[32];
    int   count = 0;
    XuiVector3 lowest = { 0.0f, -1.0f, 0.0f };
    HXUIOBJ hChild = NULL;
    g_XuiElementGetFirstChild(hColumn, &hChild);
    for (int i = 0; hChild != NULL && i < 32; i++)
    {
        if (hChild != hEntry && IsElementShown(hChild))
        {
            XuiVector3 pos;
            if (SUCCEEDED(g_XuiElementGetPosition(hChild, &pos)))
            {
                ys[count++] = pos.y;
                if (pos.y > lowest.y)
                    lowest = pos;
            }
        }
        if (FAILED(g_XuiElementGetNext(hChild, &hChild)))
            break;
    }
    if (lowest.y < 0.0f)
        return;

    float pitch = 0.0f;
    for (int i = 0; i < count; i++)
    {
        for (int j = 0; j < count; j++)
        {
            const float gap = ys[j] - ys[i];
            if (gap > 1.0f && (pitch == 0.0f || gap < pitch))
                pitch = gap;
        }
    }
    if (pitch == 0.0f)
        pitch = kDefaultRowPitch;

    XuiVector3 current;
    if (FAILED(g_XuiElementGetPosition(hEntry, &current)))
        return;
    XuiVector3 target = { lowest.x, lowest.y + pitch, current.z };
    if (fabs(current.y - target.y) < 0.5f && fabs(current.x - target.x) < 0.5f)
        return;

    g_XuiElementSetPosition(hEntry, &target);
    if (InterlockedIncrement(&g_placementTraces) <= kMaxPlacementTraces)
        Log_BootTrace("Guide entry moved from (%.1f, %.1f) to (%.1f, %.1f) [%s]",
                      current.x, current.y, target.x, target.y, when);
}

// TRUE if hObj sits in a column that holds a spare entry (value comparison only).
static BOOL IsInSpareColumn(HXUIOBJ hObj)
{
    HXUIOBJ hParent = NULL;
    if (FAILED(g_XuiElementGetParent(hObj, &hParent)) || hParent == NULL)
        return FALSE;
    for (int i = 0; i < kMaxColumns; i++)
    {
        if (g_entryColumns[i] == hParent)
            return TRUE;
    }
    return FALSE;
}

static void RememberColumn(HXUIOBJ hColumn)
{
    int freeSlot = -1;
    for (int i = 0; i < kMaxColumns; i++)
    {
        if (g_entryColumns[i] == hColumn)
            return;
        if (g_entryColumns[i] != NULL && !g_XuiHandleIsValid(g_entryColumns[i]))
            g_entryColumns[i] = NULL;
        if (g_entryColumns[i] == NULL && freeSlot < 0)
            freeSlot = i;
    }
    g_entryColumns[freeSlot >= 0 ? freeSlot : 0] = hColumn;
}

// UI thread, from the frame hook.
static void CheckEntryPlacement()
{
    const DWORD now = GetTickCount();
    if (now - g_lastPlacementCheck < kPlacementCheckMs)
        return;
    g_lastPlacementCheck = now;

    for (int i = 0; i < kMaxColumns; i++)
    {
        HXUIOBJ hColumn = g_entryColumns[i];
        if (hColumn == NULL)
            continue;
        if (!g_XuiHandleIsValid(hColumn))
        {
            g_entryColumns[i] = NULL;
            continue;
        }
        HXUIOBJ hEntry = FindElementById(hColumn, g_config->guideButtonId);
        if (hEntry != NULL)
            PlaceEntry(hColumn, hEntry, "frame");
    }
}

// ---------------------------------------------------------------------------
// Cooldown dialog text. The plugin thread publishes texts; the UI thread binds
// the body element of the message box and applies them. The handle is only
// used on the UI thread and checked with XuiHandleIsValid before every use.

static const int kDialogTextChars = 512;

static CRITICAL_SECTION g_dialogLock;
static BOOL             g_dialogLockReady;
static volatile LONG    g_dialogArmed;                  // waiting to recognise the body element
static WCHAR            g_dialogInitial[kDialogTextChars];
static WCHAR            g_dialogPending[kDialogTextChars];
static volatile LONG    g_dialogSeq;                     // bumped for every new text
static LONG             g_dialogAppliedSeq;              // UI thread only
static HXUIOBJ          g_dialogObj;                     // UI thread only (cleared by DialogEnd)
static BOOL             g_dialogObjIsControl;
static WCHAR            g_dialogShown[2][kDialogTextChars]; // alternated: XUI may keep the pointer
static int              g_dialogShownIndex;
static volatile LONG    g_dialogBound;
static LONG             g_tickTraced;

static BOOL IsDialogInitialText(LPCWSTR text)
{
    return g_dialogArmed && text != NULL && wcscmp(text, g_dialogInitial) == 0;
}

static void BindDialogElement(HXUIOBJ hObj, BOOL isControl, PCSTR how)
{
    g_dialogObj          = hObj;
    g_dialogObjIsControl = isControl;
    g_dialogAppliedSeq   = 0;
    InterlockedExchange(&g_dialogArmed, 0);
    InterlockedExchange(&g_dialogBound, 1);
    char id[96];
    ElementIdToAscii(hObj, id, sizeof(id));
    Log_BootTrace("Dialog body bound via %s (element %s)", how, id);
}

static void SetControlText(HXUIOBJ hObj, LPCWSTR text)
{
    XuiMessageHeader  msg;
    XuiSourceTextData data;
    ZeroMemory(&msg, sizeof(msg));
    ZeroMemory(&data, sizeof(data));
    msg.cbSize    = sizeof(msg);
    msg.dwMessage = kXmSetSourceText;
    msg.cbData    = sizeof(data);
    msg.pvData    = &data;
    data.szText   = text;
    Original_XuiSendMessage(hObj, &msg);
}

// UI thread, once per frame.
static void ApplyDialogText()
{
    HXUIOBJ hObj = g_dialogObj;
    if (hObj == NULL || !g_dialogLockReady)
        return;

    const LONG seq = g_dialogSeq;
    if (seq == g_dialogAppliedSeq)
        return;

    if (!g_XuiHandleIsValid(hObj))
    {
        g_dialogObj = NULL;
        InterlockedExchange(&g_dialogBound, 0);
        return;
    }

    g_dialogShownIndex ^= 1;
    WCHAR* text = g_dialogShown[g_dialogShownIndex];
    EnterCriticalSection(&g_dialogLock);
    wcscpy_s(text, kDialogTextChars, g_dialogPending);
    LeaveCriticalSection(&g_dialogLock);

    if (g_dialogObjIsControl)
        SetControlText(hObj, text);
    else
        Original_XuiTextElementSetText(hObj, text);
    g_dialogAppliedSeq = seq;
}

// ---------------------------------------------------------------------------
// Hooks

static HRESULT Hook_XuiSceneCreate(LPCWSTR szBasePath, LPCWSTR szScenePath, void* pvInitData, HXUIOBJ* phScene)
{
    HRESULT hr = Original_XuiSceneCreate(szBasePath, szScenePath, pvInitData, phScene);
    if (FAILED(hr) || phScene == NULL || *phScene == NULL)
        return hr;

    char path[128] = "(null)";
    if (szScenePath != NULL)
        wcstombs_s(NULL, path, sizeof(path), szScenePath, _TRUNCATE);
    if (InterlockedIncrement(&g_sceneTraces) <= kMaxSceneTraces)
        Log_BootTrace("Scene created: %s", path);

    if (g_config->dumpHudScenes)
    {
        Log_Write("Scene created: %s", path);
        DumpTree(*phScene, 1);
    }

    HXUIOBJ buttons[kMaxEntries];
    int count = FindElementsById(*phScene, g_config->guideButtonId, buttons, kMaxEntries, 0, 0);
    for (int i = 0; i < count; i++)
    {
        if (g_config->dumpGuideLayout)
        {
            HXUIOBJ hParent = NULL;
            char reason[160];
            sprintf_s(reason, sizeof(reason), "scene created: %s", path);
            g_lastLayoutParent = NULL;
            if (SUCCEEDED(g_XuiElementGetParent(buttons[i], &hParent)))
                DumpLayout(hParent, reason);
            g_lastLayoutParent = NULL; // dump again once the guide is on screen
        }
        HXUIOBJ hColumn = NULL;
        // Hidden when the scene is built = spare button: show it and give it a row.
        if (!IsElementShown(buttons[i])
            && SUCCEEDED(g_XuiElementGetParent(buttons[i], &hColumn)) && hColumn != NULL)
        {
            PlaceEntry(hColumn, buttons[i], "scene created");
            RememberColumn(hColumn);
        }
        HXUIOBJ hLabel = FindElementById(buttons[i], kLabelId);        ApplyLabel(buttons[i], hLabel);
        Log_BootTrace("Guide entry installed in %s (caption element %s)", path, hLabel ? "found" : "not found");
    }
    return hr;
}

// Keeps the guide from putting the original caption back.
static HRESULT Hook_XuiTextElementSetText(HXUIOBJ hObj, LPCWSTR szText)
{
    if (g_ready && IsDialogInitialText(szText))
        BindDialogElement(hObj, FALSE, "XuiTextElementSetText");
    else if (g_ready && IsEntryElement(hObj))
        szText = Lang_Get(STR_MENU_ENTRY);
    return Original_XuiTextElementSetText(hObj, szText);
}

// Diagnostics, and closing the guide after a selection. The selection itself is
// detected on XM_PRESS (see Hook_XuiSendMessage), which does not depend on focus.
static HRESULT Hook_XuiProcessInput(XINPUT_KEYSTROKE* pKeystroke)
{
    if (pKeystroke != NULL && pKeystroke->VirtualKey == VK_PAD_A
        && (pKeystroke->Flags & XINPUT_KEYSTROKE_KEYDOWN) && !(pKeystroke->Flags & XINPUT_KEYSTROKE_REPEAT)
        && InterlockedIncrement(&g_inputTraces) <= kMaxInputTraces)
    {
        char focusId[96];
        HXUIOBJ hFocus = g_XuiElementGetUserFocus(pKeystroke->UserIndex);
        ElementIdToAscii(hFocus, focusId, sizeof(focusId));
        Log_BootTrace("A pressed (user %u), focus: %s", pKeystroke->UserIndex, focusId);
    }

    if (g_config->dumpGuideLayout && pKeystroke != NULL && (pKeystroke->Flags & XINPUT_KEYSTROKE_KEYDOWN))
        DumpFocusedLayout(pKeystroke->UserIndex);

    HRESULT hr = Original_XuiProcessInput(pKeystroke);

    if (InterlockedExchange(&g_closeGuidePending, 0) != 0 && pKeystroke != NULL)
        SendKey(VK_PAD_B, pKeystroke->UserIndex);
    return hr;
}

static HRESULT Hook_XuiSendMessage(HXUIOBJ hObj, XuiMessageHeader* pMessage)
{
    if (!g_ready || pMessage == NULL)
        return Original_XuiSendMessage(hObj, pMessage);

    const DWORD message = pMessage->dwMessage;
    if (message != kXmGetSourceText && message != kXmSetSourceText && message != kXmPress
        && message != kXmSetShowState)
        return Original_XuiSendMessage(hObj, pMessage);
    if (g_dialogArmed)
    {
        XuiSourceTextData* text = (XuiSourceTextData*)pMessage->pvData;
        if (message == kXmSetSourceText && text != NULL && IsDialogInitialText(text->szText))
        {
            BindDialogElement(hObj, TRUE, "XM_SET_SOURCE_TEXT");
            return Original_XuiSendMessage(hObj, pMessage);
        }
        if (message == kXmGetSourceText && text != NULL)
        {
            HRESULT hrText = Original_XuiSendMessage(hObj, pMessage);
            if (IsDialogInitialText(text->szText))
                BindDialogElement(hObj, TRUE, "XM_GET_SOURCE_TEXT");
            return hrText;
        }
    }

    if (!IsEntryButton(hObj))
        return Original_XuiSendMessage(hObj, pMessage);

    if (message == kXmSetShowState)
    {
        // The guide hides the spare button; keep it visible.
        BOOL* show = (BOOL*)pMessage->pvData;
        if (show != NULL && !*show && IsInSpareColumn(hObj))
            *show = TRUE;
        return Original_XuiSendMessage(hObj, pMessage);
    }
    if (message == kXmPress)
    {
        // Our entry was pressed: start the cooldown and never run the original action.
        // XUIMessagePress: BOOL bPressOccurred; BYTE UserIndex; ...
        BYTE userIndex = 0;
        if (pMessage->pvData != NULL)
            userIndex = ((BYTE*)pMessage->pvData)[4];
        if (userIndex >= XUSER_MAX_COUNT)
            userIndex = 0;
        Log_Write("Guide entry selected (user %u)", userIndex);
        Log_BootTrace("Guide entry selected (user %u)", userIndex);
        Cooldown_Request(userIndex);
        if (g_config->closeGuideOnSelect)
            InterlockedExchange(&g_closeGuidePending, 1);
        pMessage->bHandled = TRUE;
        return S_OK;
    }

    XuiSourceTextData* data = (XuiSourceTextData*)pMessage->pvData;
    if (message == kXmSetSourceText && data != NULL)
        data->szText = Lang_Get(STR_MENU_ENTRY);

    HRESULT hr = Original_XuiSendMessage(hObj, pMessage);

    if (message == kXmGetSourceText && data != NULL && !data->bItemData)
    {
        if (InterlockedIncrement(&g_textTraces) <= kMaxTextTraces)
        {
            char original[64] = "(null)";
            if (data->szText != NULL)
                wcstombs_s(NULL, original, sizeof(original), data->szText, _TRUNCATE);
            Log_BootTrace("Caption request answered with \"%s\", replaced", original);
        }
        data->szText = Lang_Get(STR_MENU_ENTRY);
        pMessage->bHandled = TRUE;
    }
    return hr;
}
static HRESULT Hook_XuiTimersRun()
{
    HRESULT hr = Original_XuiTimersRun();
    if (g_ready)
    {
        if (InterlockedExchange(&g_tickTraced, 1) == 0)
            Log_BootTrace("UI frame hook running");
        ApplyDialogText();
        CheckEntryPlacement();
    }
    return hr;
}

// ---------------------------------------------------------------------------
// Public API

static BOOL InstallDetour(Detour* detour, DWORD ordinal, PVOID hook, int trampolineIndex, PCSTR name)
{
    PVOID target = ResolveFunction(kXamModule, ordinal);
    DWORD firstInstruction = target ? *(DWORD*)target : 0;
    BOOL ok = Detour_Install(detour, target, hook, Detour_GetTrampolineBuffer(trampolineIndex));
    if (ok && detour->chainedTo != 0)
        Log_BootTrace("Detour %s at 0x%08X: already hooked by another plugin (jump to 0x%08X), chained",
                      name, (DWORD)target, detour->chainedTo);
    else
        Log_BootTrace("Detour %s at 0x%08X (first instruction 0x%08X): %s",
                      name, (DWORD)target, firstInstruction, ok ? "installed" : "FAILED");
    return ok;
}

BOOL HudHook_Init(const CooldownConfig* config)
{
    g_config = config;

    g_XuiElementGetFirstChild = (PFN_XuiElementGetFirstChild)ResolveFunction(kXamModule, ORD_XuiElementGetFirstChild);
    g_XuiElementGetNext       = (PFN_XuiElementGetNext)ResolveFunction(kXamModule, ORD_XuiElementGetNext);
    g_XuiElementGetParent     = (PFN_XuiElementGetParent)ResolveFunction(kXamModule, ORD_XuiElementGetParent);
    g_XuiElementGetId         = (PFN_XuiElementGetId)ResolveFunction(kXamModule, ORD_XuiElementGetId);
    g_XuiElementGetUserFocus  = (PFN_XuiElementGetUserFocus)ResolveFunction(kXamModule, ORD_XuiElementGetUserFocus);
    g_XuiHandleIsValid        = (PFN_XuiHandleIsValid)ResolveFunction(kXamModule, ORD_XuiHandleIsValid);
    // Diagnostics only: missing ones are skipped.
    g_XuiGetObjectClass       = (PFN_XuiGetObjectClass)ResolveFunction(kXamModule, ORD_XuiGetObjectClass);
    g_XuiGetClass             = (PFN_XuiGetClass)ResolveFunction(kXamModule, ORD_XuiGetClass);
    g_XuiControlGetVisual     = (PFN_XuiControlGetVisual)ResolveFunction(kXamModule, ORD_XuiControlGetVisual);
    g_XuiControlGetNavigation = (PFN_XuiControlGetNavigation)ResolveFunction(kXamModule, ORD_XuiControlGetNavigation);
    g_XuiElementGetPosition   = (PFN_XuiElementGetPosition)ResolveFunction(kXamModule, ORD_XuiElementGetPosition);
    g_XuiElementSetPosition   = (PFN_XuiElementSetPosition)ResolveFunction(kXamModule, ORD_XuiElementSetPosition);

    if (!(g_XuiElementGetFirstChild && g_XuiElementGetNext && g_XuiElementGetParent && g_XuiElementGetId
          && g_XuiElementGetUserFocus && g_XuiHandleIsValid))
    {
        Log_Write("XUI exports not found in xam.xex, guide entry disabled");
        return FALSE;
    }

    // Each detour needs its own trampoline; if the linker ever merged the
    // buffers, the detours would overwrite each other's trampoline.
    for (int i = 0; i < kDetourTrampolineCount; i++)
    {
        for (int j = i + 1; j < kDetourTrampolineCount; j++)
        {
            if (Detour_GetTrampolineBuffer(i) == Detour_GetTrampolineBuffer(j))
            {
                Log_BootTrace("Trampoline buffers %d and %d are the same address, guide entry disabled", i, j);
                return FALSE;
            }
        }
    }

    // SetText first: the other hooks call through its trampoline.
    if (!InstallDetour(&g_detourSetText, ORD_XuiTextElementSetText, Hook_XuiTextElementSetText, 0, "XuiTextElementSetText"))
        return FALSE;
    if (!InstallDetour(&g_detourProcessInput, ORD_XuiProcessInput, Hook_XuiProcessInput, 1, "XuiProcessInput"))
    {
        Detour_Remove(&g_detourSetText);
        return FALSE;
    }
    if (!InstallDetour(&g_detourSendMessage, ORD_XuiSendMessage, Hook_XuiSendMessage, 3, "XuiSendMessage"))
    {
        Detour_Remove(&g_detourProcessInput);
        Detour_Remove(&g_detourSetText);
        return FALSE;
    }
    if (!InstallDetour(&g_detourSceneCreate, ORD_XuiSceneCreate, Hook_XuiSceneCreate, 2, "XuiSceneCreate"))
    {
        Detour_Remove(&g_detourSendMessage);
        Detour_Remove(&g_detourProcessInput);
        Detour_Remove(&g_detourSetText);
        return FALSE;
    }

    // The dialog text updates are optional: the guide entry works without them.
    if (!InstallDetour(&g_detourTimersRun, ORD_XuiTimersRun, Hook_XuiTimersRun, 4, "XuiTimersRun"))
        Log_BootTrace("Dialog text updates disabled");

    InitializeCriticalSection(&g_dialogLock);
    g_dialogLockReady = TRUE;
    g_ready = TRUE;
    return TRUE;
}

void HudHook_Poll()
{
    // Nothing to do: the detours live in xam.xex, which is never unloaded.
}

void HudHook_Shutdown()
{
    if (!g_ready)
        return;

    g_ready = FALSE;
    Detour_Remove(&g_detourTimersRun);
    Detour_Remove(&g_detourSceneCreate);
    Detour_Remove(&g_detourSendMessage);
    Detour_Remove(&g_detourProcessInput);
    Detour_Remove(&g_detourSetText);
}

// ---------------------------------------------------------------------------
// Dialog text bridge (plugin thread)

void HudHook_DialogBegin(LPCWSTR initialText)
{
    if (!g_ready)
        return;
    EnterCriticalSection(&g_dialogLock);
    wcscpy_s(g_dialogInitial, kDialogTextChars, initialText);
    g_dialogPending[0] = L'\0';
    LeaveCriticalSection(&g_dialogLock);
    g_dialogObj = NULL;
    InterlockedExchange(&g_dialogBound, 0);
    InterlockedExchange(&g_dialogArmed, 1);
}

void HudHook_DialogSetText(LPCWSTR text)
{
    if (!g_ready)
        return;
    EnterCriticalSection(&g_dialogLock);
    wcscpy_s(g_dialogPending, kDialogTextChars, text);
    LeaveCriticalSection(&g_dialogLock);
    InterlockedIncrement(&g_dialogSeq);
}

BOOL HudHook_DialogIsBound()
{
    return g_dialogBound != 0 && g_detourTimersRun.original != NULL;
}

void HudHook_DialogEnd()
{
    InterlockedExchange(&g_dialogArmed, 0);
    InterlockedExchange(&g_dialogBound, 0);
    g_dialogObj = NULL;
}