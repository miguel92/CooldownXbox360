#include "stdafx.h"
#include "Lang.h"

// \u00B0 = degree sign, \u00E1 = a acute, \u00ED = i acute.
static const LPCWSTR kEnglish[STR_COUNT] =
{
    L"Cool down and power off",
    L"Cooling down the console. Fans at %d%%",
    L"CPU %.1f\u00B0C | GPU %.1f\u00B0C | Power off in %d s",
    L"Cooling down | Power off in %d s",
    L"Target temperature reached. Powering off...",
    L"Time limit reached. Powering off...",
    L"Cooldown already in progress",
    L"CooldownXbox360 active",
    L"Cooling down the console",
    L"CPU: %.1f\u00B0C     GPU: %.1f\u00B0C\nTarget: %d\u00B0C  |  Fans at %d%%\n\nPowering off in %d s",
    L"Temperatures not available\nFans at %d%%\n\nPowering off in %d s",
    L"Cancel",
    L"Cooldown cancelled. Fans back to automatic",
};

static const LPCWSTR kSpanish[STR_COUNT] =
{
    L"Enfriar y apagar consola",
    L"Enfriando la consola. Ventiladores al %d%%",
    L"CPU %.1f\u00B0C | GPU %.1f\u00B0C | Apagado en %d s",
    L"Enfriando | Apagado en %d s",
    L"Temperatura objetivo alcanzada. Apagando...",
    L"Tiempo l\u00EDmite alcanzado. Apagando...",
    L"El enfriamiento ya est\u00E1 en curso",
    L"CooldownXbox360 activo",
    L"Enfriando la consola",
    L"CPU: %.1f\u00B0C     GPU: %.1f\u00B0C\nObjetivo: %d\u00B0C  |  Ventiladores al %d%%\n\nApagado en %d s",
    L"Temperaturas no disponibles\nVentiladores al %d%%\n\nApagado en %d s",
    L"Cancelar",
    L"Enfriamiento cancelado. Ventiladores en autom\u00E1tico",
};

static const LPCWSTR* g_strings = kEnglish;

void Lang_Init()
{
    g_strings = (XGetLanguage() == XC_LANGUAGE_SPANISH) ? kSpanish : kEnglish;
}

LPCWSTR Lang_Get(StringId id)
{
    return (id >= 0 && id < STR_COUNT) ? g_strings[id] : L"";
}
