#include "stdafx.h"
#include "Kernel.h"
#include "Config.h"
#include "Log.h"

static const char* const kDefaultGuideButtonId = "btnXamShutdown";  // hidden spare button, made visible

// File format history:
//   1 (no ConfigVersion key): 35 C, 80 %, 60 s, GuideButtonId=btnFamilySettings
//   2: 50 C, 100 %, 120 s, GuideButtonId=btnXamShutdown, DumpGuideLayout
static const int kConfigVersion = 2;
static const int kV1TargetTemp = 35, kV1FanSpeed = 80, kV1Timeout = 60;
static const WCHAR* const kV1GuideButtonId = L"btnFamilySettings";
// Storage polling while the console is still booting.
static const int   kStorageWaitSteps    = 30;   // x 500 ms = 15 s
static const DWORD kStorageWaitStepMs   = 500;
static const int   kHddGraceSteps       = 4;    // give the HDD 2 s before falling back to USB

static void SetDefaults(CooldownConfig* config)
{
    ZeroMemory(config, sizeof(*config));
    config->targetTempC           = 50;
    config->fanSpeedPercent       = 100;
    config->timeoutSeconds        = 120;
    config->notifyIntervalSeconds = 5;
    config->closeGuideOnSelect    = TRUE;
    config->comboEnabled          = TRUE;
    config->logEnabled            = FALSE;
    config->dumpHudScenes         = FALSE;
    config->dumpGuideLayout       = FALSE;
    mbstowcs_s(NULL, config->guideButtonId, _countof(config->guideButtonId),
               kDefaultGuideButtonId, _TRUNCATE);
}

static int Clamp(int value, int minValue, int maxValue)
{
    if (value < minValue) return minValue;
    if (value > maxValue) return maxValue;
    return value;
}

static void Validate(CooldownConfig* config)
{
    config->targetTempC           = Clamp(config->targetTempC, 20, 90);
    config->fanSpeedPercent       = Clamp(config->fanSpeedPercent, 30, 100);
    config->timeoutSeconds        = Clamp(config->timeoutSeconds, 10, 600);
    config->notifyIntervalSeconds = Clamp(config->notifyIntervalSeconds, 1, 60);
    if (config->guideButtonId[0] == L'\0')
        mbstowcs_s(NULL, config->guideButtonId, _countof(config->guideButtonId),
                   kDefaultGuideButtonId, _TRUNCATE);
}

static void MountDrive(const char* linkName, const char* deviceName)
{
    KSTRING link, device;
    link.Buffer          = (PCHAR)linkName;
    link.Length          = (USHORT)strlen(linkName);
    link.MaximumLength   = link.Length + 1;
    device.Buffer        = (PCHAR)deviceName;
    device.Length        = (USHORT)strlen(deviceName);
    device.MaximumLength = device.Length + 1;

    // Fails harmlessly with a name collision when the link already exists.
    ObCreateSymbolicLink(&link, &device);
}

static BOOL IsDriveAvailable(const char* root)
{
    ULARGE_INTEGER freeBytes, totalBytes, totalFree;
    if (GetDiskFreeSpaceExA(root, &freeBytes, &totalBytes, &totalFree) && totalBytes.QuadPart > 0)
        return TRUE;

    // Fallback: some mount points do not answer GetDiskFreeSpaceEx; try listing the root.
    char pattern[16];
    _snprintf_s(pattern, sizeof(pattern), _TRUNCATE, "%s*", root);
    WIN32_FIND_DATA findData;
    HANDLE hFind = FindFirstFile(pattern, &findData);
    if (hFind == INVALID_HANDLE_VALUE)
        return FALSE;
    FindClose(hFind);
    return TRUE;
}

static BOOL FileExists(const char* path)
{
    return GetFileAttributesA(path) != (DWORD)-1; // INVALID_FILE_ATTRIBUTES is not defined in the XDK
}

static char* Trim(char* text)
{
    while (*text == ' ' || *text == '\t')
        text++;
    char* end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n'))
        *--end = '\0';
    return text;
}

static BOOL ParseBool(const char* value)
{
    return atoi(value) != 0 || _stricmp(value, "true") == 0 || _stricmp(value, "yes") == 0;
}

