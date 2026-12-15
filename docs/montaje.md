# Guía de montaje

Montar el equipo en orden, de la mesa a la caja y de la caja a la red. Cada fase
se prueba **antes** de pasar a la siguiente; cambiar de fase con algo sin
verificar es cómo se acaba con un relé soldado o un taladro que arranca solo.

Si quien va a usar el equipo no quiere entrar en la electrónica, el día a día está en el
[Manual de usuario](manual/manual-usuario.pdf) (PDF, 8 páginas); esta guía y el
[Manual técnico](manual/manual-tecnico.pdf) son para quien lo monta.

Las conexiones exactas están en la [tabla de conexiones](esquemas/conexiones.md)
y en el [esquema de cableado](esquemas/cableado.svg). Lo que falta por comprar,
en [materiales.md](materiales.md). Lo que va de 230 V, en
[seguridad.md](seguridad.md): **léelo antes de la fase 4**.

---

## Fase 0 — En la mesa, sin red

1. **Saca la placa de la bolsa y compruébala**: DevKit de 30 pines, serigrafía
   HW-394, USB-C. Si dudas de qué placa es, compara con
   [la foto](fotos/placa-esp32-hw394.jpg) y con el
   [pinout](fotos/pinout-esp32-30-pines.png).
2. **Nada de 230 V todavía.** En esta fase el único cable enchufado es el USB del
   ordenador.
3. Flashea el firmware y comprueba que arranca:

   ```bash
   pio run -t upload -t monitor
   ```

   Tienes que ver el log de arranque, con `reles: 1) D26 (GPIO26) activo a LOW |
   2) D25 (GPIO25) deshabilitado` y `sonda: D34 (GPIO34, ADC1)`.

## Fase 1 — Relé y sonda

4. **Relé**: `VCC` → **VIN**, `GND` → `GND`, `IN1` → **D26** (GPIO26).
   - El segundo canal (`IN2`) es opcional: si lo usas, va a **D25** (GPIO25) por
     defecto y hay que habilitarlo en la sección **Relés** de la página. Con él se
     gobierna una **segunda bomba en paralelo** (o un segundo contacto del mismo
     circuito), no un circuito independiente: hay una sola sonda. Su lado de 230 V
     lleva **fusible y snubber propios** (ver [materiales](materiales.md)).
   - `VIN` es el de **5 V**, arriba a la izquierda junto a `GND`. No lo confundas
     con `VN`, que es una entrada analógica (GPIO39).
   - Con el equipo alimentado, el LED del módulo de relé debe estar **apagado**
     (activo a nivel bajo: apagado = bobina en reposo = bomba parada).
5. **Sonda**: rojo → `3V3`, negro → `GND` (el de al lado del 3V3), amarillo →
   **D34** (GPIO34).
   - La sonda va a **3,3 V**. A 5 V se estropea.
6. **Pull-up (pendiente, si tienes la resistencia)**: 10 kΩ entre `IN1` y
   `3V3`. Mantiene la entrada en reposo alto mientras el ESP32 arranca, antes de
   que el pin sea una salida. Si usas el canal 2, la misma resistencia de `IN2`
   a `3V3`.
7. **Comprueba los umbrales con la sonda al aire**: la lectura en la página debe
   salir en la zona de **seco** (unos 2259 mV en esta unidad, muy por encima del
   umbral de parada de 1623 mV). Si lees 0 mV o 3300 mV clavados, el cable está
   mal: revisa el amarillo y el negro.

## Fase 2 — Prueba en la mesa, sin bomba

8. Conecta una **carga de prueba** (una bombilla o un flexo) entre `COM` y `NO`
   del relé, alimentada por un enchufe. **Todo fuera de la caja y sobre la mesa,
   sin agua cerca.**
9. Desde la página, **Forzar encendido**: la bombilla tiene que encenderse en
   menos de un segundo. **Forzar apagado**: se apaga.
   - Si no conmuta, el problema está en `IN1`/`VCC` o en el módulo (mira si el
     LED del canal 1 se enciende). Si conmuta **al revés** (encendida en reposo),
     el módulo no es activo a nivel bajo.
10. Mete la sonda en un vaso de agua y comprueba que la lectura baja y que, en
    Automático, el relé conmuta a los pocos segundos. Sácala y comprueba que para.
