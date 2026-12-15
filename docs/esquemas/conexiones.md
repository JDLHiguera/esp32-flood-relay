# Tabla de conexiones

Resumen de todo lo que se conecta, en una tabla. Si tienes que montarlo con el
esquema al lado, esta es la lista que se comprueba punto por punto.

![Esquema de cableado](cableado.svg)

*El esquema completo, con la zona de baja tensión y la de 230 V separadas. Se
abre a pantalla completa para leerlo en el móvil.*

## Baja tensión: placa ↔ módulos

| Módulo | Pin del módulo | Pin de la placa | Color de cable | Para qué sirve |
| --- | --- | --- | --- | --- |
| Relé HL-52S | `VCC` | **VIN** (5 V del USB) | azul o gris | Alimenta la bobina del relé |
| Relé HL-52S | `GND` | `GND` | negro | Masa común |
| Relé HL-52S | `IN1` | **GPIO26** | amarillo | Orden de la bomba (**LOW = encendida**) |
| Relé HL-52S | `IN2`…`IN4` | — | — | Sin conectar (el módulo es de 4 canales y solo se usa uno) |
| Sonda DFRobot | Rojo (`VCC`) | `3V3` | rojo | Alimentación **3,3 V** (nunca 5 V) |
| Sonda DFRobot | Negro (`GND`) | `GND` (el de al lado del 3V3) | negro | Masa común |
| Sonda DFRobot | Amarillo (`AOUT`) | **GPIO34** (ADC1) | amarillo | Señal analógica: menos mV = más agua |

Protección pendiente (no está instalada todavía):

| Componente | De | A | Para qué |
| --- | --- | --- | --- |
| Resistencia 10 kΩ | `IN1` del relé | `3V3` | Pull-up: deja la entrada en reposo alto y evita que un transitorio excite la bobina al arrancar |

## Red: 230 V

| Elemento | De | A | Notas |
| --- | --- | --- | --- |
| Fase de red | Enchufe de red (`L`) | **Fusible 5 A** | El fusible va en la fase, siempre |
| Fusible 5 A | Salida del fusible | `COM` del relé | Protege el cable y los contactos |
| Relé | `NO` del relé | Taladro / bomba (`L`) | `NO` = normalmente abierto: sin orden, no hay tensión |
| Neutro | Enchufe de red (`N`) | Taladro / bomba (`N`) | El neutro **no** pasa por el relé |
| Relé | `NC` | — | Sin conectar (la bomba arranca solo con la orden del firmware) |
| Snubber RC (pendiente) | `COM` | `NO` | En paralelo con los contactos: 100 nF X2 + 100 Ω en serie |
| Tierra | Enchufe (`T`) | Carcasa metálica / raíl de la caja | Obligatoria si la caja o el taladro son metálicos |

## Cuidado con estos tres nombres

**`VIN` no es `VN`.** En esta placa los pines rotulados `VN` y `VP` son
**GPIO39 y GPIO36**: entradas analógicas del ADC1, **no son alimentación**.
Conectar el `VCC` del relé a `VN` deja el módulo sin alimentación y puede dañar
el pin. El rail de 5 V es **`VIN`**, arriba a la izquierda junto a `GND`.

**`3V3` alimenta la sonda, `VIN` alimenta el relé.** La sonda DFRobot es de 3,3 V;
el módulo de relé (HL-52S) es de 5 V. Cambiarlos entre sí es la forma más rápida
de estropear la sonda.

**ADC1 sí, ADC2 no.** El ADC2 del ESP32 deja de funcionar cuando el WiFi está
activo, y aquí el WiFi está siempre activo. Por eso la sonda va en **GPIO34**
(ADC1_CH6). Otros pines válidos de ADC1 en esta placa: GPIO32, GPIO33, GPIO35,
GPIO36, GPIO39. GPIO34/35/36/39 son **solo entrada**, sin pull-ups internos.

## Orden de la fila de pines

El esquema dibuja **solo los pines que se usan**, no los 30. Para saber en qué
posición exacta de la fila está cada uno, la referencia es la foto del pinout:

![Pinout de la placa](../fotos/pinout-esp32-30-pines.png)

---

Siguiente: [guía de montaje](../montaje.md) · [seguridad eléctrica](../seguridad.md)
