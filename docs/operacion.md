# Uso: la interfaz web

Todo se hace desde el móvil, sin instalar nada y sin Internet: el equipo levanta
su propia red WiFi y sirve una página con el estado y los ajustes.

Este documento es la referencia completa, campo por campo. Si buscas la versión corta y en
lenguaje llano, es el [Manual de usuario](manual/manual-usuario.pdf) (PDF, 8 páginas);
la versión técnica, completa, es el [Manual técnico](manual/manual-tecnico.pdf).

## Entrar

| Dato | Valor |
| --- | --- |
| Red | `FloodRelay-XXXX` (los 4 últimos dígitos de la MAC, p. ej. `FloodRelay-E874`) |
| Contraseña | `AguaFuera2026` (se cambia desde la propia página) |
| Dirección | **http://192.168.4.1** |
| Portal cautivo | Sí: al unirte, el móvil suele abrir la página solo |

1. Ajustes → WiFi → elige la red del equipo e introduce la contraseña.
2. Si el móvil no abre la página solo, abre el navegador y escribe
   **http://192.168.4.1**.
3. Al guardar cualquier cambio se aplica al momento: **no hay que reiniciar**.

El equipo admite **cuatro móviles** conectados a la vez. La red **no tiene salida a
Internet**: mientras estés conectado a ella, el móvil no tendrá datos. Es normal.

## Qué significa cada cosa en la página

### Estado en vivo (se refresca solo cada segundo)

| Campo | Qué es |
| --- | --- |
| **mV** | Lectura de la sonda en milivoltios. **La sonda es inversa: menos mV = más agua.** |
| **Estado** | SECO, BOMBA ON, ASENTANDO, BLOQUEO SONDA, BLOQUEO CICLOS o LECTURA INVALIDA |
| **Bomba** | Encendida o apagada (el relé) |
| **Marcha actual** | Cuánto lleva encendida en esta tanda |
| **Hasta el fin del ciclo** | Cuánto le queda a la tanda actual antes del descanso |
| **Reintento en** | Cuenta atrás del descanso: cuándo volverá a intentarlo |
| **Ciclos desde el arranque** | Tandas de achique desde que se encendió el equipo |
| **Tiempo total de bomba** | Suma de todo lo que ha estado encendida |
| **Encendido desde hace** | Tiempo desde el último arranque del ESP32 (si vuelve a cero solo, se ha reiniciado) |
| **Último evento** | La última decisión que tomó el control y por qué |
| **Móviles conectados** | Clientes WiFi conectados ahora |

### Los seis estados

| Estado | Qué significa | Bomba |
| --- | --- | --- |
| `SECO` | La sonda lee seco y el equipo está listo para arrancar | parada |
| `BOMBA ON` | Tanda de achique en marcha | en marcha |
| `ASENTANDO` | Acaba de parar y espera a que el agua se asiente; no evalúa la sonda | parada |
| `BLOQUEO SONDA` | Hubo un fallo de lectura y la lectura ha vuelto; exige **seco sostenido** para rearmar | parada |
| `BLOQUEO CICLOS` | Se alcanzó el límite de ciclos; exige **seco sostenido** para rearmar | parada |
| `LECTURA INVALIDA` | Ahora mismo la sonda lee algo imposible (desconectada o cable roto) | parada |

Los dos bloqueos **no se desbloquean solos**: hay que sacar la sonda del agua y
dejarla seca un rato. Es a propósito: si el equipo se ha protegido, no debe
rearmarse porque el agua siga ahí.

## Los parámetros

### Modo de la bomba

| Botón | Qué hace |
| --- | --- |
| **Automático** | Manda la sonda. Es el modo normal. |
| **Forzar encendido** | Enciende la bomba ya, sin mirar la sonda. Para probar la instalación. |
| **Forzar apagado** | Apaga la bomba ya y no la deja arrancar. |

