// Cooldown.h : the "cool down and power off" sequence.
#pragma once

struct CooldownConfig;

// Thread-safe: asks the plugin thread to start the sequence. userIndex is the
// pad that asked (0-3); the dialog is shown for it.
void Cooldown_Request(DWORD userIndex);

// Returns TRUE once per pending request, with the pad that asked.
BOOL Cooldown_ConsumeRequest(DWORD* userIndex);

BOOL Cooldown_IsActive();

// Blocking: forces the fans and shows the progress dialog. Powers the console
// off, or returns if the user cancels (fans back to automatic).
void Cooldown_Run(const CooldownConfig* config, DWORD userIndex);
