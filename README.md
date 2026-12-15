# esp32-flood-relay — Detector de inundación

Firmware de un detector de inundación para ESP32: cuando la sonda capacitiva
detecta agua, excita un relé que arranca una bomba (un taladro adaptado) que
achica el agua; cuando la sonda vuelve a estar seca, la bomba para.

- **MCU:** ESP32 DevKit 30 pines, serigrafía **HW-394**, USB-C, módulo
  ESP32-WROOM-32D.
- **Relé:** módulo **HL-52S** 5 V optoacoplado, **activo a nivel bajo**.
- **Sonda:** DFRobot *waterproof capacitive soil moisture sensor*, 3 hilos,
  **salida analógica**.
- **Framework:** Arduino sobre PlatformIO. Sin dependencias fuera del core.

La lógica de decisión es una **máquina de estados pura** (sin Arduino, sin
`millis()`, sin pines) que se compila y se testea en el PC; el firmware solo
hace E/S.

---

## 1. Cableado

Placa vista con el conector USB abajo (orientación del silkscreen HW-394).

| Módulo | Pin del módulo | Pin de la placa | Notas |
| --- | --- | --- | --- |
| Relé HL-52S | `VCC` | **VIN** (5 V del USB) | Extremo superior izquierdo, junto a GND |
| Relé HL-52S | `GND` | `GND` | |
| Relé HL-52S | `IN1` | `GPIO26` | LOW excita el relé |
| Sonda DFRobot | Rojo (`VCC`) | `3V3` | **3.3 V**, nunca 5 V |
| Sonda DFRobot | Negro (`GND`) | `GND` | |
| Sonda DFRobot | Amarillo (`AOUT`) | `GPIO34` | ADC1_CH6, solo entrada |

### Aviso: `VIN` no es `VN`

En esta placa los pines rotulados **`VN`** y **`VP`** son **GPIO39** y
**GPIO36**: entradas analógicas del ADC1, **no son alimentación**. El rail de
5 V es **`VIN`**, arriba a la izquierda junto a `GND`. Conectar el `VCC` del
relé a `VN` deja el módulo sin alimentación (y puede dañar el pin).

### Aviso: ADC1 sí, ADC2 no

En el ESP32 el **ADC2 deja de funcionar cuando el WiFi está activo**. Por eso
la sonda va en **GPIO34**, que pertenece a **ADC1**. Otros pines válidos de
ADC1 en esta placa: GPIO32, GPIO33, GPIO35, GPIO36, GPIO39.

Nota: GPIO34/35/36/39 son **solo entrada** y no tienen pull-up/pull-down
internos; eso es exactamente lo que queremos para una salida analógica.

### Contactos del relé (lado de 230 V)

| Relé HL-52S | Conexión |
| --- | --- |
| `COM` | Fase de red (a través del fusible) |
| `NO` (`Normally Open`) | Fase hacia la bomba/taladro |
| `NC` | Sin conectar |

El neutro va directo a la bomba. **El relé conmuta 230 V: lee la sección de
seguridad antes de conectar nada.**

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

Si el puerto no se detecta: `pio device list`. Si aparece `/dev/cu.usbserial-*`
o `/dev/cu.SLAB_USBtoUART`, el driver está bien instalado.

### Tests de host (sin placa)

Los tests ejercitan la máquina de estados pura en el PC (histéresis,
`MIN_ON`, `MIN_OFF`, `MAX_ON`, sonda oscilante sin chatter, desbordamiento de
`millis()`, media recortada del ADC y calibración):

```bash
pio test -e native
```

---

## 3. Calibración por puerto serie

La sonda es **inversa**: más agua = menos tensión.

| Estado de la sonda | Tensión típica |
| --- | --- |
| Seca (al aire) | 2.9 – 3.2 V |
| Empapada | 0.8 – 1.5 V |

Si no hay calibración guardada, el firmware usa los valores nominales del
datasheet (seco ≈ 3000 mV, mojado ≈ 1200 mV) y **lo avisa por el log**.

Procedimiento (monitor serie a 115200):

1. Saca la sonda del agua, sécala y espera unos segundos.
2. Envía **`d`** → captura la lectura actual como **SECO**.
3. Mete la sonda en el agua hasta donde estará en servicio (no solo la punta)
   y espera unos segundos.
4. Envía **`w`** → captura la lectura actual como **MOJADO**.
5. Envía **`p`** para verificar los umbrales resultantes.

Los umbrales se derivan de las dos capturas: se deja un 30 % de margen sobre
la captura de mojado y un 70 % sobre la de seco, de modo que la banda de
histéresis queda en el centro del tramo real. La calibración se guarda en
**NVS** y se recarga en cada arranque.