**Los forzados caducan solos a los 10 minutos** y vuelven a Automático: así la
bomba no se queda encendida porque alguien cerró el móvil y se olvidó del asunto.

- Durante un forzado no se respetan los mínimos de encendido/apagado (es una orden
  manual), pero **sí el máximo encendida**. Si se alcanza, la bomba se corta y **no
  vuelve a arrancar sola**: una orden manual no debe crear un bucle. Hay que volver
  a Automático para que el equipo retome el control.
- Si estás probando la instalación, **vuelve a Automático al terminar**. La caducidad
  a los 10 minutos es la red de seguridad, no el plan.

### Umbrales de la sonda

| Parámetro | Por defecto | Qué hace |
| --- | --- | --- |
| **Arranque de bomba (mojado, mV)** | **777 mV** | Si la sonda lee **≤** este valor, hay agua: arranca la bomba |
| **Parada de bomba (seco, mV)** | **1623 mV** | Si la sonda lee **≥** este valor, está seco: para la bomba |

La franja entre los dos es la **banda de histéresis** (mínimo 100 mV): evita que la
bomba tartamudee cuando la lectura queda en un valor intermedio. Los valores de
fábrica salen de la calibración real de esta sonda (seca 2259 mV, empapada 142 mV).

### Relés

El módulo HL-52S tiene dos canales (`IN1` e `IN2`). Aquí eliges **cuántos** usas,
**en qué pin** y con qué **polaridad**:

- **Relé 1**: habilitado, `D26` (GPIO26), activo a nivel bajo (los valores de
  fábrica, que son el montaje de una sola bomba).
- **Relé 2**: deshabilitado, `D25` (GPIO25), activo a nivel bajo.

Los dos relés siguen **la misma decisión de control**: hay una sola sonda, así
que son dos bombas (o dos contactos) en paralelo, no dos circuitos
independientes. Las órdenes de forzar actúan sobre todos los habilitados, y el
estado de cada uno se ve en la tarjeta de estado (`cerrado` / `abierto` /
`deshabilitado`).

