// HudHook.h : XUI detours in xam.xex.
//
// - Turns a button of the guide (GuideButtonId) into "Cool down and power off":
//   its caption is replaced (XM_GET_SOURCE_TEXT / XuiTextElementSetText) and
//   XM_PRESS on it starts the cooldown instead of the original action.
// - Keeps the text of the cooldown message box up to date: the body element is
//   recognised when XAM gives it our initial text, and later texts are applied
//   from XuiTimersRun, i.e. on XAM's UI thread.
#pragma once

struct CooldownConfig;

BOOL HudHook_Init(const CooldownConfig* config);
void HudHook_Poll();
void HudHook_Shutdown();

// Dialog text bridge, called from the plugin thread.
void HudHook_DialogBegin(LPCWSTR initialText); // before the message box is shown
void HudHook_DialogSetText(LPCWSTR text);      // applied on the next UI frame
BOOL HudHook_DialogIsBound();                  // the body element was found
void HudHook_DialogEnd();
