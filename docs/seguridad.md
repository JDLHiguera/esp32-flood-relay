# Seguridad: 230 V y agua en la misma caja

Este equipo mete **230 V alterna** en una caja que vigila **agua**. Esa
combinación es la que hay que respetar; no hace falta tenerle miedo, hace falta no
improvisar.

**El relé es un elemento de mando, no un dispositivo de seguridad.** No protege de
una fuga, no sustituye a un diferencial y no sustituye a un electricista. Su único
trabajo es cerrar y abrir el circuito de la bomba cuando el firmware se lo pide.

## Qué tensiones hay dentro

| Zona | Tensión | Dónde |
| --- | --- | --- |
| Baja tensión | 5 V (USB) y 3,3 V | Placa, bobina del relé, sonda |
| Red | **230 V ~ 50 Hz** | Contactos `COM`/`NO` del relé, fusible, cable del taladro |

La frontera entre las dos es el **optoacoplador del módulo de relé**. Es lo único
que los separa. Por eso el cableado de un lado y del otro **no puede tocarse ni
compartir agujero, brida o regleta**.

## Reglas que no se negocian

1. **Desenchufa antes de tocar.** Cualquier trabajo dentro de la caja, con el
   cable de red fuera. No hay "espera a que se descargue": en alterna, si está
   desenchufado, no hay tensión.
2. **Nada de protoboard con 230 V.** Ni cables dupont, ni cinta aislante, ni
   empalmes con regletas sueltas. Borneras de carril o de tornillo, cable de
   sección adecuada y todo sujeto.
3. **Caja cerrada, no metálica, con prensaestopas.** Sin partes en tensión
   accesibles con el dedo ni con un destornillador.
4. **Un diferencial (RCD de 30 mA) en el circuito.** Este es el que salva vidas;
   el fusible no. Si el circuito donde va enchufado no lo tiene, ese es el primer
   arreglo, antes que cualquier otra cosa.
5. **Nunca toques nada con las manos mojadas**, y nadie descalzo en el suelo
   mojado. Si el suelo está inundado, el equipo ya no se toca: se corta la
   corriente desde el cuadro.
6. **Si algo va mal, se corta el enchufe.** Si la bomba no para, si huele a
   quemado o si salta el diferencial: desenchufar primero, diagnosticar después.

## Fusible de 5 A

- Va **en la fase**, entre el enchufe y `COM`. Cortar el neutro no protege.
- Protege el cable y los contactos de un cortocircuito, no a las personas. Para las
  personas está el diferencial.
- **5 A** es un compromiso para este taladro: aguanta el arranque del motor y corta
  antes de que el cable de 1,5 mm² sufra. Si el fusible salta al arrancar, no lo
  cambies por uno más grande sin mirar antes el consumo real del taladro: quizá el
  problema es otro.
- Si añades un segundo fusible en la entrada de red, mejor: dos protecciones
  independientes nunca sobran.

## El segundo canal del relé

El HL-52S tiene dos canales, y el firmware puede gobernarlos a la vez desde el pin
`D26` (canal 1) y `D25` (canal 2, deshabilitado de fábrica). Si algún día conectas
algo al canal 2:

- **Fusible propio en la fase**, dimensionado a esa carga. El fusible del canal 1
  protege el cable y los contactos del canal 1; no puede proteger también los del
  canal 2 ni el cable de una segunda bomba.
- **Snubber propio** en `COM2`–`NO2` si esa carga es un motor: el pico inductivo
  se genera en cada par de contactos que corta corriente, no en el módulo entero.
- Los dos canales conmutan **a la vez** (hay una sola sonda), así que el segundo no
  es una salida independiente: piensa en él como dos bombas en paralelo.
- Con el canal 2 deshabilitado (el valor de fábrica) su pin queda como entrada y
  no hace falta cablearlo.

## Carga inductiva: por qué el taladro no es una bombilla

Un taladro es un **motor con escobillas**. Al cortar la corriente, la bobina
devuelve un pico de tensión que abre un arco entre los contactos del relé. Ese arco
es lo que degrada el contacto y, con el tiempo, lo deja pegado.

- **Snubber RC** (100 nF X2 + 100 Ω en serie) **en paralelo con `COM`–`NO`**:
  amortigua el pico. Se monta en los bornes del relé y con cables cortos.
- **Arranque del motor**: el taladro pide varias veces su corriente nominal durante
  una fracción de segundo. Eso explica los reinicios del ESP32 y los fusibles que
  aguantan justo. También explica que el relé "chisporrotee" al conectar.
- **Nunca arranques el taladro contra la bomba bloqueada.** Si la bomba está
  agarrotada (barro, hojas), el motor no gira y se calienta en segundos.
- El firmware ayuda con lo que puede: mínimo encendido (no pulsos cortos), mínimo
  apagado y espera de asentamiento (no re-arranques seguidos), tandas de achique y
  un límite de ciclos opcional. **Nada de eso sustituye al snubber.**

## El gatillo del taladro va fijado

El taladro no se controla por su gatillo, se controla **por la alimentación**: el
relé le da o le quita los 230 V. Para que eso funcione:

- **Fija el gatillo con una brida** en posición de encendido. Si no, el relé cierra
  el circuito y el taladro no arranca, y parecerá que el firmware falla.
- Sujétalo **mecánicamente** (soporte o abrazadera) para que la vibración no lo
  suelte ni lo apriete solo.
- **Una sola fuente de mando.** El taladro se enchufa al relé y a nada más. Si
  además está enchufado a una regleta con interruptor, tienes dos mandos y uno de
  ellos no sabe nada de la sonda.
- Con el gatillo fijado, **el taladro arranca en cuanto haya tensión en su cable**:
  trata ese cable como si estuviera siempre vivo.

## Agua y sonda

- La sonda trabaja a **3,3 V**: no es peligrosa por sí misma. El riesgo es que su
  cable, dentro de la caja, acabe rozando un conductor de 230 V. Por eso va por su
  propio prensaestopas y por su propio recorrido.
- **Aísla el prensaestopas** con una brida interior o un pasamuros: así un tirón del
  cable no arranca un borne.
- La sonda va **sumergida o enterrada** pero su electrónica no: el cuerpo de la
  sonda es estanco, el extremo del cable no.

## Mantenimiento

- Una vez al mes, con el equipo en marcha: mira que el relé conmuta (forzar
  encendido 3 s) y que no se queda pegado al soltar.
- Una vez al año o tras una inundación: abre la caja sin tensión, busca humedad,
  cables rozados y bornes flojos.
- Cambia el fusible por uno del mismo valor, nunca mayor.
- Si el equipo ha estado sumergido o muy mojado por dentro: no lo enciendas, sécalo
  y revisa antes de volver a usarlo.

---

Cuando esté montado, el repaso está en la
[lista de verificación de montaje](montaje.md#lista-de-verificación-antes-de-enchufar-230-v).

Para quien sólo va a usar el equipo, lo imprescindible de este documento está resumido en
la última página del [Manual de usuario](manual/manual-usuario.pdf): no abrir la caja, no
tocar los cables y a quién llamar. Todo lo demás de 230 V sigue aquí, en el
[Manual técnico](manual/manual-tecnico.pdf) y en este archivo.
