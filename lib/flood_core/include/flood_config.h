// ---------------------------------------------------------------------------
// flood_config.h - Unico punto de configuracion del firmware.
//
// Placa: ESP32 DevKit 30 pines (serigrafia HW-394, modulo ESP32-WROOM-32D).
// Todo lo que se puede tocar sin romper la logica vive aqui y esta comentado.
// Ningun archivo de la maquina de estados (flood_controller.*) depende de
// Arduino: este header solo aporta constantes.
// ---------------------------------------------------------------------------
#pragma once

#include <stddef.h>
#include <stdint.h>

// ============================ PINES ========================================

// Rele HL-52S (modulo optoacoplado, ACTIVO A NIVEL BAJO):
// LOW = bobina excitada = contactos COM-NO cerrados = bomba en marcha.
//
// El HL-52S tiene DOS canales (IN1 e IN2). El equipo puede gobernar dos reles a
// la vez, siempre con la MISMA decision de control: hay una sola sonda, de modo
// que son dos bombas o dos contactos en paralelo, no dos circuitos
// independientes. Cuantos se usan y en que pin se elige desde la pagina web;
// los valores de fabrica reproducen el montaje de una sola bomba.
constexpr uint8_t FLOOD_RELAY_SLOTS = 2;
constexpr uint8_t FLOOD_RELAY_DEFAULT_PIN[FLOOD_RELAY_SLOTS] = {26, 25};
constexpr bool FLOOD_RELAY_DEFAULT_ENABLED[FLOOD_RELAY_SLOTS] = {true, false};
constexpr bool FLOOD_RELAY_DEFAULT_ACTIVE_LOW[FLOOD_RELAY_SLOTS] = {true, true};

// Pines que se pueden asignar a un rele. La lista es corta a proposito:
//   6-11      -> flash SPI, ni tocar
//   34-39     -> solo entrada (y ahi esta la sonda, GPIO34)
//   0/2/12/15 -> strapping y LED de estado
//   1/3       -> UART del puerto serie
// Si algun dia hace falta otro, se anade aqui y en los desplegables de la
// pagina web (web_page.h).
constexpr uint8_t FLOOD_RELAY_ALLOWED_PINS[] = {4,  5,  13, 14, 16, 17, 18, 19,
                                                21, 22, 23, 25, 26, 27, 32, 33};
constexpr size_t FLOOD_RELAY_ALLOWED_PIN_COUNT =
    sizeof(FLOOD_RELAY_ALLOWED_PINS) / sizeof(FLOOD_RELAY_ALLOWED_PINS[0]);

// Sonda DFRobot capacitiva de humedad, salida ANALOGICA.
// GPIO34 = ADC1_CH6, solo entrada, sin pull-up. NUNCA usar ADC2 (GPIO0-15,
// GPIO25-27 en el WROOM): el ADC2 no funciona con el WiFi activo.
#define FLOOD_PIN_MOISTURE 34

// LED de estado (azul en la mayoria de devkits HW-394, tambien GPIO2 en el
// modulo WROOM). Es un pin de strapping: si tu placa no tiene LED ahi o el
// arranque se vuelve inestable, pon FLOOD_ENABLE_STATUS_LED a 0.
#define FLOOD_ENABLE_STATUS_LED 1
#define FLOOD_PIN_STATUS_LED 2
#define FLOOD_STATUS_LED_ACTIVE_HIGH 1

// Version del firmware: va en el documento de configuracion exportado y en el
// log de arranque, para saber que hay grabado en cada equipo.
#define FLOOD_FW_VERSION "1.1.1"

// Puerto serie de consola y calibracion.
constexpr uint32_t FLOOD_SERIAL_BAUD = 115200;

// Boton BOOT (GPIO0) del devkit. Con el equipo YA arrancado, mantenerlo
// pulsado FLOOD_BOOT_RESET_HOLD_MS restaura la contrasena de fabrica del punto
// de acceso (y solo esa). No vale pulsarlo al encender: ahi el chip entra en
// modo flasheo en vez de arrancar el firmware.
#define FLOOD_PIN_BOOT_BUTTON 0
constexpr uint32_t FLOOD_BOOT_RESET_HOLD_MS = 5000;

// ==================== SONDA: VALORES DE FABRICA (MEDIDOS) ==================
// La sonda es INVERSA: mas agua = menos tension.
// Capturas reales de la sonda de este equipo, tomadas con el puerto serie:
//   seca (al aire)        -> 2259 mV
//   en un vaso de agua    ->  142 mV
// De aqui se derivan los umbrales de fabrica (777 / 1623 mV) con el mismo
// criterio que la calibracion en sitio. Referencia del datasheet: seca
// 2.9-3.2 V, empapada 0.8-1.5 V; esta unidad lee bastante mas bajo, por eso
// manda lo medido y no el nominal.
constexpr uint32_t FLOOD_FACTORY_CAPTURE_DRY_MV = 2259;
constexpr uint32_t FLOOD_FACTORY_CAPTURE_WET_MV = 142;

// Banda de histeresis por defecto si por lo que sea las capturas de arriba no
// sirvieran como calibracion (ver floodThresholdsFromCaptures).
constexpr uint32_t FLOOD_FALLBACK_WET_ON_MV = 777;
constexpr uint32_t FLOOD_FALLBACK_DRY_OFF_MV = 1623;

// Calibracion en sitio: se guardan las dos capturas (SECO y MOJADO) y los
// umbrales se derivan a estas fracciones del tramo entre ambas.
//   umbral_mojado = mojado + 30% del tramo   (hay que bajar bastante para contar como agua)
//   umbral_seco   = mojado + 70% del tramo   (hay que subir bastante para contar como seco)
constexpr uint32_t FLOOD_CAL_WET_PCT = 30;
constexpr uint32_t FLOOD_CAL_DRY_PCT = 70;

