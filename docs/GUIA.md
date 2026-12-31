# Guía de Drain

Drain corre en Windows 11 x64. Es un solo ejecutable, funciona sin conexión y no pide permisos de administrador.

## Abrir

1. Copiá `drain.exe` a una carpeta fija y abrilo.
2. Elegí las carpetas que querés medir. Las sugeridas vienen sin marcar.
3. Tocá «Analizar ahora».

Drain queda en la bandeja. Si no ves el icono, está en la flecha de iconos ocultos.

- Clic: abre o cierra el panel.
- Clic derecho: analizar, ajustes y salir.
- F5: analizar otra vez.
- Escape: volver un paso o cerrar el panel.

El ejecutable no está firmado. Si lo bajaste de internet, SmartScreen puede avisarte. Compará su SHA-256 con el de `SHA256SUMS.txt`.

## Qué significa cada resultado

- **Regenerable:** la herramienta lo vuelve a crear y Drain reconoce cada archivo de la carpeta. Se puede mover a cuarentena.
- **Revisar:** es una salida de compilación, una dependencia o una caché que Drain mide y no toca.
- **Protegido:** sesiones, configuración, ejecutables o copias de trabajo. Drain solo muestra el tamaño.

Esta versión mueve dos tipos de carpeta: la caché incremental de Cargo (`target\debug\incremental` y `target\release\incremental`) y la caché de webpack de Next.js (`.next\cache\webpack`). Si adentro hay algo que Drain no reconoce, un archivo versionado en Git, un enlace o cambios de los últimos diez minutos, la carpeta queda en «Revisar».

La variación compara dos análisis completos de las mismas carpetas. Con uno solo, Drain dice «Primera medición».

## Cuarentena

Mover a cuarentena no libera espacio. La carpeta cambia de lugar en el mismo disco y se puede restaurar aunque reinicies.

- **Restaurar** la devuelve a su lugar. Si ya existe otra carpeta ahí, Drain no la toca y ofrece restaurar al lado.
- **Vaciar** borra lo que elijas, de forma permanente. Pide una revisión y una confirmación aparte. Recién ahí sube «Espacio liberado».

Drain nunca vacía la cuarentena por su cuenta.

## Excluir

Desde el detalle de una fila, «Excluir» la saca de los análisis. En Ajustes, «Excluir una carpeta» sirve para cualquier otra. Se vuelve a incluir con la cruz.

## Datos guardados

Todo está en `%LOCALAPPDATA%\Drain`: carpetas elegidas, tamaños de los últimos 30 días y registro de la cuarentena. En los demás discos, la cuarentena está en `.drain-quarantine`, en la raíz del disco. Drain no guarda contenido de archivos ni de conversaciones.

Si `estado.json` se daña, Drain recupera la copia anterior o empieza de nuevo y conserva el archivo dañado. La cuarentena tiene su propio registro.

## Desinstalar

1. Restaurá o vaciá lo que tengas en cuarentena.
2. En Ajustes, apagá «Abrir Drain al iniciar Windows».
3. Salí desde el menú de la bandeja.
4. Borrá `drain.exe`, `%LOCALAPPDATA%\Drain` y las carpetas `.drain-quarantine` vacías.

Si borrás los datos con carpetas en cuarentena, las perdés.

## Probar sin riesgo

`tools\demo.ps1` crea un perfil ficticio. Con `--home`, Drain no mira las carpetas de tu cuenta. Con `--data`, usa otro registro y otra instancia. El script necesita que tu equipo permita ejecutar scripts de PowerShell.

```powershell
.\tools\demo.ps1 -Root D:\drain-demo
.\drain.exe --data D:\drain-demo\datos --home D:\drain-demo\casa
```

El perfil reserva cerca de 6 GB reales. Con `-Scale 0.1` ocupa la décima parte. Para terminar, salí de Drain y borrá `D:\drain-demo`.

## Límites de esta versión

- Cada análisis recorre las carpetas completas. No escucha cambios del disco.
- No sigue enlaces simbólicos ni junctions, y no admite unidades de red.
- El tamaño de carpetas con enlaces duros compartidos es aproximado. La parte compartida no se cuenta como recuperable.
- El modo sin conexión de tus herramientas no se comprueba: vaciar una caché puede obligarte a descargar o compilar de nuevo.
