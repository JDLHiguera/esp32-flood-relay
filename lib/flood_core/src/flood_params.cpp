#include "flood_params.h"

#include <string.h>

#include "flood_config.h"
#include "flood_sensor.h"

namespace {

bool inRange(uint32_t value, uint32_t lo, uint32_t hi) {
  return value >= lo && value <= hi;
}

bool fail(FloodParamError& err, FloodParamField field) {
  err.field = field;
  return false;
}

}  // namespace

bool floodPasswordValid(const char* password) {
  if (password == nullptr) return false;
  const size_t len = strlen(password);
  if (len < FLOOD_AP_PASSWORD_MIN_LEN || len > FLOOD_AP_PASSWORD_MAX_LEN) return false;
  for (size_t i = 0; i < len; ++i) {
    const unsigned char c = static_cast<unsigned char>(password[i]);
    if (c < 0x20 || c > 0x7E) return false;  // sin control ni acentos: tecleo comodo en el movil
  }
  return true;
}

bool floodRelayPinAllowed(uint8_t pin) {
  for (size_t i = 0; i < FLOOD_RELAY_ALLOWED_PIN_COUNT; ++i) {
    if (FLOOD_RELAY_ALLOWED_PINS[i] == pin) return true;
  }
  return false;
}

bool floodRelayActiveLow(const FloodParams& params, uint8_t slot) {
  if (slot >= FLOOD_RELAY_SLOTS) return true;
  return params.relayActiveLow[slot];
}

bool floodValidateParams(const FloodParams& params, FloodParamError& err) {
  err.field = FloodParamField::None;

  if (!inRange(params.wetOnMv, FLOOD_P_MV_MIN, FLOOD_P_MV_MAX)) {
    return fail(err, FloodParamField::WetOnMv);
  }
  if (!inRange(params.dryOffMv, FLOOD_P_MV_MIN, FLOOD_P_MV_MAX)) {
    return fail(err, FloodParamField::DryOffMv);
  }
  // wetOn < dryOff - 100  <=>  dryOff - wetOn > 100
  if (params.dryOffMv <= params.wetOnMv + FLOOD_P_MIN_HYSTERESIS_MV) {
    return fail(err, FloodParamField::Hysteresis);
  }
  if (!inRange(params.minOnMs, FLOOD_P_MIN_ON_MS_MIN, FLOOD_P_MIN_ON_MS_MAX)) {
    return fail(err, FloodParamField::MinOn);
  }
  if (!inRange(params.minOffMs, FLOOD_P_MIN_OFF_MS_MIN, FLOOD_P_MIN_OFF_MS_MAX)) {
    return fail(err, FloodParamField::MinOff);
  }
  if (!inRange(params.maxOnMs, FLOOD_P_MAX_ON_MS_MIN, FLOOD_P_MAX_ON_MS_MAX)) {
    return fail(err, FloodParamField::MaxOn);
  }
  // MAX_ON por debajo de MIN_ON seria contradictorio: el corte de seguridad
  // llegaria antes de que la bomba hubiera cumplido su minimo.
  if (params.maxOnMs <= params.minOnMs) {
    return fail(err, FloodParamField::MaxOnVsMinOn);
  }
  if (params.maxCycles > FLOOD_P_MAX_CYCLES_MAX) {
    return fail(err, FloodParamField::MaxCycles);
  }
  if (!floodPasswordValid(params.apPassword)) {
    return fail(err, FloodParamField::ApPassword);
  }

  // Reles: solo se valida lo que esta habilitado. Un rele deshabilitado
  // conserva su pin guardado sin tocar nada, asi que no se le pide nada.
  for (uint8_t slot = 0; slot < FLOOD_RELAY_SLOTS; ++slot) {
    if (!params.relayEnabled[slot]) continue;
    const uint8_t pin = params.relayPin[slot];
    if (pin == FLOOD_PIN_MOISTURE) return fail(err, FloodParamField::RelayPinSensor);
#if FLOOD_ENABLE_STATUS_LED
    if (pin == FLOOD_PIN_STATUS_LED) return fail(err, FloodParamField::RelayPinLed);
#endif
    if (!floodRelayPinAllowed(pin)) {
      return fail(err, slot == 0 ? FloodParamField::Relay1Pin : FloodParamField::Relay2Pin);
    }
  }
  if (params.relayEnabled[0] && params.relayEnabled[1] &&
      params.relayPin[0] == params.relayPin[1]) {
    return fail(err, FloodParamField::RelayPinClash);
  }
  return true;
}