// Separacion minima entre las dos capturas para aceptar una calibracion.
constexpr uint32_t FLOOD_MIN_CAL_GAP_MV = 400;

// Fail-safe de lectura: si el ADC entrega valores fuera de este rango durante
// FLOOD_INVALID_READINGS lecturas seguidas, el estado pasa a INVALIDA y la
// bomba se apaga. Una sonda desconectada (0 mV) o un cable roto (3.3 V fijos)
// no pueden dejar la bomba encendida.
constexpr uint32_t FLOOD_MV_VALID_MIN = 50;
constexpr uint32_t FLOOD_MV_VALID_MAX = 3300;
constexpr uint16_t FLOOD_INVALID_READINGS = 5;

// ==================== TIEMPOS DE CONMUTACION (ms) ==========================
// La bomba la mueve un taladro: carga inductiva, y cada ciclo desgasta
// escobillas y contactos del rele. Se evita el chatter por tres vias a la vez:
// histeresis + tiempo minimo encendido + tiempo minimo apagado.
// Todos son configurables desde la pagina web (y desde el puerto serie).

// Antirrebote de arranque: tiempo minimo que la bomba queda encendida aunque la
// sonda se seque de inmediato (evita que un parpadeo de la lectura corte la
// bomba recien arrancada). NO es una proteccion: MIN_ON solo puede retrasar la
// parada por seco, nunca mantener la bomba mas alla de FLOOD_MAX_ON_MS, que se
// evalua antes. 0 lo desactiva.
constexpr uint32_t FLOOD_MIN_ON_MS = 1000;

// Descanso entre tandas: 5 minutos de fabrica. Perfil de trabajo pensado para
// una bomba que achica rapido: tandas cortas (maximo encendido 5 s) y muy
// espaciadas. Ojo: es un ciclo de trabajo de ~1.7 %, con una bomba lenta el
// agua puede subir mas rapido de lo que baja.
constexpr uint32_t FLOOD_MIN_OFF_MS = 300000;

// Duracion de una tanda de achique. Al llegar, la bomba descansa y reintenta
// (ver flood_controller). Tambien es el corte de marcha en seco: nunca se queda
// encendida mas que esto.
constexpr uint32_t FLOOD_MAX_ON_MS = 5000;

// Asentamiento: NO es configurable (es una constante interna a proposito).
// Con un minimo apagado de varios minutos es un numero que no cambia nada
// visible en la web, pero si es importante para otra cosa: los bloqueos
// (BLOQUEO SONDA y BLOQUEO CICLOS) solo se rearman tras leer SECO de forma
// CONTINUADA durante este tiempo, para no rearmar con un pico de ruido.
// Tambien es la espera, tras parar la bomba, antes de volver a evaluar la
// sonda (el oleaje del achique re-dispararia la bomba).
constexpr uint32_t kSettleMs = 5000;

// Limite de ciclos: 0 = sin limite. Con N > 0, tras N arranques no se vuelve a
// arrancar hasta que la sonda lea seco (ver estado BLOQUEO CICLOS).
constexpr uint16_t FLOOD_MAX_CYCLES = 0;

// Modo forzado (FORZAR ENCENDIDO / FORZAR APAGADO): caduca solo a los 10
// minutos y vuelve a AUTO. Nunca se queda la bomba forzada porque alguien
// cerró el movil.
constexpr uint32_t FLOOD_FORCE_TIMEOUT_MS = 10u * 60u * 1000u;

// ==================== MUESTREO DEL ADC ====================================
// N muestras por lectura, descartando FLOOD_SENSOR_TRIM por cada extremo
// (media recortada). Con 15 muestras y trim 4 se promedian las 7 centrales.
constexpr size_t FLOOD_SENSOR_SAMPLES = 15;
constexpr size_t FLOOD_SENSOR_TRIM = 4;

// Periodo entre lecturas/evaluaciones del lazo principal (no bloqueante).
constexpr uint32_t FLOOD_SAMPLE_PERIOD_MS = 100;

// Margen de arranque: el rele queda en reposo y no se evalua la sonda hasta
// pasado este tiempo, para que el ADC y la alimentacion se estabilicen.
constexpr uint32_t FLOOD_STARTUP_GRACE_MS = 500;

// Cada cuanto se imprime la linea de estado periodica por serie.
constexpr uint32_t FLOOD_LOG_PERIOD_MS = 2000;

// Task watchdog del ESP32: si el lazo se cuelga mas que esto, se reinicia.
constexpr uint32_t FLOOD_WDT_TIMEOUT_S = 15;

// ==================== PUNTO DE ACCESO WiFi (portal cautivo) ================
// Red propia, siempre activa, con WPA2: esto conmuta 230 V, no se deja abierta.
#define FLOOD_AP_SSID_PREFIX "FloodRelay-"
#define FLOOD_AP_DEFAULT_PASSWORD "AguaFuera2026"
constexpr uint8_t FLOOD_AP_CHANNEL = 1;
constexpr uint8_t FLOOD_AP_MAX_CLIENTS = 4;
constexpr uint32_t FLOOD_AP_PASSWORD_MIN_LEN = 8;
constexpr uint32_t FLOOD_AP_PASSWORD_MAX_LEN = 63;

// Tarea del servidor web: el lazo de control NO comparte core con la red.
constexpr uint32_t FLOOD_WEB_TASK_STACK = 8192;
constexpr uint8_t FLOOD_WEB_TASK_CORE = 0;   // el lazo (loop) corre en el core 1
constexpr uint8_t FLOOD_WEB_TASK_PRIORITY = 1;
constexpr uint32_t FLOOD_WEB_POLL_MS = 5;
