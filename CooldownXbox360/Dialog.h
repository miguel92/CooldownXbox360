// Dialog.h : the modal cooldown message box (one "Cancel" button, B also cancels).
//
// While it is open the dashboard and games get no controller input. Its body
// text is updated in place through HudHook; when that is not possible the
// dialog keeps its first text and Dialog_IsLive() returns FALSE.
#pragma once

// Shows the message box, retrying for a few seconds while another system UI
// (e.g. the guide that is closing) is still on screen.
BOOL Dialog_Open(DWORD userIndex, LPCWSTR title, LPCWSTR text, LPCWSTR cancelButton);

// TRUE once the user has dismissed the dialog (B or the Cancel button).
BOOL Dialog_WasCancelled();

// TRUE if Dialog_SetText() changes what is on screen.
BOOL Dialog_IsLive();

void Dialog_SetText(LPCWSTR text);
void Dialog_Close();
