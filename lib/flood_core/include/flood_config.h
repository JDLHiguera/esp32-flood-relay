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
#define FLOOD_PIN_RELAY 26
#define FLOOD_RELAY_ACTIVE_LOW 1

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

// Puerto serie de consola y calibracion.
constexpr uint32_t FLOOD_SERIAL_BAUD = 115200;

// ==================== SONDA: VALORES NOMINALES DEL DATASHEET ===============
// La sonda es INVERSA: mas agua = menos tension.
//   seca      ~ 2.9 - 3.2 V
//   empapada  ~ 0.8 - 1.5 V
// Se usan solo cuando no hay calibracion guardada en NVS.
constexpr uint32_t FLOOD_NOMINAL_DRY_MV = 3000;
constexpr uint32_t FLOOD_NOMINAL_WET_MV = 1200;

// ==================== UMBRALES POR DEFECTO (mV, con histeresis) ============
// Banda de histeresis: NO es un unico umbral.
//   sonda <= FLOOD_DEFAULT_WET_ON_MV  -> mojado  -> arranca la bomba
//   sonda >= FLOOD_DEFAULT_DRY_OFF_MV -> seco    -> para la bomba
//   entre ambos                      -> se mantiene el estado anterior
// Los 700 mV de banda (1900 / 2600) cubren la dispersion de la sonda sin
// dejar la bomba en un vaiven a cada muestra. Al calibrar en sitio, la banda
// se recalcula desde las capturas reales (ver FLOOD_CAL_*_PCT).
constexpr uint32_t FLOOD_DEFAULT_WET_ON_MV = 1900;
constexpr uint32_t FLOOD_DEFAULT_DRY_OFF_MV = 2600;

// Calibracion en sitio: se guardan las dos capturas (SECO y MOJADO) y los
// umbrales se derivan a estas fracciones del tramo entre ambas.
//   umbral_mojado = mojado + 30% del tramo   (hay que bajar bastante para contar como agua)
//   umbral_seco   = mojado + 70% del tramo   (hay que subir bastante para contar como seco)
constexpr uint32_t FLOOD_CAL_WET_PCT = 30;
constexpr uint32_t FLOOD_CAL_DRY_PCT = 70;

// Separacion minima entre las dos capturas para aceptar una calibracion.
constexpr uint32_t FLOOD_MIN_CAL_GAP_MV = 400;

// ==================== TIEMPOS DE CONMUTACION (ms) ==========================
// La bomba la mueve un taladro: carga inductiva, y cada ciclo desgasta
// escobillas y contactos del rele. Se evita el chatter por tres vias a la vez:
// histeresis + tiempo minimo encendido + tiempo minimo apagado.

// Tiempo minimo que la bomba queda encendida aunque la sonda se seque antes.
constexpr uint32_t FLOOD_MIN_ON_MS = 8000;

// Tiempo minimo entre parada y siguiente arranque (evita re-arranques cortos).
constexpr uint32_t FLOOD_MIN_OFF_MS = 20000;

// Proteccion de marcha en seco: corte de seguridad aunque la sonda siga
// mojada (sonda colgada, agua que no baja, sensor en corto...).
constexpr uint32_t FLOOD_MAX_ON_MS = 120000;

// Tras parar la bomba se espera a que el agua se asiente antes de volver a
// evaluar la sonda (si no, el propio oleaje del achique re-dispara la bomba).
constexpr uint32_t FLOOD_SETTLE_MS = 5000;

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