### Comandos

| Comando | Acción |
| --- | --- |
| `d` | Captura la lectura actual como **SECO** |
| `w` | Captura la lectura actual como **MOJADO** |
| `p` | Imprime calibración, umbrales y tiempos |
| `s` | Imprime el estado actual |
| `r` | Borra la calibración y vuelve a los nominales |
| `h` | Ayuda |

Una captura se **rechaza** si la separación con la otra es menor de 400 mV o
si queda invertida (seco debe leer más que mojado). Así no se puede dejar el
equipo con una calibración que haría oscilar el relé.

Ejemplo de log:

```
=== ESP32 flood relay: detector de inundacion ===
rele: GPIO26 (activo a LOW) | sonda: GPIO34 (ADC1)
[calibracion] cargada de NVS: SECO=2932 mV, MOJADO=1187 mV
--- configuracion ---
umbrales con histeresis: mojado <= 1710 mV | seco >= 2408 mV (banda 698 mV)
tiempos: MIN_ON=8000 ms MIN_OFF=20000 ms MAX_ON=120000 ms SETTLE=5000 ms
[arranque] rele en reposo, bomba apagada
[    2100 ms] sonda 2914 mV | mojado<=1710 seco>=2408 | SECO      | bomba OFF | MIN_OFF restante 0 ms
>>> 8400 ms | BOMBA ON | motivo: sonda mojada -> arranca bomba
[    9100 ms] sonda 1102 mV | mojado<=1710 seco>=2408 | BOMBA ON  | bomba ON  | marcha 700 ms, restan 119300 ms hasta MAX_ON
>>> 42800 ms | SECO | motivo: sonda seca -> para bomba (MIN_ON cumplido)
```

---

## 4. Comportamiento y constantes

Todas las constantes viven en un único header comentado:
[`lib/flood_core/include/flood_config.h`](lib/flood_core/include/flood_config.h).

| Constante | Por defecto | Qué hace |
| --- | --- | --- |
| `FLOOD_DEFAULT_WET_ON_MV` | 1900 mV | Sonda **≤** este valor ⇒ mojado ⇒ arranca bomba |
| `FLOOD_DEFAULT_DRY_OFF_MV` | 2600 mV | Sonda **≥** este valor ⇒ seco ⇒ para bomba |
| `FLOOD_MIN_ON_MS` | 8000 ms | Tiempo mínimo de bomba encendida |
| `FLOOD_MIN_OFF_MS` | 20000 ms | Tiempo mínimo entre parada y siguiente arranque |
| `FLOOD_MAX_ON_MS` | 120000 ms | Corte de seguridad por marcha en seco |
| `FLOOD_SETTLE_MS` | 5000 ms | Espera tras parar para que el agua se asiente |
| `FLOOD_SENSOR_SAMPLES` / `_TRIM` | 15 / 4 | 15 muestras ADC, se descartan 4 por extremo y se promedian las 7 centrales |
| `FLOOD_SAMPLE_PERIOD_MS` | 100 ms | Cadencia de lectura y evaluación |
| `FLOOD_WDT_TIMEOUT_S` | 15 s | Task watchdog del ESP32 |

Entre 1900 y 2600 mV (**banda de histéresis**) el estado **no cambia**: si
estaba mojada sigue mojada, si estaba seca sigue seca. Este es el mecanismo
que evita que el relé repiquetee cuando la lectura queda en un valor
intermedio.

### Estados

| Estado | Significado | Relé | LED (GPIO2) |
| --- | --- | --- | --- |
| `SECO` | Sonda seca, bomba apagada, lista para arrancar | OFF | parpadeo lento (2 s) |
| `BOMBA ON` | Bomba en marcha | ON | parpadeo rápido (250 ms) |
| `ASENTANDO` | Acaba de parar; no se evalúa la sonda | OFF | 500 ms |
| `BLOQUEADO` | Corte por `MAX_ON`: exige lectura seca sostenida para rearmar | OFF | destello cada 1.5 s |

Ciclo completo: agua ⇒ arranca; sonda seca ⇒ para (siempre después de
`MIN_ON`); espera `SETTLE`; y no rearranca hasta que pasen `MIN_OFF` desde la
parada. Si la bomba lleva `MAX_ON` encendida, se corta por seguridad —
protección de marcha en seco — y el equipo queda **bloqueado** hasta ver la
sonda seca durante `SETTLE` ms.

### Protección de la carga inductiva

