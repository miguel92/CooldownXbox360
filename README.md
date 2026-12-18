# CooldownXbox360

Plugin to add a new option to the Guide menu to Cooldown and the shutdown your console. Tested on Xenon and Jasper consoles.

Plugin de DashLaunch para Xbox 360 FAT (Xenon, Zephyr, Falcon, Jasper) que añade al menú guía la opción
**"Enfriar y apagar consola"** / **"Cool down and power off"**.

Al seleccionarla:

1. Fuerza ambos ventiladores (canal CPU `0x94` y canal GPU `0x89` del SMC) al `FanSpeed` configurado (100 % por defecto).
2. Abre un cuadro de mensaje modal que cada segundo muestra la temperatura de CPU/GPU (SMC `0x07`) y la cuenta atrás.
   Mientras está abierto el mando no llega al dashboard ni a los juegos. **B** o el botón *Cancelar* abortan el proceso:
   los ventiladores vuelven a automático y la consola sigue encendida. Si el cuadro no se pudiera actualizar,
   el progreso se avisa también con notificaciones cada `NotifyInterval` segundos.
3. Cuando CPU **y** GPU bajan a `TargetTemp` (50 °C) o pasa `Timeout` (120 s), avisa y apaga la consola
   (`HalReturnToFirmware(HalPowerDownRoutine)`).

Los textos salen en español si el idioma de la consola es español y en inglés en cualquier otro caso.

## Compilar

Visual Studio 2010 + Xbox 360 SDK, plataforma `Xbox 360`, configuración `Release`.
Resultado: `CooldownXbox360\Release\CooldownXbox360.xex` (DLL).

## Instalar

1. Copia `CooldownXbox360.xex` a la consola (por ejemplo `Hdd:\Plugins\`).
2. En `launch.ini` de DashLaunch añade, en la sección `[Plugins]`, por ejemplo:
   `plugin1 = Hdd:\Plugins\CooldownXbox360.xex`
3. Reinicia la consola.

## Configuración

En el primer arranque el plugin crea `CooldownXbox360.ini` en `Hdd1:\` o, si no hay disco duro, en `Usb0:\`
(espera hasta 15 s a que haya almacenamiento). Si no hay ninguno, usa los valores por defecto.
Hay una copia de referencia en `CooldownXbox360\CooldownXbox360.ini`.

| Clave | Por defecto | Rango | Descripción |
|---|---|---|---|
| `TargetTemp` | 50 | 20–90 | Temperatura objetivo (°C) para CPU y GPU. Con la consola encendida la GPU no baja de ~45–50 °C |
| `FanSpeed` | 100 | 30–100 | Velocidad forzada de los ventiladores (%) |
| `Timeout` | 120 | 10–600 | Tiempo máximo de enfriamiento (s) |
| `NotifyInterval` | 5 | 1–60 | Segundos entre notificaciones (solo si el cuadro no se puede actualizar) |
| `GuideButtonId` | `btnXamShutdown` | — | Id XUI del botón de la guía que se usa. Por defecto, un botón oculto que no usan las consolas retail; el plugin lo muestra debajo de "Apagar consola". Con `btnFamilySettings` sustituye a "Control parental" |
| `CloseGuideOnSelect` | 1 | 0/1 | Cierra la guía (envía B) tras elegir la opción |
| `ComboEnabled` | 1 | 0/1 | LB + RB + BACK mantenidos 2 s también lo activan |
| `Log` | 0 | 0/1 | Escribe `CooldownXbox360.log` junto al ini |
| `DumpHudScenes` | 0 | 0/1 | Vuelca al log el árbol de cada escena de la guía |

## Cómo se integra en la guía

`hud.xex` (la guía) lo carga y descarga XAM. El plugin lo vigila cada 100 ms y parchea dos de sus imports de `xam.xex`:

- `XuiSceneCreate` (ordinal `0x357`): tras crear una escena busca el elemento con id `GuideButtonId`
  y le pone el texto "Enfriar y apagar consola".
- `XuiProcessInput` (ordinal `0x349`): si ese botón tiene el foco, la pulsación de A lanza el enfriamiento
  y se descarta, de modo que la acción original del botón no llega a ejecutarse.

Es decir, **se reutiliza un botón existente** de la guía en lugar de crear uno nuevo, porque crear controles
con el estilo visual de la guía exigiría recursos XUR propios.

### Encontrar el `GuideButtonId` correcto

El id por defecto debe confirmarse en tu dashboard:

1. Pon `Log=1` y `DumpHudScenes=1` en el ini y reinicia.
2. Abre la guía y navega por sus pestañas.
3. En `CooldownXbox360.log` aparece cada escena creada con el árbol de ids de sus elementos.
4. Elige el id del botón que quieras sustituir, ponlo en `GuideButtonId`, vuelve a `DumpHudScenes=0` y reinicia.

Si la opción no aparece en la guía, la combinación LB + RB + BACK (2 s) sigue funcionando como alternativa.

## Estructura

| Fichero | Contenido |
|---|---|
| `CooldownXbox360.cpp` | `DllMain`, hilo de sistema del plugin, combinación de botones |
| `Cooldown.cpp` | Secuencia de enfriamiento y apagado |
| `Dialog.cpp` | Cuadro de mensaje modal con el progreso (B cancela) |
| `Smc.cpp` | Temperaturas, ventiladores y apagado vía SMC |
| `HudHook.cpp` | Integración en la guía (`hud.xex`) |
| `Hooking.cpp` | Resolución de exports y parcheo de imports XEX |
| `Config.cpp` | Montaje de `Hdd1:`/`Usb0:` y lectura/escritura del ini |
| `Lang.cpp` | Textos en español e inglés |
| `Notify.cpp` | Notificaciones (`XNotifyQueueUI`, ordinal `0x290` de xam) |
| `Log.cpp` | Salida de depuración y log opcional |
| `Kernel.h` | Declaraciones de exports de `xboxkrnl` no incluidas en el SDK |
| `xex.xml` | Configuración de ImageXex: módulo `sysdll` (DLL de sistema), comprimido |

## Limitaciones conocidas

- Validado solo a nivel de compilación; el comportamiento en consola está pendiente de prueba.
- No hay cancelación: una vez iniciado, la consola se apaga al terminar.
- No detecta el modelo de placa; en Slim el comando del canal GPU (`0x89`) no tiene ventilador asociado.
