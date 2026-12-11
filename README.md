# UpTime

Trackea cuánto tiempo real llevas usando tu máquina Arch: por día, por
mes, tus días más productivos, tu mejor racha, cuántos días no la
prendiste, y más. Corre en segundo plano desde el arranque hasta el
apagado, y **no pierde tiempo ni en apagones o reinicios forzados**:
si el sistema se cae sin avisar, al siguiente arranque recupera la
sesión perdida.

Escrito en C puro, sin dependencias más allá de `glibc` y `systemd`.

## ¿Qué es exactamente?

Son dos programas pequeños:

- **`tracker`**: un demonio (corre como servicio de `systemd`) que se
  queda vivo mientras el equipo está prendido. Cada 30 segundos
  escribe la hora actual en un archivo ("heartbeat"). Cuando apagas o
  reinicias limpio, `systemd` le manda `SIGTERM` y cierra la sesión
  con la hora exacta. Si el equipo se cae de golpe (corte de luz,
  kernel panic, apagado forzado), ese heartbeat queda en disco, y en
  el siguiente arranque `tracker` lo usa para cerrar la sesión
  anterior como si hubiera sido un cierre normal, en vez de perderla.

- **`UpTime`**: el comando que lees tú. Lee todo el historial
  guardado (y, si el tracker sigue corriendo, también suma la sesión
  **en curso** para que el reporte nunca esté corto) y calcula:
  - Tiempo total registrado
  - Desglose día por día
  - Top 5 días más productivos y el día que más usaste la máquina
  - Resumen por mes, y cuál mes usaste más y cuál menos
  - Mejor racha de días consecutivos de uso
  - Cuántos días, desde que empezaste a trackear, no prendiste el equipo

## Cómo funciona por dentro

```
/opt/UpTime/
├── bin/
│   └── tracker            <- binario del demonio
├── state/
│   ├── current_session     <- epoch de inicio de la sesión activa
│   └── heartbeat           <- epoch del último "sigo vivo"
└── sessions.log             <- historial: una línea "inicio,fin" por sesión
```

`sessions.log` es texto plano (`epoch_inicio,epoch_fin` por línea), así
que si algún día quieres graficarlo o procesarlo con otra herramienta,
no necesitas tocar el código.

### Sobre la precisión ante un crash

El heartbeat se escribe cada 30 segundos (`INTERVAL` en
`src/tracker.c`). Si el equipo se cae de golpe, lo máximo que se puede
perder es ese intervalo. Si quieres más precisión a costa de un poco
más de escrituras a disco, baja el valor de `INTERVAL` antes de
compilar.

### Supuestos y límites conocidos

- Si **suspendes** el equipo (no lo apagas), el tiempo sigue
  contando como "encendido" hasta que lo apagas de verdad — no
  pausa durante el suspend/sleep.
- El **mes actual** casi siempre va a salir como "mes menos usado"
  simplemente porque está incompleto frente a los meses ya
  terminados. No es que lo hayas usado poco.
- El día se parte en el huso horario local del sistema (usa
  `localtime`), así que una sesión que cruza la medianoche se reparte
  entre ambos días correctamente.

## Requisitos

- Arch Linux (o cualquier distro con `systemd`)
- `gcc` y `make` (están en el grupo `base-devel`)

```bash
sudo pacman -S --needed base-devel
```

## Instalación

```bash
git clone <esta-url-del-repo>
cd UpTime
sudo make install
```

Esto compila los dos binarios, los copia a:

| Qué | Dónde |
|---|---|
| Demonio | `/opt/UpTime/bin/tracker` |
| Comando de reporte | `/usr/local/bin/UpTime` |
| Unidad de systemd | `/etc/systemd/system/uptime-tracker.service` |
| Historial | `/opt/UpTime/sessions.log` |

y activa el servicio con `systemctl enable --now`, así que desde ese
momento ya está trackeando y va a seguir activo en cada arranque.

## Uso

```bash
UpTime
```

Y te imprime el reporte completo. Al principio solo vas a ver la
sesión actual; conforme pasen los días/apagones vas a ir viendo el
historial, la racha, los meses, etc.

### Colores

La salida trae colores ANSI: verde/amarillo/rojo según qué tan fuerte
fue un día o un mes comparado contra tu mejor día/mes, y
oro/plata/bronce para el top 3 de días más productivos.

Se activan solos si estás en una terminal, y se desactivan solos si
rediriges la salida a un archivo o un pipe (para no llenarlo de
códigos raros). También puedes forzarlo:

```bash
UpTime --color      # fuerza colores aunque no sea una terminal
UpTime --no-color   # los quita aunque sí sea una terminal
```

O respeta la variable de entorno estándar `NO_COLOR` si la tienes
configurada globalmente.

Para confirmar que el servicio está corriendo:

```bash
systemctl status uptime-tracker.service
```

## Desinstalar

```bash
sudo make uninstall
```

Esto apaga y desactiva el servicio y borra los binarios. **Tu
historial en `/opt/UpTime/sessions.log` se conserva** por si quieres
tus datos o vuelves a instalar después. Si de verdad quieres borrar
todo:

```bash
sudo rm -rf /opt/UpTime
```

## Compilar sin instalar

```bash
make        # genera ./tracker y ./UpTime en la carpeta actual
make clean  # borra los binarios compilados
```

## Estructura del repo

```
.
├── src/
│   ├── tracker.c     <- demonio que registra las sesiones
│   └── report.c      <- genera el comando `UpTime`
├── systemd/
│   └── uptime-tracker.service
├── Makefile
└── README.md
```

## Licencia

MIT — úsalo, modifícalo, lo que quieras.