La bomba la mueve un taladro: cada conmutación desgasta escobillas y contactos
del relé, y el pico inductivo castiga el módulo. Por eso se combinan cuatro
barreras: histéresis (no hay vaivén en la banda), `MIN_ON` (nunca pulsos
cortos), `MIN_OFF` + `SETTLE` (nunca re-arranques rápidos). El test
`test_oscillating_sensor_does_not_chatter` comprueba con 10 minutos de sonda
oscilando ±1.4 V que ningún pulso baja de `MIN_ON` y que no hay dos arranques
separados por menos de `MIN_OFF`.

### Relé apagado desde el primer instante

Lo primero que ejecuta `setup()` es `pinMode(26, OUTPUT)` y
`digitalWrite(26, HIGH)`, antes de abrir el puerto serie o de tocar el ADC.
Además la sonda no se evalúa hasta pasado `FLOOD_STARTUP_GRACE_MS`, así que
ningún transitorio de arranque puede excitar la bobina.

### Sin bloqueos

El lazo principal no duerme: todo se temporiza con `millis()` y comparaciones
contra un instante objetivo (aritmética sin signo, segura frente al
desbordamiento de `millis()`). El *task watchdog* está activo con 15 s y se
alimenta solo al principio de cada vuelta del lazo, de modo que un cuelgue
real provoca reinicio. El LED parpadea también de forma no bloqueante.

---

## 5. Seguridad

**El relé conmuta 230 V alterna. Un montaje mal hecho mata.**

- **Caja:** toda la electrónica (ESP32, relé, borneras) va dentro de una caja
  cerrada, no metálica, con prensaestopas para los cables y sin partes
  accesibles a tensión. Nada de protoboard con 230 V.
- **Fusible:** fusible en la línea de la bomba (y otro en la entrada de red),
  dimensionado para el consumo del taladro. Protege el cable y el relé de un
  cortocircuito, no a las personas.
- **Diferencial:** el circuito debe colgar de un interruptor diferencial (GFCI/RCD).
- **Separación de tensiones:** respeta la separación entre el lado de 230 V y
  la parte de 3.3 V; el módulo HL-52S solo aísla si el cableado está limpio.
- **Taladro:** debe quedar con **el gatillo fijado mecánicamente** (brida o
  abrazadera sobre el gatillo) y enchufado al relé; así el arranque siempre lo
  controla el firmware. Nunca lo dejes con el gatillo suelto y alimentado por
  un enchufe que alguien pueda accionar a mano.
- **Sujeción del taladro:** el taladro y la bomba van fijados para que no se
  muevan ni se mojen con las salpicaduras; el cable de la sonda entra en el
  agua por un punto donde no pueda quedar tirante.
- **Antes de abrir la caja:** desconecta la red. No toques nada con las manos
  mojadas.
- La sonda trabaja a 3.3 V: no es peligrosa, pero su cable debe ir separado de
  los conductores de 230 V.
- Este firmware no sustituye la protección eléctrica: el relé es un elemento
  de mando, no un dispositivo de seguridad.

---

## 6. Estructura del repositorio

```
platformio.ini                     entornos esp32dev (firmware) y native (tests)
lib/flood_core/
  include/flood_config.h           todas las constantes configurables
  include/flood_controller.h       máquina de estados pura (sin Arduino)
  include/flood_sensor.h           media recortada y umbrales de calibración
  src/flood_controller.cpp
  src/flood_sensor.cpp
src/
  main.cpp                         E/S: relé, ADC, LED, consola, watchdog
  calibration.h / calibration.cpp  persistencia en NVS (Preferences)
test/test_native/
  test_flood_core.cpp              tests de host con Unity
```

---

## 7. Fuera de alcance

WiFi, MQTT, OTA, dashboard web y app móvil **no** están implementados (ni
esbozados). Para un aviso remoto lo natural sería añadir WiFi + MQTT como un
tercer entorno del mismo proyecto, publicando el estado que ya imprime el log;
no se ha hecho porque no forma parte de esta entrega.

## 8. Limitaciones conocidas

- La atenuación del ADC es de 11 dB, que satura alrededor de **3.1 V**: con la
  sonda muy seca la lectura puede quedar clavada en ese techo. No afecta a la
  detección (el umbral de seco es mucho más bajo), pero significa que la parte
  más alta del rango nominal no es distinguible.
- `analogReadMilliVolts()` usa la curva de calibración de fábrica del chip; aun
  así conviene recalibrar en sitio cuando cambie la sonda o el largo del cable.
- El filete de corriente del taladro al arrancar puede provocar un *dip* en la
  alimentación: si ves reinicios al conmutar, alimenta el ESP32 con una fuente
  separada o añade un condensador en `VIN`.