static void ApplySetting(CooldownConfig* config, const char* key, const char* value)
{
    if      (_stricmp(key, "TargetTemp") == 0)         config->targetTempC = atoi(value);
    else if (_stricmp(key, "FanSpeed") == 0)           config->fanSpeedPercent = atoi(value);
    else if (_stricmp(key, "Timeout") == 0)            config->timeoutSeconds = atoi(value);
    else if (_stricmp(key, "NotifyInterval") == 0)     config->notifyIntervalSeconds = atoi(value);
    else if (_stricmp(key, "CloseGuideOnSelect") == 0) config->closeGuideOnSelect = ParseBool(value);
    else if (_stricmp(key, "ComboEnabled") == 0)       config->comboEnabled = ParseBool(value);
    else if (_stricmp(key, "Log") == 0)                config->logEnabled = ParseBool(value);
    else if (_stricmp(key, "DumpHudScenes") == 0)      config->dumpHudScenes = ParseBool(value);
    else if (_stricmp(key, "DumpGuideLayout") == 0)    config->dumpGuideLayout = ParseBool(value);
    else if (_stricmp(key, "ConfigVersion") == 0)      config->version = atoi(value);
    else if (_stricmp(key, "GuideButtonId") == 0)
        mbstowcs_s(NULL, config->guideButtonId, _countof(config->guideButtonId), value, _TRUNCATE);
}

static BOOL ReadConfigFile(CooldownConfig* config, const char* path)
{
    HANDLE hFile = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE)
        return FALSE;

    char buffer[4096];
    DWORD bytesRead = 0;
    BOOL ok = ReadFile(hFile, buffer, sizeof(buffer) - 1, &bytesRead, NULL);
    CloseHandle(hFile);
    if (!ok)
        return FALSE;
    buffer[bytesRead] = '\0';

    char* context = NULL;
    for (char* line = strtok_s(buffer, "\n", &context); line != NULL; line = strtok_s(NULL, "\n", &context))
    {
        line = Trim(line);
        if (line[0] == '\0' || line[0] == ';' || line[0] == '#' || line[0] == '[')
            continue;

        char* separator = strchr(line, '=');
        if (separator == NULL)
            continue;
        *separator = '\0';
        ApplySetting(config, Trim(line), Trim(separator + 1));
    }
    return TRUE;
}

static BOOL WriteConfigFile(const CooldownConfig* config, const char* path)
{
    char buttonId[64];
    wcstombs_s(NULL, buttonId, sizeof(buttonId), config->guideButtonId, _TRUNCATE);

    char text[2048];
    _snprintf_s(text, sizeof(text), _TRUNCATE,
        "; CooldownXbox360 configuration\r\n"
        "; Temperatures in Celsius, fan speed in percent, times in seconds.\r\n"
        "; ConfigVersion is the file format: do not change it.\r\n"
        "ConfigVersion=%d\r\n"
        "\r\n"
        "[Cooldown]\r\n"
        "; Power off once CPU and GPU are both at or below this temperature (20-90)\r\n"
        "TargetTemp=%d\r\n"
        "; Forced speed for both fans while cooling (30-100)\r\n"
        "FanSpeed=%d\r\n"
        "; Maximum cooling time before powering off (10-600)\r\n"
        "Timeout=%d\r\n"
        "; Seconds between on-screen progress notifications (1-60)\r\n"
        "NotifyInterval=%d\r\n"
        "\r\n"
        "[Trigger]\r\n"
        "; XUI id of the guide button that becomes \"Cool down and power off\"\r\n"
        "GuideButtonId=%s\r\n"
        "; Close the guide (send B) after selecting the entry (0/1)\r\n"
        "CloseGuideOnSelect=%d\r\n"
        "; Holding LB + RB + BACK for 2 seconds also starts the cooldown (0/1)\r\n"
        "ComboEnabled=%d\r\n"
        "\r\n"
        "[Debug]\r\n"
        "; Write " LOG_FILE_NAME " next to this file (0/1)\r\n"
        "Log=%d\r\n"
        "; Log the element tree of every guide scene, to find GuideButtonId (0/1)\r\n"
        "DumpHudScenes=%d\r\n"
        "; Log position, size, visibility and navigation of the guide buttons (0/1)\r\n"
        "DumpGuideLayout=%d\r\n",
        kConfigVersion, config->targetTempC, config->fanSpeedPercent, config->timeoutSeconds,
        config->notifyIntervalSeconds, buttonId, config->closeGuideOnSelect ? 1 : 0,
        config->comboEnabled ? 1 : 0, config->logEnabled ? 1 : 0, config->dumpHudScenes ? 1 : 0,
        config->dumpGuideLayout ? 1 : 0);

    HANDLE hFile = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE)
        return FALSE;

    DWORD written = 0;
    BOOL ok = WriteFile(hFile, text, (DWORD)strlen(text), &written, NULL);
    CloseHandle(hFile);
    return ok;
}

