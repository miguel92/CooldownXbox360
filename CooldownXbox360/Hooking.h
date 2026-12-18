// Hooking.h : export resolution and inline function detours.
#pragma once

// Returns the address of an export of a loaded module, or NULL.
PVOID ResolveFunction(PCSTR moduleName, DWORD ordinal);

// Inline detour: the first instruction(s) of target are replaced by a jump to
// hook, and the displaced instructions are relocated into a trampoline that
// continues the original function. Call the original through `original`.
//
// Patching the function itself (instead of a module's import table) keeps other
// plugins that patch imports (e.g. Aurora's Nova) working, and also catches
// calls made from inside the module that owns the function.
struct Detour
{
    DWORD* target;
    DWORD  savedCode[4];
    DWORD  patchedCode[4];
    DWORD  patchedWords;
    PVOID  original;   // trampoline, callable with the target's signature
    DWORD  chainedTo;  // non-zero: the function was already hooked (this address) and we chain to it
};

// trampolineBuffer must be executable and hold at least kDetourTrampolineWords words.
static const DWORD kDetourTrampolineWords = 24;

BOOL Detour_Install(Detour* detour, PVOID target, PVOID hook, DWORD* trampolineBuffer);
void Detour_Remove(Detour* detour);

// Executable scratch space for trampolines, inside the plugin's code section.
DWORD* Detour_GetTrampolineBuffer(int index);
static const int kDetourTrampolineCount = 5;
