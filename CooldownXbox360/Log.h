// Log.h : debug output (always) plus optional log file on the config drive.
#pragma once

void Log_Init();
void Log_SetFile(PCSTR path, BOOL enabled);
void Log_Write(PCSTR format, ...);

// Always-on boot trace, independent of the Log setting: written to
// Hdd1:\CooldownXbox360.boot.txt (or Usb0:\ if the HDD is not reachable).
// The file is recreated on the first call of every boot.
// Requires the Hdd1:/Usb0: mount points (Config_MountDrives).
void Log_BootTrace(PCSTR format, ...);
