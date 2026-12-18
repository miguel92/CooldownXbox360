#include "stdafx.h"
#include "Log.h"

static CRITICAL_SECTION g_logLock;
static char g_logPath[MAX_PATH];
static BOOL g_logToFile = FALSE;

void Log_Init()
{
    InitializeCriticalSection(&g_logLock);
}

void Log_SetFile(PCSTR path, BOOL enabled)
{
    EnterCriticalSection(&g_logLock);
    strncpy_s(g_logPath, sizeof(g_logPath), path, _TRUNCATE);
    g_logToFile = enabled && path[0] != '\0';
    LeaveCriticalSection(&g_logLock);
}

static const char* const kBootTracePaths[] =
{
    "Hdd1:\\CooldownXbox360.boot.txt",
    "Usb0:\\CooldownXbox360.boot.txt",
};

static BOOL g_bootTraceStarted = FALSE;

static BOOL AppendToFile(PCSTR path, PCSTR text, BOOL truncate)
{
    HANDLE hFile = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                               truncate ? CREATE_ALWAYS : OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE)
        return FALSE;

    DWORD written = 0;
    SetFilePointer(hFile, 0, NULL, FILE_END);
    BOOL ok = WriteFile(hFile, text, (DWORD)strlen(text), &written, NULL);
    CloseHandle(hFile);
    return ok;
}

void Log_BootTrace(PCSTR format, ...)
{
    char line[512];
    int prefix = _snprintf_s(line, sizeof(line), _TRUNCATE, "[%8u ms] ", GetTickCount());

    va_list args;
    va_start(args, format);
    _vsnprintf_s(line + prefix, sizeof(line) - prefix - 2, _TRUNCATE, format, args);
    va_end(args);
    strcat_s(line, sizeof(line), "\r\n");

    OutputDebugStringA(line);

    EnterCriticalSection(&g_logLock);
    const BOOL truncate = !g_bootTraceStarted;
    for (int i = 0; i < _countof(kBootTracePaths); i++)
    {
        if (AppendToFile(kBootTracePaths[i], line, truncate))
        {
            g_bootTraceStarted = TRUE;
            break;
        }
    }
    LeaveCriticalSection(&g_logLock);
}

void Log_Write(PCSTR format, ...)
{
    char line[512];
    int prefix = _snprintf_s(line, sizeof(line), _TRUNCATE, "[CooldownXbox360] ");

    va_list args;
    va_start(args, format);
    _vsnprintf_s(line + prefix, sizeof(line) - prefix - 2, _TRUNCATE, format, args);
    va_end(args);
    strcat_s(line, sizeof(line), "\r\n");

    OutputDebugStringA(line);

    EnterCriticalSection(&g_logLock);
    if (g_logToFile)
    {
        HANDLE hFile = CreateFileA(g_logPath, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                                   OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hFile != INVALID_HANDLE_VALUE)
        {
            DWORD written = 0;
            SetFilePointer(hFile, 0, NULL, FILE_END);
            WriteFile(hFile, line, (DWORD)strlen(line), &written, NULL);
            CloseHandle(hFile);
        }
    }
    LeaveCriticalSection(&g_logLock);
}
