# esp32-flood-relay — Detector de inundación con interfaz web

Firmware de un detector de inundación para ESP32: cuando la sonda capacitiva
detecta agua, excita un relé que arranca una bomba (un taladro adaptado) que
achica el agua; cuando la sonda vuelve a estar seca, la bomba para.

Todo se configura desde el **móvil**, sin instalar nada: el equipo levanta su
propia red WiFi y sirve una página web con el estado en vivo, los umbrales, los
tiempos y la calibración.

- **MCU:** ESP32 DevKit 30 pines, serigrafía **HW-394**, USB-C, módulo
  ESP32-WROOM-32D.
- **Relé:** módulo **HL-52S** 5 V optoacoplado, **activo a nivel bajo**.
- **Sonda:** DFRobot *waterproof capacitive soil moisture sensor*, 3 hilos,
  **salida analógica**.
- **Framework:** Arduino sobre PlatformIO. Sin dependencias fuera del core
  (WiFi, WebServer, DNSServer y Preferences vienen incluidas).

La lógica de decisión es una **máquina de estados pura** (sin Arduino, sin
`millis()`, sin pines) que se compila y se testea en el PC; el firmware solo
hace E/S.

### Documentación

- [CHANGELOG.md](CHANGELOG.md) — qué cambia en cada versión, incluido lo que **no** está
  verificado en hardware.
- **Cableado**: [esquema dibujado](docs/esquemas/cableado.svg) ·
  [tabla de conexiones](docs/esquemas/conexiones.md) ·
  [diagrama de bloques](docs/esquemas/bloques.md)
- **Montaje** paso a paso, con listas de verificación:
  [docs/montaje.md](docs/montaje.md)
- **Seguridad** (230 V y agua): [docs/seguridad.md](docs/seguridad.md)
- **Uso de la interfaz web**: [docs/operacion.md](docs/operacion.md)
- **Materiales** (lo que hay y lo que falta): [docs/materiales.md](docs/materiales.md)
- **Fotos** del equipo y del montaje: [docs/fotos/](docs/fotos/README.md)
- **Manuales en PDF**, para imprimir o leer sin pantalla:
  - [Manual de usuario](docs/manual/manual-usuario.pdf) (8 páginas) — para quien sólo quiere ponerlo
    en marcha, usarlo desde el móvil y configurarlo. Sin electrónica.
    Versión web: [manual-usuario.html](docs/manual/manual-usuario.html)
  - [Manual técnico](docs/manual/manual-tecnico.pdf) (21 páginas) — instalación, cableado, 230 V,
    montaje y detalles de la sonda y los relés.
    Versión web: [manual-tecnico.html](docs/manual/manual-tecnico.html)

---

## 1. Cableado

Placa vista **con el conector USB-C a la izquierda** (la orientación del silkscreen HW-394 y la de `docs/esquemas/cableado.svg`).

| Módulo | Pin del módulo | Pin de la placa | Notas |
| --- | --- | --- | --- |
| Relé HL-52S | `VCC` | **VIN** (5 V del USB) | Extremo izquierdo de la fila, junto a `GND` |
| Relé HL-52S | `GND` | `GND` | |
| Relé HL-52S | `IN1` | `D26` (GPIO26) | Canal 1 (por defecto): LOW excita el relé. El pin se cambia desde la página |
| Relé HL-52S | `IN2` | *sin conectar* | Canal 2, opcional: por defecto deshabilitado en `D25` (GPIO25); se habilita desde la página |
| Sonda DFRobot | Rojo (`VCC`) | `3V3` | **3.3 V**, nunca 5 V |
| Sonda DFRobot | Negro (`GND`) | `GND` | |
| Sonda DFRobot | Amarillo (`AOUT`) | `D34` (GPIO34) | ADC1_CH6, solo entrada |

### Aviso: `VIN` no es `VN`

En esta placa los pines rotulados **`VN`** y **`VP`** son **GPIO39** y
**GPIO36**: entradas analógicas del ADC1, **no son alimentación**. El rail de
5 V es **`VIN`**, en el extremo izquierdo de la fila de pines (con el USB-C a la
izquierda), junto a `GND`. Conectar el `VCC` del relé a `VN` deja el módulo sin
alimentación (y puede dañar el pin).

### Aviso: ADC1 sí, ADC2 no

