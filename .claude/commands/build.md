---
description: Compila el plugin CooldownXbox360 (.xex) con MSBuild y el Xbox 360 SDK
argument-hint: "[Release|Debug|Release_LTCG|Profile|Profile_FastCap|CodeAnalysis|all] [rebuild]"
allowed-tools: PowerShell, Read, Grep
---

Compila el plugin CooldownXbox360 para Xbox 360.

Argumentos recibidos: `$ARGUMENTS`

## Interpretación de argumentos

- Primer argumento: configuración. Por defecto `Release`. Valores válidos: `Release`, `Debug`,
  `Release_LTCG`, `Profile`, `Profile_FastCap`, `CodeAnalysis`. `all` compila `Release` y `Debug`.
  Acepta mayúsculas/minúsculas indistintamente; si el valor no es válido, dilo y no compiles.
- Si aparece `rebuild`, usa el destino `Rebuild`; si no, `Build`.

## Pasos

1. Comprueba que existen `$env:XEDK` y
   `C:\Windows\Microsoft.NET\Framework\v4.0.30319\MSBuild.exe`. Si falta alguno, informa y para.
2. Por cada configuración, ejecuta con la herramienta PowerShell (timeout 300000 ms):

   ```powershell
   & "C:\Windows\Microsoft.NET\Framework\v4.0.30319\MSBuild.exe" "<raíz del proyecto>\CooldownXbox360.sln" /t:<Build|Rebuild> /p:Configuration=<Config> "/p:Platform=Xbox 360" /v:minimal /nologo
   ```

   donde `<raíz del proyecto>` es el directorio de trabajo actual (donde está `CooldownXbox360.sln`).
3. Si la compilación falla:
   - Muestra los errores (`error C`, `error LNK`, `IMAGEXEX : error IM`) con `fichero:línea`.
   - Para errores de C/C++, lee el fichero afectado y propone la corrección, pero **no edites nada
     sin que el usuario lo pida**.
   - `IM1038` / `IM1067` vienen de la dirección base en `CooldownXbox360\xex.xml` o en el enlazador:
     con `<sysdll/>` solo se aceptan direcciones entre `0x80000000` y `0x81FFFFFF`.
4. Si la compilación termina bien, lista el resultado con ruta completa, tamaño y fecha:
   `CooldownXbox360\<Config>\CooldownXbox360.xex`. Indica también si hubo warnings.

## Resumen final

Responde en castellano con una tabla corta: configuración, resultado (OK/ERROR), ruta del `.xex`,
tamaño y número de warnings. Recuerda en una línea que para instalarlo hay que copiar el `.xex` a la
consola y referenciarlo en `launch.ini` de DashLaunch (ver `README.md`).
