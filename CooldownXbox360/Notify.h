// Notify.h : on-screen toast notifications through XAM.
#pragma once

void Notify_Init();
BOOL Notify_IsAvailable();
void Notify_Show(LPCWSTR text);
void Notify_Format(LPCWSTR format, ...);
