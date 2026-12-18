// Lang.h : user-facing strings in Spanish and English, picked from the console language.
#pragma once

enum StringId
{
    STR_MENU_ENTRY,       // guide entry label
    STR_STARTED,          // %d = fan speed percent
    STR_PROGRESS,         // %.1f CPU, %.1f GPU, %d seconds left
    STR_PROGRESS_NO_TEMP, // %d seconds left (SMC read failed)
    STR_TARGET_REACHED,
    STR_TIMEOUT,
    STR_ALREADY_RUNNING,
    STR_LOADED,
    STR_DIALOG_TITLE,
    STR_DIALOG_BODY,         // %.1f CPU, %.1f GPU, %d target, %d fan percent, %d seconds left
    STR_DIALOG_BODY_NO_TEMP, // %d fan percent, %d seconds left
    STR_DIALOG_CANCEL,       // button label
    STR_CANCELLED,
    STR_COUNT
};

void    Lang_Init();
LPCWSTR Lang_Get(StringId id);