11. **Calibra en sitio** con la sonda ya en su sitio definitivo (paso 3 de
    [operacion.md](operacion.md#calibración-en-sitio-desde-la-página)). La
    calibración de fábrica es de esta sonda, pero cambia con el cable y la
    posición.

## Fase 3 — Dentro de la caja

12. **Caja sin tensión**, con la electrónica montada en el fondo o sobre un raíl.
    Fija la placa con separadores o bridas: no puede quedar colgando de los cables.
13. **Dos prensaestopas como mínimo**: uno para el cable de la sonda (3,3 V) y
    otro para el cable de red. **No los hagas pasar por el mismo agujero.**
14. **Entradas de cable por abajo.** Así el agua que resbale por el cable no entra
    en la caja.
15. El cable de la sonda va **separado** de los conductores de 230 V por dentro de
    la caja. Si se cruzan, que sea en ángulo recto y con distancia.
16. Fija el relé: el módulo no debe poder moverse al tirar de un cable.

## Fase 4 — Lado de 230 V

17. **Fusible de 5 A en la fase**, entre el enchufe y `COM`. Portafusibles
    cerrado, con el fusible accesible desde fuera de la caja si es posible.
18. **`NO` va al taladro**. El **neutro va directo** al taladro, sin pasar por el
    relé. `NC` se queda sin conectar.
19. **Snubber RC** (100 nF X2 + 100 Ω en serie) en paralelo con `COM`–`NO`. Se
    pone en los bornes del relé, lo más corto posible.
20. **Tierra**: si la caja o el taladro tienen partes metálicas accesibles, van al
    borne de tierra del enchufe. Sin excepciones.
20-bis. **Si usas el canal 2**: sus contactos (`COM2`/`NO2`) con **su propio fusible**
    en la fase y **su propio snubber**. Nunca compartas el fusible del canal 1 con
    una segunda carga.
21. **El gatillo del taladro, fijado** con una brida. Ver
    [seguridad.md](seguridad.md#el-gatillo-del-taladro-va-fijado): si el gatillo
    se suelta, el relé cierra y no pasa nada; si el gatillo se queda pisado, la
    bomba arranca cuando no toca.
22. Cierra la caja. **Ningún cable pelado, ningún borne accesible.**

---

## Lista de verificación ANTES de enchufar 230 V

Con la caja cerrada, el multímetro en la mano y **el enchufe desenchufado**:

- [ ] **5 V en `VIN`**: con el USB conectado, entre `VIN` y `GND` hay
      **5,0 V ± 0,3**. (Mídelo con el módulo de relé conectado, es el consumo real.)
- [ ] **3,3 V en `3V3`**: entre `3V3` y `GND`, **3,3 V ± 0,1**.
- [ ] **Continuidad `COM`–`NO`**: en reposo (equipo alimentado, bomba parada) **no
      hay continuidad**. Si la hay, el relé está **pegado**: no lo enchufes a la red.
- [ ] **Continuidad del fusible**: entre el borne de fase del enchufe y `COM`, con
      el fusible puesto, hay continuidad y el fusible es de **5 A**.
- [ ] **Sin corto entre fase y neutro**: el multímetro en ohmios entre `L` y `N`
      del enchufe, **sin el taladro conectado**, debe dar circuito abierto.
- [ ] **Tierra**: continuidad entre el borne de tierra del enchufe y la carcasa o
      el raíl metálico de la caja.
- [ ] **El relé no está excitado**: el LED del canal 1 del módulo está apagado y no
      se oye ningún `clic` retenido.
- [ ] **La sonda está en seco**: la página muestra un valor de la zona seca, muy por
      encima del umbral de parada. (Si la sonda está mojada al enchufar, el equipo
      arrancará la bomba en cuanto pase el asentamiento: es correcto, pero mejor
      saberlo antes.)
- [ ] **Modo Automático**, no forzado. Un forzado que se quedó activo vuelve solo a
      los 10 minutos, pero es mejor no empezar así.
- [ ] **El taladro está enchufado al relé** (no a un enchufe directo) y **el gatillo
      está fijado**.
- [ ] **La bomba está en el agua** (una bomba centrífuga en seco se calienta y se
      agarrota).
- [ ] **Nadie más toca la caja** y no hay agua en el suelo alrededor.

## Lista de verificación DESPUÉS de enchufar

- [ ] El equipo arranca y sirve la página: red `FloodRelay-XXXX`, **http://192.168.4.1**.
- [ ] **Forzar encendido** 5 s desde la página: se oye el `clic` del relé y la bomba
      arranca. **Forzar apagado**: para. Luego vuelve a **Automático**.
- [ ] **Dos ciclos seguidos sin que el ESP32 se reinicie**: en la página, "Encendido
      desde hace" no vuelve a cero. (Si se reinicia al arrancar el motor, ver más
      abajo.)
- [ ] **Sonda mojada → arranca**; sonda seca → para y no re-arranca antes del mínimo
      apagado.
- [ ] **El relé no se calienta** de forma rara tras cinco minutos con la bomba en
      marcha (templado es normal, quemar no).
- [ ] **Anota los mV reales** de seco y de mojado **en el sitio definitivo** y
      recalibra: es el dato que dentro de un año no vas a recordar.

---

## Si se reinicia al arrancar la bomba

El motor del taladro pide mucha corriente en el arranque y puede hacer caer los 5 V
del USB. Síntomas: el log se corta, "Encendido desde hace" vuelve a cero, el LED de
la placa parpadea como al arrancar.

- Alimenta el ESP32 con un cargador USB decente (2 A) y un cable corto y grueso.
- Añade un condensador electrolítico de **470–1000 µF / 10 V** entre `VIN` y `GND`,
  lo más cerca posible de la placa.
- Separa la alimentación: una fuente para la placa, la red solo para la bomba a
  través del relé.
- **Nunca** alimentes el ESP32 desde la línea de 230 V.

## Después del montaje

- Deja el equipo en **Automático** y comprueba la página al día siguiente: el
  contador de ciclos y el "último evento" cuentan lo que ha pasado mientras no mirabas.
- Si el agua no baja tras varias tandas, el equipo seguirá intentándolo salvo que
  hayas puesto un **límite de ciclos**. Ese es el parámetro que convierte "no baja"
  en un aviso en la página.
