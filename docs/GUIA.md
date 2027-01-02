# Guía de Drain

Drain corre en Windows 11 x64, macOS 15 o posterior con Apple Silicon y Linux x86_64. Funciona sin conexión y no pide permisos de administrador. [English guide](GUIDE.md).

## Abrir

- Windows: copiá `drain.exe` a una carpeta fija y abrilo.
- macOS: mové Drain a Aplicaciones y abrilo. Queda en la barra de menús.
- Linux: ejecutá `./install.sh` y abrí Drain desde el menú de aplicaciones.
- Sin la app de la bandeja: mirá [En la terminal](#en-la-terminal).

La primera vez busca proyectos en todos los discos locales y los mide. Puede tardar unos minutos: podés cerrar el panel, y Drain te avisa desde la bandeja cuando termina.

Drain abre en inglés. Para verlo en español, entrá a Settings (el engranaje) y elegí Español.

Si no ves el icono en Windows, está en la flecha de iconos ocultos. En Linux, GNOME necesita la extensión AppIndicator. Sin bandeja, abrí Drain otra vez para ver el panel.

- Clic: abre o cierra el panel.
- Clic derecho: buscar, ajustes y salir.
- F5: medir otra vez.
- Escape: volver un paso o cerrar el panel.

Las descargas no están firmadas con un certificado pago, así que SmartScreen en Windows y Gatekeeper en macOS avisan la primera vez. Compará el SHA-256 con el de `SHA256SUMS.txt`, o compilá Drain vos.

## Elegir qué limpiar

**Para limpiar** muestra lo que se puede sacar, agrupado por proyecto. Nada viene marcado. «Sin cambios hace más de 30 días» marca solo los proyectos que dejaste quietos hace un mes: sin cambios en el proyecto ni en su primer nivel de carpetas, en lo que compila, ni actividad de Git. Tocar un disco o un tipo filtra la lista. Tocar un proyecto muestra sus partes, la evidencia y la ruta exacta.

| Herramienta | Qué ofrece Drain |
| --- | --- |
| Rust | `incremental`, `deps` y `build` dentro de `target`. Tus ejecutables quedan. |
| Next.js | Las cachés de webpack y de Turbopack |
| Node.js | `node_modules`, solo con un `package.json` y un archivo de bloqueo al lado |
| Gradle | `build/intermediates` y la carpeta `.gradle` del proyecto. Tus APK quedan. |
| .NET | `obj` |
| Xcode | Los datos derivados de cada proyecto |
| npm, pip, uv, NuGet, Go, CocoaPods | Los paquetes descargados, y la caché de compilación de Go |
| Cargo | `registry/src` y `registry/cache` |
| Gradle, para todos los proyectos | `caches`, y cada versión de `wrapper/dists` |
| Playwright | Cada versión de los navegadores |
| Hugging Face | Cada modelo y dataset de su caché |

**Modelos.** Los de Hugging Face se pueden limpiar de a uno. «Marcar todo» y «Sin cambios hace más de 30 días» no los incluyen, salvo que filtres por Hugging Face: tardan en volver a descargarse y su fecha es la de la descarga, no la del último uso. Los modelos de Ollama comparten archivos y los de LM Studio pueden estar copiados a mano, así que Drain muestra sus nombres y tamaños en **Todo** y se quitan desde cada programa.

**Cachés en otro lugar.** Si moviste una caché, Drain sigue `CARGO_HOME`, `GRADLE_USER_HOME`, `NUGET_PACKAGES`, `GOMODCACHE`, `GOPATH`, `GOCACHE`, `UV_CACHE_DIR`, `PLAYWRIGHT_BROWSERS_PATH`, `PIP_CACHE_DIR`, `npm_config_cache`, `HF_HOME`, `HF_HUB_CACHE` y `OLLAMA_MODELS`. No lee los archivos de configuración de esas herramientas. En macOS y Linux, un programa abierto desde el escritorio puede no ver las variables de tu terminal.

El resto solo se mide y aparece en **Todo**: ejecutables, salidas de compilación, entornos de Python, perfiles de agentes, sesiones, configuración y copias de trabajo.

Una carpeta también queda bloqueada si Drain encuentra un archivo que la herramienta no crea, algo versionado en Git, un enlace donde la herramienta no los crea o cambios de los últimos diez minutos. El detalle dice cuál fue el motivo.

**Proyectos viejos.** Cuando los proyectos que dejaste hace 30 días suman más de 1 GB, un aviso te dice cuánto ocupan, una vez por semana como mucho. Nunca limpia nada. Se apaga en Ajustes, en «Avisar si hay proyectos viejos».

**Creció** compara dos mediciones completas de las mismas carpetas, así que necesita una segunda medición.

## Limpiar y liberar

Son dos pasos:

1. Las carpetas pasan a una cuarentena en el mismo disco. Todavía no se libera espacio y las podés devolver.
2. «Liberar» las borra para siempre, con una segunda confirmación. No pasan por la papelera.

Podés parar en el primer paso y decidir días después, desde la cuarentena que está abajo en el panel. Restaurar nunca pisa nada: si hay una carpeta nueva en ese lugar, Drain ofrece restaurar al lado. Drain nunca vacía la cuarentena por su cuenta.

Los dos pasos siguen si cerrás el panel. El icono de la bandeja dice cuánto falta y un aviso te cuenta cuando termina. **Frenar** termina la carpeta actual y deja las demás como estaban.

Después de limpiar, la próxima compilación tarda más. Si sacaste dependencias, reinstalalas antes de volver a usar el proyecto.

## Programas que quedan en memoria

Por ahora solo en Windows. Los servidores de desarrollo, los servidores MCP, los navegadores de prueba y los compiladores pueden seguir abiertos cuando la terminal o el agente que los abrió ya no está. La pestaña **Memoria** los muestra con su proyecto, su antigüedad y la RAM que ocupan.

- **Quedaron colgados**: el programa que los abrió ya no está, no tienen ventana, nadie está conectado a ellos y llevan más de dos minutos abiertos.
- **Sin certeza**: se abrieron desde Git Bash, que no dice quién los usa. Fijate antes de cerrarlos.
- **En uso**: alguien los tiene abiertos. Drain dice quién y no deja cerrarlos.

Nada viene marcado y Drain nunca cierra nada solo. Cerrar pide confirmación, es inmediato y no se puede deshacer: lo que el programa no haya guardado se pierde. Justo antes de cerrar cada uno, Drain revisa que siga siendo el mismo programa y que siga colgado.

Drain solo mira herramientas de desarrollo conocidas. Tu navegador, tu editor, tus agentes y tus programas instalados no aparecen en la lista, aunque ocupen mucha memoria. Para saber de qué proyecto es un programa, Drain lee su línea de comandos, y nunca la muestra ni la guarda.

Si querés que te avise, prendé «Avisar si quedan programas en memoria» en Ajustes. Viene apagado, avisa desde 1 GB y como mucho una vez por día.

## Novedades

Después de actualizar, Drain se abre una vez en lo que cambió. Podés volver a verlo desde el menú de la bandeja o desde Ajustes, y las flechas cambian de versión.

## En la terminal

`drain-cli` hace lo mismo sin la app de la bandeja.

- Windows: descargá `drain-cli.exe`. Ejecutá `.\drain-cli` desde su carpeta, o agregá esa carpeta al `PATH`.
- macOS: está dentro de la app. Para llamarlo desde cualquier lado: `sudo ln -s /Applications/Drain.app/Contents/MacOS/drain-cli /usr/local/bin/drain-cli`.
- Linux: `install.sh` lo deja en `~/.local/bin`.

Sin comando abre una pantalla con la lista. Las flechas mueven, espacio marca, enter abre un proyecto, `o` marca los viejos, `c` limpia, `h` muestra la cuarentena, `4` los programas en memoria, `w` las novedades, `?` muestra todas las teclas y `q` cierra. Limpiar muestra antes una revisión, y borrar para siempre pide espacio y después enter.

| Comando | Qué hace |
| --- | --- |
| `scan` | Busca qué se puede limpiar |
| `status` | Resumen de la última medición |
| `list [QUÉ]` | Lo que se puede limpiar, de mayor a menor. `--all` suma lo que solo se mide |
| `clean QUÉ` | Lo pasa a cuarentena |
| `held` | Lo que está en cuarentena |
| `restore QUÉ` | Lo devuelve. `--aside` lo deja al lado de la carpeta que ocupó su lugar |
| `free QUÉ` | Lo borra de la cuarentena para siempre |
| `ps` | Programas que quedaron en memoria, en Windows |
| `stop QUÉ` | Los cierra: un número de `ps`, un nombre, un proyecto o `--all` |
| `news` | Lo nuevo de esta versión. `--all` muestra todas |

QUÉ es un proyecto, una carpeta o un ID de la lista. También sirven `--all`, o `--tool Rust` para un solo tipo. `list` y `clean` aceptan además `--old`, para los proyectos sin tocar hace 30 días. `clean --all` no incluye los modelos, y `--old` tampoco. `stop --all` cierra solo los que quedaron colgados, no los dudosos.

**Scripts y agentes.** Con `--json` la respuesta es JSON, siempre en inglés, con tamaños en bytes y fechas en milisegundos desde 1970. Así es `list --json`, cortado a una carpeta:

```json
{
  "version": "0.5.0",
  "scanned_at": 1798846799000,
  "partial": false,
  "cleanable_bytes": 3693084672,
  "old_projects_bytes": 792723456,
  "old_projects": 3,
  "quarantine_bytes": 0,
  "freed_bytes": 0,
  "drives": [{ "name": "E:", "free_bytes": 112528207872, "total_bytes": 255983177728 }],
  "items": [
    {
      "id": "12-38f58ab2b227a2784f34b593",
      "project": "atlas",
      "tool": "Rust",
      "what": "Incremental cache",
      "category": "builds",
      "path": "E:\\Dev\\atlas\\target\\debug\\incremental",
      "bytes": 576716800,
      "last_used_at": 1798844719923,
      "cleanable": true,
      "note": ""
    }
  ]
}
```

`clean`, `free` y `stop` nunca corren en un script sin `--yes`. Sin eso, muestran lo que harían y terminan con código 3. Los otros códigos son 0 si salió bien, 1 si algo falló, 2 si no entiende el comando y 4 si otro Drain está trabajando.

La app de la bandeja y la terminal comparten la lista, los ajustes y la cuarentena. Mientras una mueve o borra carpetas, la otra espera un par de segundos y después te pide que pruebes otra vez.

## Carpetas

En Ajustes está dónde busca Drain. Podés agregar una carpeta, o quitar una para que no vuelva a aparecer. «No mostrar más», en el detalle de un resultado, oculta esa carpeta hasta que la saques de la lista de ocultas.

## Datos guardados

Todo está en `%LOCALAPPDATA%\Drain`, en `~/Library/Application Support/Drain` en macOS o en `~/.local/share/drain` en Linux: la lista de carpetas, los tamaños de los últimos 30 días y el registro de la cuarentena. En los demás discos, la cuarentena es `.drain-quarantine`, en la raíz del disco. Drain no guarda contenido de archivos ni de conversaciones.

Si `state.json` se daña, Drain recupera la copia anterior o empieza de nuevo y conserva el archivo dañado. La cuarentena tiene su propio registro.

## Desinstalar

1. Restaurá o borrá lo que tengas en cuarentena.
2. En Ajustes, apagá «Abrir Drain al iniciar sesión».
3. Salí desde el menú de la bandeja.
4. Borrá el programa, su carpeta de datos y las carpetas `.drain-quarantine` vacías.

Si borrás los datos con carpetas en cuarentena, las perdés.

## Probar sin riesgo

`tools\demo.ps1` crea un perfil ficticio. Con `--home`, Drain no mira tus discos ni tu cuenta. Con `--data`, usa otro registro. Tu equipo tiene que permitir scripts de PowerShell.

```powershell
.\tools\demo.ps1 -Root D:\drain-demo
.\drain.exe --data D:\drain-demo\data --home D:\drain-demo\home
```

Ocupa cerca de 10 GB reales, o la décima parte con `-Scale 0.1`. Para terminar, salí de Drain y borrá `D:\drain-demo`. En macOS y Linux usá `tools/demo.sh`, que ocupa cerca de 1 GB.

## Límites actuales

- Cada medición recorre las carpetas completas. Drain no vigila los cambios del disco.
- No sigue enlaces simbólicos ni junctions: al borrar una carpeta como `node_modules` se van sus enlaces y queda lo que apuntan. No admite unidades de red.
- En macOS y Linux, un archivo abierto no impide mover su carpeta, como sí pasa en Windows. Drain se guía por los diez minutos sin cambios y por el bloqueo de Cargo, así que cerrá antes el editor y los servidores de desarrollo.
- En APFS, Btrfs y otros sistemas que comparten bloques entre copias, limpiar puede liberar menos de lo que se muestra.
- En Linux con Wayland, el sistema decide dónde aparece el panel.
- Las versiones para macOS y Linux son experimentales.
- El tamaño es aproximado en carpetas con enlaces duros compartidos. La parte compartida no se cuenta como recuperable.
- Drain no comprueba si tus herramientas pueden trabajar sin conexión. Sacá dependencias cuando tengas internet.
