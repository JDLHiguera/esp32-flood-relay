# Materiales: lo que hay y lo que falta

Estado a día de hoy. La columna "Estado" dice si está en casa y montado (**sí**) o
si sigue pendiente de comprar e instalar (**falta**).

## Electrónica (en casa)

| Elemento | Modelo / especificación | Cantidad | Estado | Para qué |
| --- | --- | --- | --- | --- |
| Placa | ESP32 DevKit 30 pines, **HW-394**, USB-C, ESP32-WROOM-32D | 1 | **sí** | Cerebro del equipo |
| Módulo de relé | **HL-52S**, bobina 5 V, optoacoplado, dos canales, **activo a nivel bajo** | 1 | **sí** | Conmuta la bomba: canal 1 en `D26` (habilitado) y canal 2 en `D25` (deshabilitado) |
| Sonda de humedad | **DFRobot** capacitiva estanca, 3 hilos, salida analógica | 1 | **sí** | Detecta el agua |
| Carga | Taladro que mueve una **bomba de agua**, a 230 V | 1 | **sí** | Achica el agua |
| Fuente / cable USB | Cargador USB de 2 A, cable corto y grueso | 1 | **sí** | Alimenta la placa (5 V en `VIN`) |

## Protecciones y caja (falta)

Actualizado: **ninguna de estas está instalada todavía**. Están recomendadas y son
lo que separa un montaje de mesa de un equipo que puede estar meses enchufado.

| Elemento | Especificación | Cantidad | Estado | Para qué |
| --- | --- | --- | --- | --- |
| Resistencia | **10 kΩ**, 1/4 W | 1 (2 si se usa el canal 2) | **falta** | Pull-up de `IN1` a `3V3`: entrada en reposo alto al arrancar. Con el canal 2, otra igual de `IN2` a `3V3` |
| Fusible | **5 A** de fusión rápida (o el que corresponda al consumo real) | 1–2 | **falta** | Protege el cable y los contactos; va **en la fase**. **Uno por canal** si el relé 2 conmuta otra carga de 230 V |
| Portafusibles | De carril DIN o de panel, cerrado | 1 | **falta** | Sujeta el fusible y evita tocarlo con tensión |
| Snubber | Condensador **100 nF X2** + resistencia **100 Ω** en serie | 1 (2 si hay dos cargas) | **falta** | Amortigua el pico inductivo del motor al cortar. Va uno por cada par de contactos que conmute un motor |
| Caja | No metálica, IP65, con tapa y espacio para la placa y las borneras | 1 | **falta** | Encierra todo; sin partes en tensión accesibles |
| Prensaestopas | M16 o M20, **dos como mínimo** | 2–3 | **falta** | Entradas estancas y separadas: una para la sonda, otra para la red |
| Regletas / borneras | De tornillo o de carril DIN, para 1,5 mm² | 2–4 | **falta** | Empalmes firmes (nada de protoboard con 230 V) |
| Cable de red | 3 × 1,5 mm² (fase, neutro, tierra) | 2–3 m | **falta** | Del enchufe al relé y del relé al taladro |
| Cable de la sonda | 3 hilos, apantallado si es largo | 1–2 m | **sí / falta** | Lleva la sonda a su sitio sin rozar el cable de red |
| Bridas y fijaciones | Bridas, soportes, separadores | varios | **falta** | Sujetar el gatillo del taladro, la placa y los cables |
| RCD | Diferencial de **30 mA** en el circuito | 1 | **depende** | Protección de personas: no es opcional |

## Si algún día se usa el segundo canal

El HL-52S y el firmware ya lo soportan; lo que hay que añadir es el cableado y la
protección del lado de 230 V:

| Qué | Detalle |
| --- | --- |
| Cable de señal | `IN2` del módulo → **`D25`** (GPIO25), y habilitar el relé 2 en la página |
| Pull-up | 10 kΩ de `IN2` a `3V3`, igual que en el canal 1 |
| Carga | Una segunda bomba **en paralelo** con la primera, o un segundo contacto del mismo circuito. Hay una sola sonda: los dos canales hacen lo mismo a la vez |
| Fusible | **Propio para el canal 2**, en la fase, dimensionado a esa carga |
| Snubber | **Propio también**: cada par de contactos que corta un motor necesita el suyo |

## Herramientas

Multímetro (imprescindible: la lista de verificación es toda medidas),
destornilladores, pelacables, alicates, taladro para los agujeros de la caja y
bridas.

## Si compras el snubber hecho

Se vende como "amortiguador RC para contactos" o "snubber 100 nF + 100 Ω". Vale
cualquiera de ese valor; lo importante es que el condensador sea de **clase X2**
(para uso permanente entre línea y neutro) y que la resistencia aguante el pico.
Si lo montas tú, la resistencia y el condensador van **en serie**, y el conjunto
**en paralelo** con los contactos `COM`–`NO`.

## Lo que ya está en el repo, por si buscas piezas

- Conexiones exactas: [esquemas/conexiones.md](esquemas/conexiones.md)
- Esquema dibujado: [esquemas/cableado.svg](esquemas/cableado.svg)
- Orden de montaje: [montaje.md](montaje.md)
- Manuales: [de usuario](manual/manual-usuario.pdf) (uso diario) y
  [técnico](manual/manual-tecnico.pdf) (instalación y cableado)
