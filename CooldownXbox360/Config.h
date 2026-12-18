// Config.h : plugin settings, persisted as an INI file on Hdd1: (or Usb0:).
#pragma once

#define CONFIG_FILE_NAME "CooldownXbox360.ini"
#define LOG_FILE_NAME    "CooldownXbox360.log"

struct CooldownConfig
{
    // [Cooldown]
    int   targetTempC;            // stop when CPU and GPU are at or below this
    int   fanSpeedPercent;        // forced speed for both fans
    int   timeoutSeconds;         // power off after this long regardless of temperature
    int   notifyIntervalSeconds;  // seconds between progress notifications

    // [Trigger]
    WCHAR guideButtonId[64];      // XUI id of the guide button that is repurposed
    BOOL  closeGuideOnSelect;     // send B after selecting the entry
    BOOL  comboEnabled;           // LB + RB + BACK held for 2 s also starts it

    // [Debug]
    BOOL  logEnabled;
    BOOL  dumpHudScenes;
    BOOL  dumpGuideLayout;        // log position/size/visibility of the guide buttons

    // Format of the file (ConfigVersion); older files are upgraded on load.
    int   version;

    // Runtime (not stored in the file)
    char  drive[8];               // "Hdd1:" / "Usb0:" or empty when no storage
    char  configPath[MAX_PATH];
    char  logPath[MAX_PATH];
};

// Creates the Hdd1: and Usb0: mount points (harmless if they already exist).
void Config_MountDrives();

// Mounts the drives, waits briefly for storage, then loads the file or
// creates it with defaults. Always leaves valid values in config.
void Config_Load(CooldownConfig* config);
