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
  if (!inRange(params.settleMs, FLOOD_P_SETTLE_MS_MIN, FLOOD_P_SETTLE_MS_MAX)) {
    return fail(err, FloodParamField::Settle);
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
      return "El tiempo maximo encendido debe estar entre 10 y 3600 segundos.";
    case FloodParamField::Settle:
      return "La espera de asentamiento debe estar entre 0 y 60 segundos.";
    case FloodParamField::MaxOnVsMinOn:
      return "El tiempo maximo encendido debe ser mayor que el minimo encendido.";
    case FloodParamField::MaxCycles:
      return "El limite de ciclos debe estar entre 0 (sin limite) y 10000.";
    case FloodParamField::ApPassword:
      return "La contrasena del WiFi debe tener entre 8 y 63 caracteres sin acentos ni simbolos de control.";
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
  params.settleMs = FLOOD_SETTLE_MS;
  params.maxCycles = FLOOD_MAX_CYCLES;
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
  settings.settleMs = params.settleMs;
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
  params.settleMs = factory.settleMs;
  params.maxCycles = factory.maxCycles;
  return params;
}
