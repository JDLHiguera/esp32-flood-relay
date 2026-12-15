// ---------------------------------------------------------------------------
// flood_params.h - Parametros configurables por el usuario y su validacion.
//
// Modulo PURO (sin Arduino): lo usan el firmware, el servidor web y los tests.
// Toda la validacion vive aqui para que la web y el puerto serie apliquen
// exactamente las mismas reglas.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

#include "flood_controller.h"

// Parametros editables desde la pagina web o el puerto serie.
struct FloodParams {
  uint32_t wetOnMv;   // umbral de mojado (arranque de bomba), mV
  uint32_t dryOffMv;  // umbral de seco (parada de bomba), mV
  uint32_t minOnMs;   // tiempo minimo de bomba encendida
  uint32_t minOffMs;  // tiempo minimo entre parada y siguiente arranque
  uint32_t maxOnMs;   // corte de seguridad por marcha en seco
  uint32_t settleMs;  // espera tras parar antes de volver a evaluar
  uint16_t maxCycles; // 0 = sin limite de ciclos
  char apPassword[33]; // WPA2 del punto de acceso, 8..63 caracteres
};

// Rangos aceptados. La web muestra los mismos numeros en los campos.
constexpr uint32_t FLOOD_P_MV_MIN = 0;
constexpr uint32_t FLOOD_P_MV_MAX = 3300;
constexpr uint32_t FLOOD_P_MIN_ON_MS_MIN = 0;         // 0 s = antirrebote desactivado
constexpr uint32_t FLOOD_P_MIN_ON_MS_MAX = 300000;    // 300 s
constexpr uint32_t FLOOD_P_MIN_OFF_MS_MIN = 0;        // 0 s
constexpr uint32_t FLOOD_P_MIN_OFF_MS_MAX = 3600000;  // 3600 s
constexpr uint32_t FLOOD_P_MAX_ON_MS_MIN = 10000;     // 10 s
constexpr uint32_t FLOOD_P_MAX_ON_MS_MAX = 3600000;   // 3600 s
constexpr uint32_t FLOOD_P_SETTLE_MS_MIN = 0;         // 0 s
constexpr uint32_t FLOOD_P_SETTLE_MS_MAX = 60000;     // 60 s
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
  Settle,
  MaxCycles,
  MaxOnVsMinOn,
  ApPassword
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

// Restauran UNA seccion a los valores de fabrica dejando el resto intacto:
// - umbrales: solo wetOnMv/dryOffMv (no toca calibracion ni contrasena)
// - tiempos: solo minOn/minOff/maxOn/settle/maxCycles
FloodParams floodApplyFactoryThresholds(const FloodParams& current);
FloodParams floodApplyFactoryTimes(const FloodParams& current);
