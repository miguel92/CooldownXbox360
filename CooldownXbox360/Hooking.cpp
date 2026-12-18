#include "stdafx.h"
#include "Kernel.h"
#include "Hooking.h"

PVOID ResolveFunction(PCSTR moduleName, DWORD ordinal)
{
    HANDLE hModule = NULL;
    PVOID address = NULL;

    if (!NT_SUCCESS(XexGetModuleHandle((PSZ)moduleName, &hModule)) || hModule == NULL)
        return NULL;
    if (!NT_SUCCESS(XexGetProcedureAddress(hModule, ordinal, &address)))
        return NULL;
    return address;
}

// ---------------------------------------------------------------------------
// Cache maintenance

static const DWORD kIsyncOpcode = 0x4C00012C; // the inline assembler rejects sync/isync

// Writes a data-cache line back to memory.
__declspec(naked) static void StoreDataLine(void* /*address*/)
{
    __asm
    {
        dcbst   r0, r3
        blr
    }
}

// Discards a possibly stale instruction-cache line.
__declspec(naked) static void InvalidateCodeLine(void* /*address*/)
{
    __asm
    {
        icbi    r0, r3
        blr
    }
}

static void FlushCode(void* address, DWORD size)
{
    BYTE* first = (BYTE*)((DWORD)address & ~0x7F);
    BYTE* end   = (BYTE*)address + size;

    for (BYTE* line = first; line < end; line += 0x80)
        StoreDataLine(line);
    __sync();
    for (BYTE* line = first; line < end; line += 0x80)
        InvalidateCodeLine(line);
    __sync();
    __emit(kIsyncOpcode);
}

// ---------------------------------------------------------------------------
// Trampoline storage: code-section buffers filled with nops at build time.
// Each starts with a different instruction so the linker cannot fold them into a
// single function (identical COMDAT folding, /OPT:ICF); the content is overwritten.

__declspec(naked) static void TrampolineBuffer0()
{
    __asm
    {
        li      r3, 0
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
    }
}

__declspec(naked) static void TrampolineBuffer1()
{
    __asm
    {
        li      r3, 1
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
    }
}

__declspec(naked) static void TrampolineBuffer2()
{
    __asm
    {
        li      r3, 2
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
    }
}

__declspec(naked) static void TrampolineBuffer3()
{
    __asm
    {
        li      r3, 3
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
    }
}
__declspec(naked) static void TrampolineBuffer4()
{
    __asm
    {
        li      r3, 4
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
    }
}
// Each buffer above holds kDetourTrampolineWords (24) instructions.

