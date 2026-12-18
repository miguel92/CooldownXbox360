#include "stdafx.h"
#include "Kernel.h"
#include "Smc.h"

static const BYTE kSmcQueryTemperatures = 0x07;
static const BYTE kSmcSetCpuFanSpeed    = 0x94;
static const BYTE kSmcSetGpuFanSpeed    = 0x89;
static const BYTE kSmcFanOverrideFlag   = 0x80;  // bit 7 = manual speed in bits 0-6

static const float kMinPlausibleTemp = 0.0f;
static const float kMaxPlausibleTemp = 125.0f;

// Sensors are reported as little-endian 8.8 fixed point.
static float DecodeTemperature(const BYTE* reply, int sensor)
{
    int raw = reply[1 + sensor * 2] | (reply[2 + sensor * 2] << 8);
    return (float)raw / 256.0f;
}

static BOOL IsPlausible(float value)
{
    return value > kMinPlausibleTemp && value < kMaxPlausibleTemp;
}

BOOL Smc_GetTemperatures(SmcTemperatures* temps)
{
    BYTE request[16] = { 0 };
    BYTE reply[16]   = { 0 };
    request[0] = kSmcQueryTemperatures;

    HalSendSMCMessage(request, reply);
    if (reply[0] != kSmcQueryTemperatures)
        return FALSE;

    temps->cpu    = DecodeTemperature(reply, 0);
    temps->gpu    = DecodeTemperature(reply, 1);
    temps->memory = DecodeTemperature(reply, 2);
    temps->board  = DecodeTemperature(reply, 3);

    return IsPlausible(temps->cpu) && IsPlausible(temps->gpu);
}

static void SendFanCommand(BYTE command, int percent)
{
    BYTE request[16] = { 0 };
    request[0] = command;
    request[1] = (BYTE)(kSmcFanOverrideFlag | (percent & 0x7F));
    HalSendSMCMessage(request, NULL);
}

void Smc_SetFanSpeed(int percent)
{
    if (percent < 0)   percent = 0;
    if (percent > 100) percent = 100;

    // Fat boards (Xenon, Zephyr, Falcon, Jasper) expose both channels.
    SendFanCommand(kSmcSetCpuFanSpeed, percent);
    SendFanCommand(kSmcSetGpuFanSpeed, percent);
}

// Bit 7 clear ends the manual override. The low bits are set to 0x7F so that,
// should a board ever read them as a speed anyway, the fans speed up instead
// of stopping.
void Smc_RestoreAutoFans()
{
    BYTE request[16] = { 0 };
    request[1] = 0x7F;
    request[0] = kSmcSetCpuFanSpeed;
    HalSendSMCMessage(request, NULL);
    request[0] = kSmcSetGpuFanSpeed;
    HalSendSMCMessage(request, NULL);
}

void Smc_PowerOff()
{
    HalReturnToFirmware(HAL_POWER_DOWN_ROUTINE);
}