const char* floodParamErrorMessage(const FloodParamError& err) {
  switch (err.field) {
    case FloodParamField::None:
      return "Sin errores";
    case FloodParamField::WetOnMv:
      return "El umbral de arranque (mojado) debe estar entre 0 y 3300 mV.";
    case FloodParamField::DryOffMv:
      return "El umbral de parada (seco) debe estar entre 0 y 3300 mV.";
    case FloodParamField::Hysteresis:
      return "El umbral de parada debe superar en mas de 100 mV al de arranque: esa banda evita que la bomba tartamudee.";
    case FloodParamField::MinOn:
      return "El tiempo minimo encendido (antirrebote) debe estar entre 0 y 300 segundos; 0 lo desactiva.";
    case FloodParamField::MinOff:
      return "El tiempo minimo apagado debe estar entre 0 y 3600 segundos.";
    case FloodParamField::MaxOn:
      return "El tiempo maximo encendido (duracion de una tanda) debe estar entre 1 y 3600 segundos.";
    case FloodParamField::MaxOnVsMinOn:
      return "El tiempo maximo encendido debe ser mayor que el minimo encendido.";
    case FloodParamField::MaxCycles:
      return "El limite de ciclos debe estar entre 0 (sin limite) y 10000.";
    case FloodParamField::ApPassword:
      return "La contrasena del WiFi debe tener entre 8 y 63 caracteres sin acentos ni simbolos de control.";
    case FloodParamField::Relay1Pin:
      return "El pin del rele 1 tiene que estar rotulado en la placa: D4, D5, D13, D14, D16, D17, D18, D19, D21, D22, D23, D25, D26, D27, D32 o D33.";
    case FloodParamField::Relay2Pin:
      return "El pin del rele 2 tiene que estar rotulado en la placa: D4, D5, D13, D14, D16, D17, D18, D19, D21, D22, D23, D25, D26, D27, D32 o D33.";
    case FloodParamField::RelayPinSensor:
      return "El pin de la sonda es D34 (GPIO34): no se puede usar para un rele.";
    case FloodParamField::RelayPinLed:
      return "D2 esta reservado para el LED de estado: no se puede usar para un rele.";
    case FloodParamField::RelayPinClash:
      return "Los dos reles habilitados no pueden compartir pin.";
  }
  return "Parametros no validos.";
}

FloodParams floodFactoryParams() {
  FloodParams params;
  FloodThresholds th;
  if (floodThresholdsFromCaptures(FLOOD_FACTORY_CAPTURE_DRY_MV, FLOOD_FACTORY_CAPTURE_WET_MV, th)) {
    params.wetOnMv = th.wetOnMv;
    params.dryOffMv = th.dryOffMv;
  } else {
    params.wetOnMv = FLOOD_FALLBACK_WET_ON_MV;
    params.dryOffMv = FLOOD_FALLBACK_DRY_OFF_MV;
  }
  params.minOnMs = FLOOD_MIN_ON_MS;
  params.minOffMs = FLOOD_MIN_OFF_MS;
  params.maxOnMs = FLOOD_MAX_ON_MS;
  params.maxCycles = FLOOD_MAX_CYCLES;
  for (uint8_t slot = 0; slot < FLOOD_RELAY_SLOTS; ++slot) {
    params.relayEnabled[slot] = FLOOD_RELAY_DEFAULT_ENABLED[slot];
    params.relayPin[slot] = FLOOD_RELAY_DEFAULT_PIN[slot];
    params.relayActiveLow[slot] = FLOOD_RELAY_DEFAULT_ACTIVE_LOW[slot];
  }
  strncpy(params.apPassword, FLOOD_AP_DEFAULT_PASSWORD, sizeof(params.apPassword) - 1);
  params.apPassword[sizeof(params.apPassword) - 1] = '\0';
  return params;
}

FloodSettings floodSettingsFromParams(const FloodParams& params) {
  FloodSettings settings;
  settings.wetOnMv = params.wetOnMv;
  settings.dryOffMv = params.dryOffMv;
  settings.minOnMs = params.minOnMs;
  settings.minOffMs = params.minOffMs;
  settings.maxOnMs = params.maxOnMs;
  settings.settleMs = kSettleMs;  // fijo, no configurable
  settings.maxCycles = params.maxCycles;
  settings.invalidReadings = FLOOD_INVALID_READINGS;
  settings.forceTimeoutMs = FLOOD_FORCE_TIMEOUT_MS;
  return settings;
}

FloodParams floodApplyFactoryThresholds(const FloodParams& current) {
  const FloodParams factory = floodFactoryParams();
  FloodParams params = current;
  params.wetOnMv = factory.wetOnMv;
  params.dryOffMv = factory.dryOffMv;
  return params;
}

FloodParams floodApplyFactoryTimes(const FloodParams& current) {
  const FloodParams factory = floodFactoryParams();
  FloodParams params = current;
  params.minOnMs = factory.minOnMs;
  params.minOffMs = factory.minOffMs;
  params.maxOnMs = factory.maxOnMs;
  params.maxCycles = factory.maxCycles;
  return params;
}
