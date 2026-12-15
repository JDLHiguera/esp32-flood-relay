# Historial de cambios

Formato basado en [Keep a Changelog](https://keepachangelog.com/es-ES/1.1.0/) y
versionado [semántico](https://semver.org/lang/es/).

## [1.1.1] — 2026-12-15

Versión grabada en la placa (commit `5d4ba1a`).

### Añadido

- **Interfaz web propia**: el equipo levanta su red `FloodRelay-XXXX` (WPA2, portal
  cautivo) y sirve la página completa desde la flash, sin Internet ni recursos
  externos: estado en vivo, modo de la bomba, umbrales, tiempos, relés, calibración
  en sitio, copias de seguridad y valores de fábrica.
- **Dos relés configurables** (canales `IN1`/`IN2` del HL-52S): cada uno con su
  interruptor de habilitado, su pin y su polaridad. Los dos siguen la misma decisión
  de control (hay una sola sonda). Pines en la serigrafía de la placa: D4, D5, D13,
  D14, D16, D17, D18, D19, D21, D22, D23, D25, D26, D27, D32 y D33.
- **Tandas de achique con reintento**: al llegar al máximo encendida la bomba para,
  descansa al menos el mínimo apagada y vuelve a intentarlo si la sonda sigue mojada.
- **Telemetría separada**: la detección (`SECO` / `MOJADO` / `INVALIDA`) sale del
  latch de histéresis y no del estado de la máquina; el estado de la bomba lleva su
  motivo y, cuando aplica, por qué está retenida y cuánto falta para el reintento.
- **Exportar e importar la configuración** en un único documento JSON (versión 3),
  con resumen de cambios antes de aplicar y validación de todo o nada.
- **Calibración en sitio** desde la página o la consola serie, guardada en NVS.
- **Consola serie** de último recurso: estado, configuración, capturas de calibración,
  restauración de fábrica y ayuda.
- **Pines con la serigrafía de la placa** (`D26 (GPIO26)`) en los desplegables, la
  telemetría y los mensajes de error.
- **CI en GitHub Actions**: compilación para `esp32dev` y tests de host en cada push
  y PR a `main`.

### Cambiado

- **Valores de fábrica**: máximo encendida **5 s**, mínimo encendida **1 s**
  (antirrebote), mínimo apagada **300 s**. Perfil de tandas cortas y espaciadas
  (~1,7 % de ciclo de trabajo), pensado para una bomba que achica rápido.
- **Rango del máximo encendida** abierto a 1–3600 s (antes 10–3600 s).
- **El asentamiento deja de ser configurable**: son 5 s fijos como constante interna.
  Los bloqueos (`BLOQUEO SONDA`, `BLOQUEO CICLOS`) siguen exigiendo seco sostenido
  durante ese tiempo para rearmarse.
- **Documento de configuración a `schemaVersion` 3**; los archivos v1 y v2 se siguen
  importando, y lo que el archivo no trae (contraseña, calibración, relés) se conserva.
- La configuración en NVS tolera versiones anteriores: cada clave se lee con su valor
  de fábrica de reserva.

### Corregido

- **Los campos del formulario se podían editar**: el sondeo de cada segundo volvía a
  rellenar los inputs y pisaba lo que se estaba escribiendo (el valor «volvía al
  anterior» a cada tecla). Ahora la configuración sólo se repuebla al cargar, tras
  guardar, tras importar y tras restaurar de fábrica; el sondeo pinta sólo telemetría.
  Hay aviso de «cambios sin guardar» y botón de descartar.
- **Estado honesto tras el corte por máximo en forzado**: se publicaba «BOMBA ON» con
  la bomba parada y se anunciaba un «reintento en N s» que en modo forzado no ocurre.
- **Aviso falso de «sin configuración guardada»** tras subir la versión de la
  configuración en NVS.
- **Campos vacíos al cargar la página** cuando un `id` del HTML y el script no casaban
  (un test de host lo impide ahora).

### No verificado en hardware

Se dice tal cual, porque es lo que queda abierto:

- **Ciclo automático completo con la sonda mojada**: no se ha visto en serie una tanda
  con agua real seguida del reintento a los 300 s con `ciclos 2`. El camino equivalente
  está cubierto por los tests de host y por la tanda automática de 5 s ya grabada.
- **Cuántos mV cambia la sonda tras una tanda de 5 s**: sin número. Las capturas
  largas se hicieron con la sonda al aire (2068–2087 mV).
- **NVS tras un corte de luz**: los reinicios por flasheo conservan la configuración,
  pero no se ha cortado la alimentación a propósito.
- **Arranque con una configuración de relés distinta de la de fábrica**, y **relé 2
  con una carga real**.
- La rama del *task watchdog* para `ESP_ARDUINO_VERSION_MAJOR >= 3` está escrita pero
  nunca se ha compilado (el proyecto usa espressif32 6.10.0 / Arduino 2.0.17).

### Riesgos conocidos

- El perfil 5 s / 300 s **sólo vale si la bomba achica rápido**: si en 5 s no baja el
  nivel, el agua puede subir más rápido de lo que baja y el equipo hará 5 s cada 5 min.
- La lectura de **seco deriva** con el ambiente: de 2259 mV en la captura guardada a
  ~2075 mV en la última medición (aún lejos del umbral de seco de 1623 mV). Conviene
  **recalibrar en sitio** en el entorno real.
- La conmutación de **230 V** no la ha revisado un electricista: ver `docs/seguridad.md`.
