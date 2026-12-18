// Smc.h : System Management Controller access (temperatures, fans, power).
#pragma once

struct SmcTemperatures
{
    float cpu;
    float gpu;
    float memory;
    float board;
};

// Reads the four thermal sensors. Returns FALSE on an invalid reply.
BOOL Smc_GetTemperatures(SmcTemperatures* temps);

// Forces both fans (CPU and GPU side) to percent (0-100).
void Smc_SetFanSpeed(int percent);

// Hands both fans back to the SMC's automatic control.
void Smc_RestoreAutoFans();

// Powers the console off. Does not return.
void Smc_PowerOff();