DWORD* Detour_GetTrampolineBuffer(int index)
{
    switch (index)
    {
    case 0: return (DWORD*)TrampolineBuffer0;
    case 1: return (DWORD*)TrampolineBuffer1;
    case 2: return (DWORD*)TrampolineBuffer2;
    case 3: return (DWORD*)TrampolineBuffer3;
    case 4: return (DWORD*)TrampolineBuffer4;
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// PowerPC encoding helpers

static const DWORD kOpcodeBranch            = 18;   // b / bl / ba / bla
static const DWORD kOpcodeBranchConditional = 16;   // bc
static const DWORD kOpcodeBranchRegister    = 19;   // bclr / bcctr (xo 16 = bclr)
static const LONG  kBranchRange             = 0x02000000;

static DWORD OpcodeOf(DWORD instruction)
{
    return instruction >> 26;
}

// lis r11, hi / ori r11, r11, lo / mtctr r11 / bctr(l)
static DWORD EmitAbsoluteJump(DWORD* out, DWORD destination, BOOL link)
{
    out[0] = 0x3D600000 | (destination >> 16);
    out[1] = 0x616B0000 | (destination & 0xFFFF);
    out[2] = 0x7D6903A6;
    out[3] = link ? 0x4E800421 : 0x4E800420;
    return 4;
}

static BOOL IsInBranchRange(DWORD from, DWORD to)
{
    LONG distance = (LONG)(to - from);
    return distance >= -kBranchRange && distance < kBranchRange;
}

// Copies one instruction from `pc` into the trampoline, rewriting relative
// branches as absolute jumps. Returns the words written, 0 if not relocatable.
static DWORD RelocateInstruction(DWORD instruction, DWORD pc, DWORD* out)
{
    const DWORD opcode = OpcodeOf(instruction);

    if (opcode == kOpcodeBranch)
    {
        LONG offset = (LONG)(instruction & 0x03FFFFFC);
        if (offset & 0x02000000)
            offset |= 0xFC000000; // sign-extend the 26-bit displacement
        const BOOL absolute = (instruction & 2) != 0;
        const BOOL link     = (instruction & 1) != 0;
        const DWORD destination = absolute ? (DWORD)offset : pc + offset;
        return EmitAbsoluteJump(out, destination, link);
    }

    // Conditional relative branches and returns cannot be moved safely.
    if (opcode == kOpcodeBranchConditional)
        return 0;
    if (opcode == kOpcodeBranchRegister && ((instruction >> 1) & 0x3FF) == 16)
        return 0;

    out[0] = instruction;
    return 1;
}

// Recognises the 4-word absolute jump other plugins (e.g. ReLive) write at the
// start of a function they hook:
//   lis rX, hi / (ori rX, rX, lo | addi rX, rX, lo) / mtctr rX / bctr
// Returns the jump destination, or 0.
static DWORD DecodeExistingJump(const DWORD* code)
{
    const DWORD lis = code[0], low = code[1], mtctr = code[2], bctr = code[3];
    if (OpcodeOf(lis) != 15 || ((lis >> 16) & 0x1F) != 0)   // addis rX, 0, hi
        return 0;
    const DWORD reg = (lis >> 21) & 0x1F;
    if (mtctr != (0x7C0903A6 | (reg << 21)) || bctr != 0x4E800420)
        return 0;

    const DWORD hi = lis << 16;
    const DWORD opcode = OpcodeOf(low);
    const DWORD rD = (low >> 21) & 0x1F, rA = (low >> 16) & 0x1F;
    if (rD != reg || rA != reg)
        return 0;
    if (opcode == 24)                                       // ori
        return hi | (low & 0xFFFF);
    if (opcode == 14)                                       // addi (sign-extended)
        return hi + (DWORD)(LONG)(SHORT)(low & 0xFFFF);
    return 0;
}

BOOL Detour_Install(Detour* detour, PVOID target, PVOID hook, DWORD* trampolineBuffer)
{
    ZeroMemory(detour, sizeof(*detour));
    if (target == NULL || hook == NULL || trampolineBuffer == NULL)
        return FALSE;

    DWORD* code = (DWORD*)target;
    const DWORD targetAddress = (DWORD)target;
    const DWORD hookAddress   = (DWORD)hook;

    // Already hooked by another plugin: chain to its hook instead of moving
    // part of its jump (the rest of it would then compute a bogus address).
    const DWORD chained = DecodeExistingJump(code);
    detour->chainedTo = chained;

    // A single relative branch is written atomically; fall back to 4 words when far.
    DWORD patch[4];
    DWORD patchWords;
    if (IsInBranchRange(targetAddress, hookAddress))
    {
        patch[0] = (kOpcodeBranch << 26) | ((hookAddress - targetAddress) & 0x03FFFFFC);
        patchWords = 1;
    }
    else
    {
        patchWords = EmitAbsoluteJump(patch, hookAddress, FALSE);
    }

    // Build the trampoline: displaced instructions, then jump back.
    DWORD trampoline[kDetourTrampolineWords];
    DWORD used = 0;
    if (chained != 0)
    {
        // The other plugin's hook takes the original's place.
        used = EmitAbsoluteJump(trampoline, chained, FALSE);
    }
    else
    {
        for (DWORD i = 0; i < patchWords; i++)
        {
            DWORD written = RelocateInstruction(code[i], targetAddress + i * 4, trampoline + used);
            if (written == 0)
                return FALSE;
            used += written;
        }
        used += EmitAbsoluteJump(trampoline + used, targetAddress + patchWords * 4, FALSE);
    }
    if (used > kDetourTrampolineWords)
        return FALSE;

    memcpy(trampolineBuffer, trampoline, used * sizeof(DWORD));
    FlushCode(trampolineBuffer, used * sizeof(DWORD));

    detour->target       = code;
    detour->patchedWords = patchWords;
    detour->original     = trampolineBuffer;
    memcpy(detour->savedCode, code, patchWords * sizeof(DWORD));
    memcpy(detour->patchedCode, patch, patchWords * sizeof(DWORD));

    if (patchWords == 1)
    {
        code[0] = patch[0];
    }
    else
    {
        // Write the head last so a concurrent caller never runs a half-written jump.
        for (DWORD i = patchWords; i-- > 0; )
            code[i] = patch[i];
    }
    FlushCode(code, patchWords * sizeof(DWORD));
    return TRUE;
}

void Detour_Remove(Detour* detour)
{
    if (detour->target == NULL)
        return;

    // Only restore if nobody re-patched the function after us.
    if (memcmp(detour->target, detour->patchedCode, detour->patchedWords * sizeof(DWORD)) == 0)
    {
        memcpy(detour->target, detour->savedCode, detour->patchedWords * sizeof(DWORD));
        FlushCode(detour->target, detour->patchedWords * sizeof(DWORD));
    }
    detour->target = NULL;
}
