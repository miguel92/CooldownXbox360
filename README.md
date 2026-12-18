# CooldownXbox360

DashLaunch plugin for Xbox 360 FAT consoles that adds **"Cool down and power off"** to the Guide menu.
Plugin de DashLaunch para Xbox 360 FAT que añade **"Enfriar y apagar consola"** al menú Guía.

[English](#english) · [Español](#español)

> [!WARNING]
> **Disclaimer.** This plugin hooks system code (`xam.xex`), drives the fans and powers the console
> off through the SMC. It has only been tested on a couple of consoles and has **not** been tested
> exhaustively. Use it **at your own risk**: the author is not responsible for any damage, data loss
> or malfunction of your console.
>
> **Aviso.** Este plugin intercepta código del sistema (`xam.xex`), controla los ventiladores y apaga
> la consola a través del SMC. Solo se ha probado en un par de consolas y **no** se ha probado de forma
> exhaustiva. Úsalo **bajo tu propia responsabilidad**: el autor no se hace responsable de daños,
> pérdida de datos o mal funcionamiento de tu consola.

---

## English

### What it does

A new entry, **"Cool down and power off"**, appears in the **Settings** tab of the Guide, right below
"Turn off console". No existing entry is replaced. When it is selected:

1. Both fans (CPU channel `0x94` and GPU channel `0x89` of the SMC) are forced to `FanSpeed` (100 % by default).
2. A modal dialog shows the CPU and GPU temperatures and a countdown, updated every second. While it is
   open, the dashboard and games receive no controller input.
3. **B** (or the *Cancel* button) aborts: the fans go back to automatic control and the console stays on.
4. Once the CPU **and** GPU are at or below `TargetTemp` (50 °C), or after `Timeout` (120 s), the console
   powers off.

Texts are shown in Spanish when the console language is Spanish, and in English otherwise.
Holding **LB + RB + BACK** for 2 seconds also starts the cooldown.

### Compatibility

| Tested on | |
|---|---|
| Boards | Jasper, Xenon |
| Dashboard | 17559 |
| DashLaunch | 3.21 |
| Other plugins | Aurora (with Nova), ReLive |

Zephyr and Falcon should work (same fan channels) but are untested. Slim consoles are not supported.
The XAM functions are resolved by export ordinal, and the guide layout was measured on dashboard 17559.

### Building

- Visual Studio 2010 with the Xbox 360 SDK (XDK).
- Open `CooldownXbox360.sln`, platform `Xbox 360`, configuration `Release`.
- Output: `CooldownXbox360\Release\CooldownXbox360.xex`.

From the command line:

```
C:\Windows\Microsoft.NET\Framework\v4.0.30319\MSBuild.exe CooldownXbox360.sln /p:Configuration=Release "/p:Platform=Xbox 360"
```

`CooldownXbox360\xex.xml` builds the module as a system DLL (`sysdll`) loaded at `0x81D00000`.
Without that base address imagexex picks one that overlaps the kernel, and the plugin silently fails to load.

### Installing

1. Copy `CooldownXbox360.xex` to the console, for example `Hdd:\Plugins\CooldownXbox360.xex`.
2. In DashLaunch's `launch.ini`, add it to a free plugin slot of the `[Plugins]` section:
   `plugin3 = Hdd:\Plugins\CooldownXbox360.xex`
3. Restart the console. After about 20 seconds a "CooldownXbox360 active" notification appears.

**If the console does not boot properly**, delete or rename the `.xex` (from Aurora, FTP, or by removing
the hard drive so DashLaunch does not find `launch.ini`). DashLaunch skips plugins it cannot find.
Keep a backup of your `launch.ini` before editing it.

### Configuration

On first boot the plugin creates `CooldownXbox360.ini` in `Hdd1:\`, or in `Usb0:\` when there is no hard
drive. A reference copy is in `CooldownXbox360\CooldownXbox360.ini`. Files written by older versions are
upgraded automatically: settings still at the old defaults take the new ones, and customised values are kept.

| Key | Default | Range | Description |
|---|---|---|---|
| `TargetTemp` | 50 | 20–90 | Target temperature (°C) for both CPU and GPU. A running console's GPU rarely drops below ~45–50 °C |
| `FanSpeed` | 100 | 30–100 | Forced fan speed (%) |
| `Timeout` | 120 | 10–600 | Maximum cooling time (s) before powering off anyway |
| `NotifyInterval` | 5 | 1–60 | Seconds between progress notifications (only used if the dialog cannot be updated) |
| `GuideButtonId` | `btnXamShutdown` | — | XUI id of the guide button used for the entry (see below) |
| `CloseGuideOnSelect` | 1 | 0/1 | Close the guide after selecting the entry |
| `ComboEnabled` | 1 | 0/1 | LB + RB + BACK held for 2 s also starts the cooldown |
| `Log` | 0 | 0/1 | Write `CooldownXbox360.log` next to the ini |
| `DumpHudScenes` | 0 | 0/1 | Log the element tree of every guide scene (slows the guide down; debugging only) |
| `DumpGuideLayout` | 0 | 0/1 | Log position, visibility and navigation of the guide buttons (debugging only) |
| `ConfigVersion` | 2 | — | File format version. Do not change it |

Independently of `Log`, every boot writes a short trace to `CooldownXbox360.boot.txt`, next to the ini.

### How it integrates with the Guide

The Guide's scenes live in `xam.xex`. The plugin places inline detours on these XUI functions:

| Function | Ordinal | Purpose |
|---|---|---|
| `XuiSceneCreate` | `0x357` | Finds the entry button when a guide scene is built, shows and positions it |
| `XuiSendMessage` | `0x35F` | Replaces the caption (`XM_GET_SOURCE_TEXT`), starts the cooldown on `XM_PRESS`, keeps the button visible |
| `XuiTextElementSetText` | `0x363` | Keeps the guide from restoring the original caption; finds the dialog's text element |
| `XuiProcessInput` | `0x349` | Closes the guide after a selection |
| `XuiTimersRun` | `0x365` | Runs once per UI frame: updates the dialog text and re-checks the entry position |

- **The entry.** By default it is `btnXamShutdown`, a spare button that retail consoles keep hidden in the
  Settings tab. The plugin shows it and keeps it one row below the lowest visible button, because XAM
  rearranges the column (for example it hides the Kinect button). Setting `GuideButtonId=btnFamilySettings`
  replaces "Family Settings" instead; a visible button is never moved.
- **Coexisting with other plugins.** If another plugin (for example ReLive) has already hooked one of these
  functions with an absolute jump, the plugin chains to that hook instead of breaking it.

### Source files

| File | Contents |
|---|---|
| `CooldownXbox360.cpp` | `DllMain`, the plugin's system thread, button combo |
| `Cooldown.cpp` | Cooldown and power-off sequence |
| `Dialog.cpp` | Modal progress dialog (`XamShowMessageBoxUI`), B cancels |
| `HudHook.cpp` | Guide integration: entry, caption, placement, dialog text |
| `Hooking.cpp` | Export resolution and inline detours (with chaining to existing hooks) |
| `Smc.cpp` | Temperatures, fans and power off through the SMC |
| `Config.cpp` | `Hdd1:`/`Usb0:` mounting, ini read/write and upgrade |
| `Lang.cpp` | Spanish and English texts |
| `Notify.cpp` | Notifications (`XNotifyQueueUI`) |
| `Log.cpp` | Debug output, optional log and boot trace |
| `Kernel.h` | `xboxkrnl` declarations missing from the SDK |
| `xex.xml` | ImageXex settings: `sysdll`, base address, compression |

### Known limitations

- Tested only on one Jasper and one Xenon, with dashboard 17559.
- A running console cannot cool down to room temperature: the GPU usually stays around 45–50 °C.
- On cancel the fans are handed back to the SMC's automatic control. Check on your console that they slow down again.
- With a Kinect connected and a profile signed in, the Settings column has one more button, and the entry
  may not fit inside the panel.
- Slim boards are not detected or supported.

---

## Español

### Qué hace

En la pestaña **Configuración** de la Guía aparece una opción nueva, **"Enfriar y apagar consola"**,
justo debajo de "Apagar consola". No sustituye ninguna opción existente. Al elegirla:

1. Fuerza los dos ventiladores (canal CPU `0x94` y canal GPU `0x89` del SMC) a `FanSpeed` (100 % por defecto).
2. Abre un cuadro de diálogo modal con la temperatura de CPU y GPU y una cuenta atrás, que se actualizan cada
   segundo. Mientras está abierto, el dashboard y los juegos no reciben el mando.
3. **B** (o el botón *Cancelar*) aborta el proceso: los ventiladores vuelven al control automático y la
   consola sigue encendida.
4. Cuando la CPU **y** la GPU están en `TargetTemp` (50 °C) o menos, o pasado `Timeout` (120 s), la consola
   se apaga.

Los textos salen en español si el idioma de la consola es español, y en inglés en cualquier otro caso.
Mantener **LB + RB + BACK** durante 2 segundos también inicia el enfriamiento.

### Compatibilidad

| Probado en | |
|---|---|
| Placas | Jasper, Xenon |
| Dashboard | 17559 |
| DashLaunch | 3.21 |
| Otros plugins | Aurora (con Nova), ReLive |

Zephyr y Falcon deberían funcionar (mismos canales de ventilador), pero no están probadas. Las Slim no
están soportadas. Las funciones de XAM se resuelven por ordinal de exportación, y la disposición de la
guía se midió en el dashboard 17559.

### Compilar

- Visual Studio 2010 con el Xbox 360 SDK (XDK).
- Abre `CooldownXbox360.sln`, plataforma `Xbox 360`, configuración `Release`.
- Resultado: `CooldownXbox360\Release\CooldownXbox360.xex`.

Desde la línea de comandos:

```
C:\Windows\Microsoft.NET\Framework\v4.0.30319\MSBuild.exe CooldownXbox360.sln /p:Configuration=Release "/p:Platform=Xbox 360"
```

`CooldownXbox360\xex.xml` genera el módulo como DLL de sistema (`sysdll`) cargada en `0x81D00000`. Sin esa
dirección base, imagexex elige una que se solapa con el kernel y el plugin no llega a cargarse, sin dar error.

### Instalar

1. Copia `CooldownXbox360.xex` a la consola, por ejemplo a `Hdd:\Plugins\CooldownXbox360.xex`.
2. En el `launch.ini` de DashLaunch, añádelo a una ranura libre de la sección `[Plugins]`:
   `plugin3 = Hdd:\Plugins\CooldownXbox360.xex`
3. Reinicia la consola. A los 20 segundos aproximadamente aparece la notificación "CooldownXbox360 activo".

**Si la consola no arranca bien**, borra o renombra el `.xex` desde Aurora, por FTP o quitando el disco
duro (así DashLaunch no encuentra `launch.ini`). DashLaunch salta los plugins que no encuentra.
Haz una copia de tu `launch.ini` antes de editarlo.

### Configuración

En el primer arranque el plugin crea `CooldownXbox360.ini` en `Hdd1:\`, o en `Usb0:\` si no hay disco duro.
Hay una copia de referencia en `CooldownXbox360\CooldownXbox360.ini`. Los ficheros de versiones anteriores
se actualizan solos: los valores que seguían en el valor por defecto antiguo pasan al nuevo y los
personalizados se conservan.

| Clave | Por defecto | Rango | Descripción |
|---|---|---|---|
| `TargetTemp` | 50 | 20–90 | Temperatura objetivo (°C) para CPU y GPU. Con la consola encendida la GPU rara vez baja de ~45–50 °C |
| `FanSpeed` | 100 | 30–100 | Velocidad forzada de los ventiladores (%) |
| `Timeout` | 120 | 10–600 | Tiempo máximo de enfriamiento (s); al agotarse se apaga igualmente |
| `NotifyInterval` | 5 | 1–60 | Segundos entre notificaciones de progreso (solo si el diálogo no se puede actualizar) |
| `GuideButtonId` | `btnXamShutdown` | — | Id XUI del botón de la guía que se usa para la opción (ver abajo) |
| `CloseGuideOnSelect` | 1 | 0/1 | Cierra la guía tras elegir la opción |
| `ComboEnabled` | 1 | 0/1 | LB + RB + BACK mantenidos 2 s también inician el enfriamiento |
| `Log` | 0 | 0/1 | Escribe `CooldownXbox360.log` junto al ini |
| `DumpHudScenes` | 0 | 0/1 | Vuelca al log el árbol de cada escena de la guía (ralentiza la guía; solo para depurar) |
| `DumpGuideLayout` | 0 | 0/1 | Vuelca al log la posición, visibilidad y navegación de los botones de la guía (solo para depurar) |
| `ConfigVersion` | 2 | — | Versión del formato del fichero. No la cambies |

Aunque `Log` esté desactivado, cada arranque escribe una traza breve en `CooldownXbox360.boot.txt`, junto al ini.

### Cómo se integra en la Guía

Las escenas de la Guía están en `xam.xex`. El plugin coloca desvíos (*inline detours*) en estas funciones XUI:

| Función | Ordinal | Para qué |
|---|---|---|
| `XuiSceneCreate` | `0x357` | Localiza el botón de la opción al crearse una escena de la guía, lo muestra y lo coloca |
| `XuiSendMessage` | `0x35F` | Sustituye el texto (`XM_GET_SOURCE_TEXT`), inicia el enfriamiento con `XM_PRESS` y mantiene el botón visible |
| `XuiTextElementSetText` | `0x363` | Impide que la guía restaure el texto original; localiza el texto del diálogo |
| `XuiProcessInput` | `0x349` | Cierra la guía tras elegir la opción |
| `XuiTimersRun` | `0x365` | Se ejecuta una vez por fotograma de la interfaz: actualiza el diálogo y revisa la posición de la opción |

- **La opción.** Por defecto es `btnXamShutdown`, un botón de reserva que las consolas retail tienen oculto
  en la pestaña Configuración. El plugin lo muestra y lo mantiene una fila por debajo del último botón
  visible, porque XAM reordena la columna (por ejemplo, oculta el botón de Kinect). Con
  `GuideButtonId=btnFamilySettings` sustituye a "Control parental"; un botón visible nunca se mueve.
- **Convivencia con otros plugins.** Si otro plugin (por ejemplo ReLive) ya ha enganchado alguna de estas
  funciones con un salto absoluto, el plugin se encadena a ese gancho en lugar de romperlo.

### Ficheros

| Fichero | Contenido |
|---|---|
| `CooldownXbox360.cpp` | `DllMain`, hilo de sistema del plugin, combinación de botones |
| `Cooldown.cpp` | Secuencia de enfriamiento y apagado |
| `Dialog.cpp` | Diálogo modal de progreso (`XamShowMessageBoxUI`); B cancela |
| `HudHook.cpp` | Integración en la guía: opción, texto, colocación y texto del diálogo |
| `Hooking.cpp` | Resolución de exportaciones y desvíos (con encadenamiento a ganchos existentes) |
| `Smc.cpp` | Temperaturas, ventiladores y apagado a través del SMC |
| `Config.cpp` | Montaje de `Hdd1:`/`Usb0:`, lectura, escritura y actualización del ini |
| `Lang.cpp` | Textos en español e inglés |
| `Notify.cpp` | Notificaciones (`XNotifyQueueUI`) |
| `Log.cpp` | Salida de depuración, log opcional y traza de arranque |
| `Kernel.h` | Declaraciones de `xboxkrnl` que no incluye el SDK |
| `xex.xml` | Configuración de ImageXex: `sysdll`, dirección base y compresión |

### Limitaciones conocidas

- Probado solo en una Jasper y una Xenon, con el dashboard 17559.
- Con la consola encendida no se puede enfriar hasta la temperatura ambiente: la GPU suele quedarse en torno a 45–50 °C.
- Al cancelar, los ventiladores vuelven al control automático del SMC. Comprueba en tu consola que bajan de vueltas.
- Con Kinect conectado y un perfil con sesión iniciada, la columna de Configuración tiene un botón más y la
  opción podría no caber dentro del panel.
- No detecta ni soporta las placas Slim.