Con el relé 2 habilitado, los dos canales conmutan **a la vez**: sirven para una
segunda bomba en paralelo o un segundo contacto del mismo circuito, y su lado de
230 V necesita **fusible y snubber propios** (ver
[seguridad](seguridad.md#el-segundo-canal-del-relé)).

Un relé deshabilitado deja su pin **como entrada**, sin forzar nivel. En la
página los pines se nombran con la serigrafía de la placa (D26) y entre paréntesis
el GPIO (GPIO26). Permitidos: D4, D5, D13, D14, D16, D17, D18, D19, D21, D22,
D23, D25, D26, D27, D32 y D33; quedan fuera D6–D11 (flash), D34–D39 (sólo
entrada, donde está la sonda), D0, D2, D12 y D15 (arranque y LED) y D1/D3
(puerto serie). Los dos relés no pueden compartir pin.

### Tiempos y límites

| Parámetro | Por defecto | Qué hace exactamente |
| --- | --- | --- |
| **Mínimo encendida (antirrebote)** | **1 s** | Sólo evita que un parpadeo de la lectura corte la bomba recién arrancada. 0 lo desactiva. No es una protección: nunca puede mantener la bomba más allá del máximo |
| **Mínimo apagada entre acciones** | **300 s** | Descanso entre una tanda y la siguiente: deja enfriar el motor y que el agua se asiente. Es el «si no le ha dado tiempo a vaciarse» |
| **Máximo encendida** | **5 s** (rango 1–3600) | Duración de **una tanda** de achique. Al llegar, la bomba para, descansa y **vuelve a intentarlo** si la sonda sigue mojada. De fábrica: tandas cortas y espaciadas (~1,7 % de ciclo de trabajo), sólo válidas si la bomba achica rápido |
| **Espera tras parar (asentamiento)** | **5 s, fijo** | *No es configurable.* Tras parar, el equipo espera estos 5 s antes de volver a mirar la sonda, y es también el tiempo de «seco sostenido» que exige para rearmar tras un bloqueo |
| **Límite de ciclos** | **0 (sin límite)** | Número máximo de **tandas seguidas** sin que la sonda se seque. Al alcanzarlo el equipo se detiene y avisa; se rearma solo cuando lee seco sostenido |

### Tandas de achique: qué hace el "máximo encendida"

Es el parámetro que más se malinterpreta. **No es un bloqueo.** Funciona así:

```
agua → arranca → 5 s de achique → descansa (mínimo apagado, 300 s) → sigue mojado? → vuelve a arrancar
                                                              → ya está seco? → SECO
```

- Una inundación grande se achica **en tandas**, no con el motor girando sin parar.
- El **único tope duro** es el **límite de ciclos**: si está puesto (> 0) y se
  alcanza, el equipo entra en `BLOQUEO CICLOS` y ahí sí exige seco sostenido para
  rearmar. Con el valor de fábrica (0) las tandas son indefinidas.
- Si el agua no baja y no has puesto límite de ciclos, el equipo **lo seguirá
  intentando**: ese es el parámetro que convierte "no baja" en un aviso en la página.

## Calibración en sitio desde la página

1. Saca la sonda del agua, sécala y espera unos segundos. Pulsa **Capturar como SECO**.
2. Mete la sonda en agua hasta donde vaya a estar en servicio (no solo la punta) y
   pulsa **Capturar como MOJADO**.
3. Los umbrales se recalculan solos y se guardan en memoria permanente.

Una captura se **rechaza** si la separación entre las dos es menor de 400 mV o si
queda invertida (seco tiene que leer más que mojado). Es lo que impide dejar el
equipo con una calibración que haría oscilar el relé.

**Recalibra siempre** que cambies la sonda, el cable o la posición de la sonda.

## Copias de seguridad: exportar e importar

- **Exportar configuración** descarga `floodrelay-config.json` con umbrales,
  tiempos, límite de ciclos, red WiFi y las capturas de calibración. Hay una casilla
  para **excluir la contraseña del WiFi** (desmarcada por defecto: es tu red local).
- **Importar** acepta el archivo o el JSON pegado en el cuadro de texto. Se valida
  **todo** antes de aplicar nada: un archivo inválido no deja la configuración a
  medias. Antes de aplicar ves un resumen de lo que cambia y hay que confirmar.

Útil para: guardar la configuración antes de tocar algo, clonar el equipo si algún
día montas un segundo, y recuperarte de una calibración mal hecha.

## Valores de fábrica

Tres botones, de menos a más destructivo:

| Botón | Qué restaura |
| --- | --- |
| **Restaurar umbrales de fábrica** | Solo los dos umbrales de la sonda |
| **Restaurar tiempos de fábrica** | Solo los tiempos y el límite de ciclos |
| **Restaurar valores de fábrica** | Todo, **incluida la calibración**. No cambia la contraseña del WiFi |

## Si olvidas la contraseña del WiFi

Con el equipo **ya arrancado**, mantén pulsado el botón **BOOT** de la placa
**5 segundos**. La contraseña vuelve a `AguaFuera2026` sin tocar la calibración ni
los umbrales.

**No vale pulsarlo mientras se enciende**: en ese momento el chip entra en modo
flasheo en vez de arrancar el firmware. Primero que arranque, luego pulsas.

Plan B: el puerto serie imprime SSID, contraseña e IP al arrancar y con el comando
`p` (115200 baudios).

## Consola serie (último recurso)

A 115200 baudios, un carácter + Enter: `d` captura SECO, `w` captura MOJADO, `p`
imprime configuración y WiFi, `s` imprime el estado, `i` imprime el acceso, `r`
restaura de fábrica y `h` da la ayuda. Los comandos de serie y la web operan sobre
**la misma configuración**.

---

Para montar el equipo: [montaje.md](montaje.md). Para lo que da miedo:
[seguridad.md](seguridad.md).
