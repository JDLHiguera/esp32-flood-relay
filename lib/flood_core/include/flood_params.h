// ---------------------------------------------------------------------------
// flood_params.h - Parametros configurables por el usuario y su validacion.
//
// Modulo PURO (sin Arduino): lo usan el firmware, el servidor web y los tests.
// Toda la validacion vive aqui para que la web y el puerto serie apliquen
// exactamente las mismas reglas.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

#include "flood_config.h"
#include "flood_controller.h"

// Parametros editables desde la pagina web o el puerto serie.
struct FloodParams {
  uint32_t wetOnMv;   // umbral de mojado (arranque de bomba), mV
  uint32_t dryOffMv;  // umbral de seco (parada de bomba), mV
  uint32_t minOnMs;   // tiempo minimo de bomba encendida
  uint32_t minOffMs;  // tiempo minimo entre parada y siguiente arranque
  uint32_t maxOnMs;   // corte de seguridad por marcha en seco
  uint16_t maxCycles; // 0 = sin limite de ciclos
  // El asentamiento (kSettleMs) ya NO es un parametro de usuario: es una
  // constante interna de flood_config.h.
  //
  // Reles: cuantos se usan (relayEnabled), en que pin (relayPin) y con que
  // polaridad (relayActiveLow). Los dos siguen la misma decision de control:
  // hay una sola sonda, asi que son dos bombas en paralelo, no dos circuitos.
  bool relayEnabled[FLOOD_RELAY_SLOTS];
  uint8_t relayPin[FLOOD_RELAY_SLOTS];
  bool relayActiveLow[FLOOD_RELAY_SLOTS];
  char apPassword[33]; // WPA2 del punto de acceso, 8..63 caracteres
};

// Rangos aceptados. La web muestra los mismos numeros en los campos.
constexpr uint32_t FLOOD_P_MV_MIN = 0;
constexpr uint32_t FLOOD_P_MV_MAX = 3300;
constexpr uint32_t FLOOD_P_MIN_ON_MS_MIN = 0;         // 0 s = antirrebote desactivado
constexpr uint32_t FLOOD_P_MIN_ON_MS_MAX = 300000;    // 300 s
constexpr uint32_t FLOOD_P_MIN_OFF_MS_MIN = 0;        // 0 s
constexpr uint32_t FLOOD_P_MIN_OFF_MS_MAX = 3600000;  // 3600 s
constexpr uint32_t FLOOD_P_MAX_ON_MS_MIN = 1000;      // 1 s
constexpr uint32_t FLOOD_P_MAX_ON_MS_MAX = 3600000;   // 3600 s
constexpr uint16_t FLOOD_P_MAX_CYCLES_MAX = 10000;
// La banda entre los dos umbrales debe ser de al menos 100 mV: es lo que evita
// que la bomba tartamudee (arranque y parada pegados).
constexpr uint32_t FLOOD_P_MIN_HYSTERESIS_MV = 100;

enum class FloodParamField : uint8_t {
  None,
  WetOnMv,
  DryOffMv,
  Hysteresis,
  MinOn,
  MinOff,
  MaxOn,
  MaxCycles,
  MaxOnVsMinOn,
  ApPassword,
  Relay1Pin,      // el pin elegido para el rele 1 no esta en la lista
  Relay2Pin,      // idem para el rele 2
  RelayPinSensor,    // el pin elegido es el de la sonda (D34)
  RelayPinLed,       // el pin elegido es el del LED de estado (D2)
  RelayPinClash   // los dos reles habilitados comparten pin
};

struct FloodParamError {
  FloodParamField field = FloodParamField::None;
};

// Valida el conjunto completo. Devuelve false y rellena 'err' con el primer
// problema encontrado (el campo y un mensaje en castellano).
bool floodValidateParams(const FloodParams& params, FloodParamError& err);

// Mensaje de error listo para mostrar al usuario.
const char* floodParamErrorMessage(const FloodParamError& err);

// Valores de fabrica: umbrales derivados de las capturas medidas
// (FLOOD_FACTORY_CAPTURE_DRY_MV / _WET_MV) y el resto de flood_config.h.
FloodParams floodFactoryParams();

// Traduce los parametros de usuario a la configuracion del controlador
// (anade los limites internos que no se configuran desde la web).
FloodSettings floodSettingsFromParams(const FloodParams& params);

// Valida una contrasena WPA2-PSK: 8..63 caracteres imprimibles.
bool floodPasswordValid(const char* password);

// true si el pin se puede usar como salida de rele (FLOOD_RELAY_ALLOWED_PINS).
bool floodRelayPinAllowed(uint8_t pin);

// true si el rele esta configurado como activo a nivel bajo.
bool floodRelayActiveLow(const FloodParams& params, uint8_t slot);

// Restauran UNA seccion a los valores de fabrica dejando el resto intacto:
// - umbrales: solo wetOnMv/dryOffMv (no toca calibracion ni contrasena)
// - tiempos: solo minOn/minOff/maxOn/maxCycles (los reles son cableado y se
//   quedan como estan; solo el "restaurar fabrica" completo los devuelve)
FloodParams floodApplyFactoryThresholds(const FloodParams& current);
FloodParams floodApplyFactoryTimes(const FloodParams& current);
