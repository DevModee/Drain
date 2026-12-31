# Guía de Drain

Drain corre en Windows 11 x64. Es un solo ejecutable, funciona sin conexión y no pide permisos de administrador. [English guide](GUIDE.md).

## Abrir

Copiá `drain.exe` a una carpeta fija y abrilo. La primera vez busca proyectos en todos los discos locales y los mide. Puede tardar unos minutos: podés cerrar el panel, y Drain te avisa desde la bandeja cuando termina.

Drain abre en inglés. Para verlo en español, entrá a Settings (el engranaje) y elegí Español.

Si no ves el icono, está en la flecha de iconos ocultos.

- Clic: abre o cierra el panel.
- Clic derecho: buscar, ajustes y salir.
- F5: medir otra vez.
- Escape: volver un paso o cerrar el panel.

El ejecutable no está firmado. Si lo bajaste de internet, SmartScreen puede avisarte. Compará su SHA-256 con el de `SHA256SUMS.txt`.

## Elegir qué limpiar

**Para limpiar** muestra lo que se puede sacar, agrupado por proyecto. Nada viene marcado. «Sin cambios hace más de 30 días» marca solo los proyectos que dejaste quietos hace un mes. Tocar un disco o un tipo filtra la lista. Tocar un proyecto muestra sus partes, la evidencia y la ruta exacta.

| Herramienta | Qué ofrece Drain |
| --- | --- |
| Rust | `incremental`, `deps` y `build` dentro de `target`. Tus ejecutables quedan. |
| Next.js | Las cachés de webpack y de Turbopack |
| Node.js | `node_modules`, solo con un `package.json` y un archivo de bloqueo al lado |
| npm | Los paquetes descargados (`_cacache`) |
| Gradle | `build\intermediates` y la carpeta `.gradle` del proyecto. Tus APK quedan. |
| .NET | `obj` |

El resto solo se mide y aparece en **Todo**: ejecutables, salidas de compilación, entornos de Python, perfiles de agentes, sesiones, configuración y copias de trabajo.

Una carpeta también queda bloqueada si Drain encuentra un archivo que la herramienta no crea, algo versionado en Git, un enlace a otro lugar o cambios de los últimos diez minutos. El detalle dice cuál fue el motivo.

**Creció** compara dos mediciones completas de las mismas carpetas, así que necesita una segunda medición.

## Limpiar y liberar

Son dos pasos:

1. Las carpetas pasan a una cuarentena en el mismo disco. Todavía no se libera espacio y las podés devolver.
2. «Liberar» las borra para siempre, con una segunda confirmación. No pasan por la papelera.

Podés parar en el primer paso y decidir días después, desde la cuarentena que está abajo en el panel. Restaurar nunca pisa nada: si hay una carpeta nueva en ese lugar, Drain ofrece restaurar al lado. Drain nunca vacía la cuarentena por su cuenta.

Después de limpiar, la próxima compilación tarda más. Si sacaste dependencias, reinstalalas antes de volver a usar el proyecto.

## Carpetas

En Ajustes está dónde busca Drain. Podés agregar una carpeta, o quitar una para que no vuelva a aparecer. «No mostrar más», en el detalle de un resultado, oculta esa carpeta hasta que la saques de la lista de ocultas.

## Datos guardados

Todo está en `%LOCALAPPDATA%\Drain`: la lista de carpetas, los tamaños de los últimos 30 días y el registro de la cuarentena. En los demás discos, la cuarentena es `.drain-quarantine`, en la raíz del disco. Drain no guarda contenido de archivos ni de conversaciones.

Si `state.json` se daña, Drain recupera la copia anterior o empieza de nuevo y conserva el archivo dañado. La cuarentena tiene su propio registro.

## Desinstalar

1. Restaurá o borrá lo que tengas en cuarentena.
2. En Ajustes, apagá «Abrir Drain al iniciar Windows».
3. Salí desde el menú de la bandeja.
4. Borrá `drain.exe`, `%LOCALAPPDATA%\Drain` y las carpetas `.drain-quarantine` vacías.

Si borrás los datos con carpetas en cuarentena, las perdés.

## Probar sin riesgo

`tools\demo.ps1` crea un perfil ficticio. Con `--home`, Drain no mira tus discos ni tu cuenta. Con `--data`, usa otro registro. Tu equipo tiene que permitir scripts de PowerShell.

```powershell
.\tools\demo.ps1 -Root D:\drain-demo
.\drain.exe --data D:\drain-demo\data --home D:\drain-demo\home
```

Ocupa cerca de 7 GB reales, o la décima parte con `-Scale 0.1`. Para terminar, salí de Drain y borrá `D:\drain-demo`.

## Límites actuales

- Cada medición recorre las carpetas completas. Drain no vigila los cambios del disco.
- No sigue enlaces simbólicos ni junctions, y no admite unidades de red.
- El tamaño es aproximado en carpetas con enlaces duros compartidos. La parte compartida no se cuenta como recuperable.
- Drain no comprueba si tus herramientas pueden trabajar sin conexión. Sacá dependencias cuando tengas internet.