// Brings a file written by an older version up to date: settings still at the
// old defaults take the new defaults, customised ones are kept. Returns TRUE
// if the file has to be rewritten.
static BOOL UpgradeConfig(CooldownConfig* config)
{
    if (config->version >= kConfigVersion)
        return FALSE;

    CooldownConfig defaults;
    SetDefaults(&defaults);

    if (config->version < 2)
    {
        if (config->targetTempC == kV1TargetTemp)        config->targetTempC = defaults.targetTempC;
        if (config->fanSpeedPercent == kV1FanSpeed)      config->fanSpeedPercent = defaults.fanSpeedPercent;
        if (config->timeoutSeconds == kV1Timeout)        config->timeoutSeconds = defaults.timeoutSeconds;
        if (wcscmp(config->guideButtonId, kV1GuideButtonId) == 0)
            wcscpy_s(config->guideButtonId, _countof(config->guideButtonId), defaults.guideButtonId);
        // The full scene dump stalls the guide for seconds: debugging only.
        config->dumpHudScenes = FALSE;
    }

    Log_Write("Settings upgraded from format %d to %d", config->version, kConfigVersion);
    Log_BootTrace("Config: upgraded from format %d to %d", config->version, kConfigVersion);
    config->version = kConfigVersion;
    return TRUE;
}

static const char* WaitForStorage()
{
    for (int step = 0; step < kStorageWaitSteps; step++)
    {
        if (IsDriveAvailable("Hdd1:\\"))
            return "Hdd1:";
        if (step >= kHddGraceSteps && IsDriveAvailable("Usb0:\\"))
            return "Usb0:";
        Sleep(kStorageWaitStepMs);
    }
    return NULL;
}

void Config_MountDrives()
{
    // Threads of the system process (like this plugin's) resolve drive names
    // in \System??\; title threads use \??\. Create both.
    MountDrive("\\System??\\Hdd1:", "\\Device\\Harddisk0\\Partition1");
    MountDrive("\\System??\\Usb0:", "\\Device\\Mass0");
    MountDrive("\\??\\Hdd1:", "\\Device\\Harddisk0\\Partition1");
    MountDrive("\\??\\Usb0:", "\\Device\\Mass0");
}

void Config_Load(CooldownConfig* config)
{
    SetDefaults(config);
    Config_MountDrives();

    const char* drive = WaitForStorage();
    if (drive == NULL)
    {
        Log_Write("No Hdd1: or Usb0: available, using default settings");
        Log_BootTrace("Storage: none found after %d ms, using defaults", kStorageWaitSteps * kStorageWaitStepMs);
        return;
    }

    strcpy_s(config->drive, sizeof(config->drive), drive);
    _snprintf_s(config->configPath, sizeof(config->configPath), _TRUNCATE, "%s\\%s", drive, CONFIG_FILE_NAME);
    _snprintf_s(config->logPath, sizeof(config->logPath), _TRUNCATE, "%s\\%s", drive, LOG_FILE_NAME);

    config->version = 1; // files without ConfigVersion
    if (FileExists(config->configPath) && ReadConfigFile(config, config->configPath))
    {
        if (UpgradeConfig(config) && !WriteConfigFile(config, config->configPath))
            Log_BootTrace("Config: could not rewrite %s", config->configPath);
        Validate(config);
        Log_Write("Settings loaded from %s", config->configPath);
        Log_BootTrace("Config: loaded %s (Log=%d DumpHudScenes=%d ComboEnabled=%d)", config->configPath,
                      config->logEnabled, config->dumpHudScenes, config->comboEnabled);
    }
    else if (WriteConfigFile(config, config->configPath)) // always written in the current format
    {
        Log_Write("Default settings written to %s", config->configPath);
        Log_BootTrace("Config: %s not readable, defaults written", config->configPath);
    }
    else
    {
        Log_Write("Could not create %s, using default settings", config->configPath);
        Log_BootTrace("Config: could not read or create %s", config->configPath);
    }
}