En el ESP32 el **ADC2 deja de funcionar cuando el WiFi está activo**, y ahora
el WiFi está siempre activo. Por eso la sonda va en **D34** (GPIO34), que pertenece a
**ADC1**. Otros pines válidos de ADC1 en esta placa: GPIO32, GPIO33, GPIO35,
GPIO36, GPIO39. GPIO34/35/36/39 son **solo entrada**, sin pull-ups internos.

### Contactos del relé (lado de 230 V)

| Relé HL-52S | Conexión |
| --- | --- |
| `COM` | Fase de red (a través del fusible) |
| `NO` (`Normally Open`) | Fase hacia la bomba/taladro |
| `NC` | Sin conectar |

El neutro va directo a la bomba. **El relé conmuta 230 V: lee la sección de
seguridad antes de conectar nada.**

### Botón BOOT

El botón `BOOT` de la placa (GPIO0) sirve para recuperar la contraseña del
WiFi: **con el equipo ya arrancado**, mantenlo pulsado 5 segundos y la
contraseña vuelve a la de fábrica. No vale pulsarlo mientras se enciende: en ese
momento el chip entra en modo flasheo en vez de arrancar el firmware.

---

## 2. Compilar y flashear

Requisitos: [PlatformIO Core](https://docs.platformio.org/) (`pip install platformio`)
o el plugin de VS Code, y el driver USB-serie de la placa (CP2102 o CH340).

```bash
pio run                    # compila el firmware para esp32dev
pio run -t upload          # compila y flashea
pio device monitor         # consola serie a 115200 baudios
```

Un solo comando para flashear y ver el log:

```bash
pio run -t upload -t monitor
```

Si el puerto no se detecta: `pio device list`. **Nota de este hardware:** el
convertidor CH340 de esta placa no sostiene 921600 baudios (`Unable to verify
flash chip connection / Invalid head of packet (0xE0)`), por eso
`upload_speed = 115200` en `platformio.ini`. No lo subas.

**Un solo programa puede usar el puerto serie a la vez.** Si el monitor está
abierto, un `pio run -t upload` falla con "device disconnected": cierra el
monitor antes de flashear.

### Tests de host (sin placa)

Los tests ejercitan la máquina de estados y la capa de configuración en el PC
(histéresis, `MIN_ON`, `MIN_OFF`, `MAX_ON`, límite de ciclos, forzado con
caducidad, lectura inválida, sonda oscilante sin chatter, desbordamiento de
`millis()`, validación de parámetros, calibración y concurrencia web↔lazo):

```bash
pio test -e native
```

---

## 3. Interfaz web (red propia del equipo)

El equipo levanta **siempre** su propio punto de acceso WiFi con WPA2. No se
conecta a la red de casa ni hace falta Internet.

| Dato | Valor |
| --- | --- |
| Nombre de la red | `FloodRelay-XXXX` (los 4 últimos dígitos de la MAC, p. ej. `FloodRelay-E874`) |
| Contraseña | `AguaFuera2026` (se puede cambiar desde la propia página) |
| Dirección | **http://192.168.4.1** |
| Portal cautivo | Sí: al unirte, el móvil suele abrir la página solo |

### Cómo entrar desde el móvil

1. Ajustes → WiFi → elige la red `FloodRelay-XXXX` e introduce la contraseña.
2. Si el móvil no abre la página solo (portal cautivo), abre el navegador y
   escribe **http://192.168.4.1**.
3. La página muestra el estado en vivo y todo se configura desde ahí. No hace
   falta reiniciar el equipo: los cambios se aplican al guardar.

El puerto serie imprime los datos de acceso al arrancar y con el comando `p`,
para poder recuperarlos si un día no encuentras la red.

### Qué hay en la página

| Sección | Qué hace |
| --- | --- |
| **Estado en vivo** | Lectura en mV, estado (SECO / BOMBA ON / ASENTANDO / BLOQUEO / LECTURA INVÁLIDA), bomba, marcha actual, tiempo hasta el corte de seguridad, ciclos desde el arranque, tiempo total de bomba, último evento y móviles conectados. Se refresca cada segundo. |
| **Modo** | Automático, forzar encendido o forzar apagado. |
| **Umbrales** | Arranque de bomba (mojado, mV) y parada (seco, mV). |
| **Tiempos y límites** | Mínimo encendida, mínimo apagada, máximo encendida y límite de ciclos (el asentamiento es fijo, 5 s). |
| **Relés** | Cuántos canales del HL-52S se usan, en qué pin y con qué polaridad (ver [Relés](#relés-dos-canales)). |
| **Red WiFi** | Nombre (fijo) y contraseña del AP. |
| **Calibración en sitio** | Lectura actual + botones "capturar seco" y "capturar mojado". |
| **Copias de seguridad** | Exportar/importar la configuración completa en JSON. |
| **Valores de fábrica** | Devuelve umbrales y tiempos a fábrica y borra la calibración (la contraseña del WiFi no cambia). |

Cada campo muestra debajo **su valor de fábrica** ("por defecto: 8 s") y se marca como
*modificado* cuando el valor actual difiere. Esos valores salen de `floodFactoryParams()`
en `flood_core`: hay una sola fuente de verdad, no están duplicados en el HTML.

Los botones **Restaurar umbrales** y **Restaurar tiempos** devuelven solo esa sección a
fábrica: no tocan la calibración ni la contraseña del WiFi.

### Parámetros: rangos y valores por defecto

| Parámetro | Rango | Por defecto | Para qué sirve |
| --- | --- | --- | --- |
| Arranque de bomba (mojado) | 0 – 3300 mV | **777 mV** | Sonda **≤** este valor ⇒ arranca la bomba |
| Parada de bomba (seco) | 0 – 3300 mV | **1623 mV** | Sonda **≥** este valor ⇒ para la bomba. Debe superar al de arranque en **más de 100 mV** |
| Mínimo encendida (antirrebote) | 0 – 300 s | **1 s** | Solo evita que un parpadeo de la lectura corte la bomba recién arrancada. **0 = desactivado** |
| Mínimo apagada | 0 – 3600 s | **300 s** | Descanso entre tandas («si no le ha dado tiempo a vaciarse») |
| Máximo encendida | 1 – 3600 s | **5 s** | Duración de una **tanda** de achique: al llegar, la bomba descansa y reintenta si sigue habiendo agua. Debe ser mayor que el mínimo encendida |
| Límite de ciclos | 0 – 10000 | **0 (sin límite)** | Si tras N arranques el agua no baja, apaga y avisa en la página |

Los valores por defecto de los umbrales salen de la calibración real de esta
unidad (sonda seca 2259 mV, sumergida 142 mV): se deja un 30 % de margen sobre
la captura de mojado y un 70 % sobre la de seco. **Aun así, se recomienda
recalibrar en sitio** cada vez que se cambie la sonda, el cable o la ubicación.

### Relés: dos canales

El HL-52S tiene **dos canales** (`IN1` e `IN2`). La página deja elegir cuántos se
usan, en qué pin y con qué polaridad:

| Ajuste | Relé 1 | Relé 2 |
| --- | --- | --- |
| Habilitado | **sí** | **no** |
| Pin por defecto | **D26** (GPIO26) | **D25** (GPIO25) |
| Polaridad por defecto | **activo a nivel bajo** (HL-52S) | activo a nivel bajo |

- Los dos relés siguen **la misma decisión de control**: hay una sola sonda, de
  modo que son dos bombas (o dos contactos) en paralelo, no dos circuitos
  independientes. Las órdenes de forzar actúan sobre todos los habilitados.
- Un relé deshabilitado deja su pin **como entrada**: no se fuerza ningún nivel.
- Pines permitidos, con la serigrafía de la placa (HW-394, 30 pines): **D4, D5,
  D13, D14, D16, D17, D18, D19, D21, D22, D23, D25, D26, D27, D32, D33** (entre
  paréntesis, el GPIO: D26 = GPIO26). Quedan fuera D6–D11 (flash), D34–D39
  (sólo entrada, y ahí está la sonda), D0, D2, D12 y D15 (arranque y LED de
  estado) y D1/D3 (puerto serie). Los dos relés **no pueden compartir pin**; el
  servidor lo valida y también rechaza esos casos al importar un archivo.
- Cambiar la polaridad sirve para módulos que excitan con nivel alto. Con el
  HL-52S, déjala en **activo a nivel bajo**.

### Modo forzado (y por qué caduca solo)

`Forzar encendido` / `Forzar apagado` sirven para probar la instalación (cebar la
bomba, comprobar el relé) sin esperar a que la sonda se moje. **Caducan solos a
los 10 minutos** y vuelven a Automático: así la bomba no se queda encendida
porque alguien cerró el móvil y se olvidó del asunto. Durante el forzado no se
respetan los mínimos de encendido/apagado (es una orden manual), pero **sí se
respeta el máximo encendido**: si se alcanza, la bomba se corta y **no se
re-arranca sola** (una orden manual no debe crear un bucle) hasta que cambies de modo.

### Calibración en sitio desde la página

1. Saca la sonda del agua, sécala y espera unos segundos. Pulsa **Capturar como
   SECO**.
2. Mete la sonda en agua hasta donde vaya a estar en servicio (no solo la punta)
   y pulsa **Capturar como MOJADO**.
3. Los umbrales se recalculan solos. La calibración se guarda en NVS y se
   recarga en cada arranque.

Una captura se **rechaza** si la separación con la otra es menor de 400 mV o si
queda invertida (seco debe leer más que mojado): así no se puede dejar el equipo
con una calibración que haría oscilar el relé.

### Copias de seguridad: exportar e importar

- **Exportar** descarga `floodrelay-config.json` con el documento completo: umbrales, tiempos,
  límite de ciclos, SSID, contraseña del AP y las capturas de calibración, más `schemaVersion`,
  `device` y `firmware` para saber de dónde viene. Hay una casilla para **excluir la
  contraseña del WiFi** (desmarcada por defecto: es tu red local).
- **Importar** acepta el archivo o el JSON pegado en el cuadro de texto. Se valida **todo**
  antes de aplicar nada: se rechazan campos desconocidos, tipos erróneos, valores fuera de
  rango, relaciones inválidas (seco debe superar a mojado en más de 100 mV, máximo encendida
  mayor que mínimo encendida), `schemaVersion` desconocida y calibraciones imposibles. Un
  archivo inválido **no deja la configuración a medias**: o se aplica entero o no se aplica.
- Antes de aplicar verás un **resumen de los cambios** con los valores actuales y los nuevos,
  y hay que confirmar. Si cambia la contraseña del WiFi, el aviso incluye que hay que
  reconectar el móvil.
- **Compatibilidad**: el documento es la versión **2**. Un archivo exportado con la versión 1
  (que llevaba `settleSec`) se importa sin fallar: ese campo se ignora y el resumen avisa de
  que el asentamiento ya no es configurable (se aplica 5 s fijo).

### Formato del documento y API

El archivo, la API y la interfaz usan **el mismo documento JSON** (una sola serialización, en
`lib/flood_core/src/flood_config_json.cpp`):

```json
{
  "schemaVersion": 3,
  "device": "FloodRelay-E874",
  "firmware": "1.1.1",
  "params": {
    "wetOnMv": 777, "dryOffMv": 1623,
    "minOnSec": 1, "minOffSec": 300, "maxOnSec": 5,
    "maxCycles": 0,
    "relay1Enabled": true, "relay1Pin": 26, "relay1ActiveLow": true,
    "relay2Enabled": false, "relay2Pin": 25, "relay2ActiveLow": true,
    "apSsid": "FloodRelay-E874",
    "apPassword": "AguaFuera2026"
  },
  "calibration": { "dryMv": 2259, "wetMv": 142 }
}
```

| Método | Ruta | Qué hace |
| --- | --- | --- |
| `GET` | `/api/status` | Estado en vivo + configuración actual + valores de fábrica (`defaults`) |
| `GET` | `/api/config` | Documento de configuración completo (con `?redact=1`, sin contraseña) |
| `PUT` | `/api/config` | Valida y aplica el documento. Con `?dryRun=1` solo valida y devuelve el resumen de cambios |
| `POST` | `/api/calibrate?point=dry\|wet` | Encola una captura de calibración |
| `POST` | `/api/mode?mode=auto\|on\|off` | Cambia el modo de la bomba |
| `POST` | `/api/factory` | Restaura los valores de fábrica |

Si el documento no trae `apPassword`, `calibration` o los campos de relé, se
conservan los valores actuales: una copia de la versión anterior (v1 o v2) se
puede importar sin cambiar el cableado por sorpresa.

### Seguridad de la red

La página es **HTTP plano** sobre una red local propia y con WPA2: el tráfico va
cifrado en el aire por el WiFi, pero **no hay cifrado de aplicación** (ni HTTPS
ni autenticación). No la publiques en Internet, no la uses en una red compartida
y considera la contraseña del AP como la credencial del sistema: quien entra en
esa red puede encender la bomba.

**Si olvidas la contraseña del WiFi:** con el equipo arrancado, mantén pulsado el
botón `BOOT` 5 segundos. Vuelve a `AguaFuera2026` sin tocar calibración ni
umbrales.

---

## 4. Consola serie (último recurso)

A 115200 baudios, un carácter + Enter:

| Comando | Acción |
| --- | --- |
| `d` | Captura la lectura actual como **SECO** |
| `w` | Captura la lectura actual como **MOJADO** |
| `p` | Imprime configuración, calibración y datos del WiFi (SSID, contraseña, IP) |
| `s` | Imprime el estado actual |
| `i` | Imprime SSID, contraseña y dirección de la página |
| `r` | Restaura los valores de fábrica |
| `h` | Ayuda |

Los comandos de serie y la web operan sobre **la misma configuración**: hay una
sola fuente de verdad.

Ejemplo de log:

```
=== ESP32 flood relay: detector de inundacion ===
sonda: D34 (GPIO34, ADC1)
[config] parametros cargados de NVS
--- configuracion ---
calibracion: capturas SECO=2259 mV, MOJADO=142 mV (calibrada en sitio)
umbrales: mojado <= 777 mV | seco >= 1623 mV (banda 846 mV)
reles: 1) D26 (GPIO26) activo a LOW | 2) D25 (GPIO25) deshabilitado
tiempos: min encendida=1 s, min apagada=300 s, max encendida=5 s (asentamiento fijo 5 s)
[wifi] punto de acceso ACTIVO: SSID "FloodRelay-E874" contrasena "AguaFuera2026" -> http://192.168.4.1/
[web] servidor HTTP arrancado en el core 0
[arranque] reles en reposo, bomba apagada
[    2427 ms] sonda  142 mV | mojado<=777 seco>=1623 | BOMBA ON       | AUTOMATICO        | bomba ON  | marcha 1 s, restan 118 s hasta el corte | ciclos 1
>>> 122427 ms | ASENTANDO | motivo: maximo encendido alcanzado: descanso y nuevo intento
```

---

## 5. Cómo funciona por dentro

### La bomba manda sobre el WiFi

- El **lazo de control** corre en `loop()` (core 1): lee el ADC cada 100 ms,
  decide y escribe el relé. Nunca espera a la red.
- El **servidor web** (AP + DHCP + DNS de portal cautivo + HTTP) corre en su
  propia tarea FreeRTOS fijada al **core 0**.
- La comunicación entre ambos es un **estado compartido bajo mutex** con canales
  de doble buffer: la web publica parámetros completos y encola órdenes; el lazo
  las consume y publica telemetría. Si no hay ningún cliente WiFi, o el móvil se
  cuelga, el relé se sigue gobernando exactamente igual.

### Estados

| Estado | Significado | Relé | LED (GPIO2) |
| --- | --- | --- | --- |
| `SECO` | Bomba apagada, lista para arrancar | OFF | 1 destello / 2 s (2 si hay móvil conectado) |
| `BOMBA ON` | Bomba en marcha | ON | parpadeo rápido (250 ms) |
| `ASENTANDO` | Acaba de parar; no se evalúa la sonda | OFF | 500 ms |
| `BLOQUEO SONDA` | Tras un fallo de sonda: la lectura volvió, pero exige seco sostenido para rearmar | OFF | doble destello / 2 s |
| `BLOQUEO CICLOS` | Límite de ciclos alcanzado; exige lectura seca | OFF | doble destello / 2 s |
| `LECTURA INVALIDA` | Sonda desconectada / cable roto **ahora mismo** | OFF | doble destello / 1 s |

El latido del LED indica que el AP está vivo; el segundo destello, que hay un
móvil conectado.

### Fail-safe de lectura inválida

Si el ADC entrega valores fuera de **[50, 3300] mV** durante **5 lecturas
seguidas**, el estado pasa a `LECTURA INVALIDA`, la bomba se apaga y la página
muestra el aviso. Una sonda desconectada (0 mV) o un cable roto (3.3 V fijos) no
pueden dejar la bomba encendida. Un fallo de sonda **no** es una tanda de
achique: cuando la lectura vuelve al rango, el equipo pasa a `BLOQUEO SONDA` y
solo rearma si lee **seco de forma sostenida** (la ventana de asentamiento).

### Tandas de achique: qué hace exactamente el "máximo encendida"

Cuando la bomba lleva encendida el **máximo encendida** (5 s de fábrica), el
equipo cierra la tanda: para la bomba, descansa **como mínimo el mínimo apagado**
y, si la sonda sigue mojada, **vuelve a arrancar** y suma un ciclo. Así una
inundación grande se achica en tandas sin tener el motor girando sin parar, y no
se rinde tras un solo intento.

- El motivo en el estado es `máximo encendido alcanzado: descanso y nuevo
  intento` (`MaxOnCycleEnd`), distinto de `sonda seca -> para bomba`, y la
  página muestra la cuenta atrás del reintento.
- **Orden de prioridad**: el corte por máximo encendido se evalúa **antes que
  cualquier otra regla**, así que `MIN_ON` nunca puede mantener la bomba
  encendida más allá del tope. `MIN_ON` solo puede *retrasar* la parada por
  seco unos segundos, nada más.
- El **único tope duro** es el *límite de ciclos*: si está configurado (> 0) y se
  alcanza, el equipo entra en `BLOQUEO CICLOS` y **ahí sí** exige leer seco
  sostenido para rearmar. Con el valor de fábrica (0) los ciclos son indefinidos,
  que es lo correcto para una bomba de achique.
- En **modo forzado** el corte por máximo encendido sí es definitivo: la bomba
  queda apagada y no se re-arranca sola hasta cambiar de modo (una orden manual
  no debe crear un bucle).

### Mínimo encendida: antirrebote, no protección

`MIN_ON` (1 s de fábrica) es un **antirrebote**: si la sonda se seca justo
después de arrancar, la bomba sigue unos segundos para que un parpadeo de la
lectura no la corte. No protege de nada más y **nunca gana al máximo encendido**,
que se evalúa antes.

El compromiso, explícito:

- **Más `MIN_ON`** → menos arranques (mejor para los contactos del relé y para el
  motor), pero **más segundos de marcha en seco** si el agua ya se había ido.
- **Menos `MIN_ON`** (o **0**, desactivado) → la bomba para en cuanto la lectura
  se seca, a costa de más conmutaciones si la sonda oscila.

Con la banda de histéresis de esta unidad (846 mV) y la espera de asentamiento,
el riesgo de tartamudeo ya es bajo, así que el valor de fábrica es corto y
desactivable.

### Perfil de fábrica: tandas cortas y espaciadas

Los valores de fábrica son **5 s de bomba cada 5 minutos** (máximo encendida
5 s, mínimo apagada 300 s), un ciclo de trabajo del **~1,7 %**. Está pensado para
una bomba que **achica rápido**: con una bomba lenta el agua puede subir más
rápido de lo que baja y el nivel no bajaría. Si es tu caso, sube el máximo
encendida o baja el descanso.

### El asentamiento existe, pero es fijo

Tras parar la bomba el equipo espera **5 s fijos** antes de volver a mirar la
sonda (y ese mismo tiempo es el que exige que la sonda lea **seco sostenido**
para rearmar un bloqueo). No está en el formulario a propósito: con un descanso
de minutos no cambia nada visible y sólo añadía ruido. Es la constante
`kSettleMs` en `lib/flood_core/include/flood_config.h`.

### Protección de la carga inductiva

La bomba la mueve un taladro: cada conmutación desgasta escobillas y contactos
del relé, y el pico inductivo castiga el módulo. Cuatro barreras: histéresis (no
hay vaivén dentro de la banda), mínimo encendido (nunca pulsos cortos), mínimo
apagado + espera de asentamiento (nunca re-arranques rápidos) y límite de ciclos
opcional. El test `test_oscillating_sensor_does_not_chatter` comprueba con 10
minutos de sonda oscilando ±1.4 V que ningún pulso baja del mínimo y que no hay
dos arranques separados por menos del mínimo apagado.

### Relé apagado desde el primer instante

Los pines de los relés habilitados se ponen en su **estado de reposo** antes de
abrir el puerto serie, del WiFi y del ADC. Como el pin es configurable, lo único
que va antes es la lectura de la configuración en NVS (milisegundos, sin red):
`setup()` lee NVS, pone cada relé habilitado como salida en reposo y deja los
deshabilitados como entrada. Además la sonda no se evalúa hasta pasado
`FLOOD_STARTUP_GRACE_MS` (500 ms), así que ningún transitorio de arranque puede
excitar la bobina.

### Sin bloqueos

El lazo principal no duerme: todo se temporiza con `millis()` y comparaciones
contra un instante objetivo (aritmética sin signo, segura frente al
desbordamiento de `millis()`). El *task watchdog* está activo con 15 s y se
alimenta solo al principio de cada vuelta, de modo que un cuelgue real provoca
reinicio. La escritura en NVS la hace la tarea web, no el lazo.

### Constantes

Todas las constantes de tiempo, pines y valores de fábrica viven en
[`lib/flood_core/include/flood_config.h`](lib/flood_core/include/flood_config.h);
los rangos aceptados, en
[`lib/flood_core/include/flood_params.h`](lib/flood_core/include/flood_params.h).

---

## 6. Seguridad eléctrica

**El relé conmuta 230 V alterna. Un montaje mal hecho mata.**

- **Caja:** toda la electrónica (ESP32, relé, borneras) va dentro de una caja
  cerrada, no metálica, con prensaestopas y sin partes accesibles a tensión.
  Nada de protoboard con 230 V.
- **Fusible:** fusible en la línea de la bomba (y otro en la entrada de red),
  dimensionado para el consumo del taladro.
- **Diferencial:** el circuito debe colgar de un interruptor diferencial
  (GFCI/RCD).
- **Separación de tensiones:** respeta la separación entre el lado de 230 V y la
  parte de 3.3 V; el HL-52S solo aísla si el cableado está limpio.
- **Taladro:** debe quedar con **el gatillo fijado mecánicamente** (brida sobre
  el gatillo) y enchufado al relé, para que el arranque siempre lo controle el
  firmware. Bien sujeto y lejos de las salpicaduras.
- **Antes de abrir la caja:** desconecta la red. No toques nada con las manos
  mojadas.
- La sonda trabaja a 3.3 V: su cable debe ir separado de los conductores de
  230 V.
- Este firmware no sustituye la protección eléctrica: el relé es un elemento de
  mando, no un dispositivo de seguridad. **El límite de ciclos y el corte por
  límite de ciclos avisa de una fuga, no la reparan.**

---

## 7. Estructura del repositorio

```
platformio.ini                     entornos esp32dev (firmware) y native (tests)
lib/flood_core/                    capa pura, sin Arduino: testeable en el host
  include/flood_config.h           constantes de pines, tiempos y fábrica
  include/flood_params.h           parámetros de usuario, rangos y validación
  include/flood_controller.h       máquina de estados (modos, ciclos, fail-safe)
  include/flood_channels.h         canales config/telemetría/órdenes
  include/flood_sensor.h           media recortada y umbrales de calibración
  include/flood_hold.h             detector de pulsación larga (botón BOOT)
  src/*.cpp
src/
  main.cpp                         lazo de control, consola serie, LED, watchdog
  app_state.h/.cpp                 estado compartido + mutex
  settings_store.h/.cpp            persistencia en NVS
  web_server.h/.cpp                AP, portal cautivo, rutas HTTP y tarea web
  web_page.h                       página HTML (en flash)
  flood_text.h/.cpp                textos de estados/modos/motivos
test/test_native/
  test_flood_core.cpp              23 tests de host con Unity
```

---

## 8. Fuera de alcance

Conectar a la red de casa, MQTT, notificaciones push, OTA, app móvil propia y
HTTPS **no** están implementados (ni esbozados). Para un aviso remoto lo natural
sería publicar por MQTT el mismo estado que ya imprime el log y sirve la API
`/api/status`.

## 9. Limitaciones conocidas

- La atenuación del ADC es de 11 dB (rango útil ~0 – 3.1 V). En esta unidad la
  sonda seca lee **~2.24 V**, muy por debajo del techo: no hay problema de
  saturación, pero si algún día lees >3.0 V en seco, recalibra.
- `analogReadMilliVolts()` usa la curva de calibración de fábrica del chip; aun
  así conviene recalibrar en sitio cuando cambie la sonda o el largo del cable.
- El filete de corriente del taladro al arrancar puede provocar un *dip* en la
  alimentación: si ves reinicios al conmutar, alimenta el ESP32 con una fuente
  separada o añade un condensador en `VIN`.
- Solo hay un cliente de página cómodo a la vez: el servidor es síncrono y
  atiende las peticiones en serie (para lo que es esto, sobra).
- La red del equipo no tiene salida a Internet: la hora y los certificados no
  están disponibles (no se usan).
