#include "settings_store.h"

#include <Preferences.h>
#include <string.h>

#include "flood_config.h"
#include "flood_sensor.h"

namespace {

constexpr const char* kNvsNamespace = "flood";
constexpr const char* kVer = "cfgVer";
constexpr const char* kKeyWetOn = "wetOnMv";
constexpr const char* kKeyDryOff = "dryOffMv";
constexpr const char* kKeyMinOn = "minOnMs";
constexpr const char* kKeyMinOff = "minOffMs";
constexpr const char* kKeyMaxOn = "maxOnMs";
constexpr const char* kKeySettle = "settleMs";
constexpr const char* kKeyMaxCycles = "maxCycles";
constexpr const char* kKeyPassword = "apPass";
constexpr const char* kKeyDryMv = "dryMv";
constexpr const char* kKeyWetMv = "wetMv";
constexpr uint32_t kConfigVersion = 2;

}  // namespace

StoredConfig storeLoad() {
  StoredConfig stored;
  stored.params = floodFactoryParams();
  stored.dryCaptureMv = FLOOD_FACTORY_CAPTURE_DRY_MV;
  stored.wetCaptureMv = FLOOD_FACTORY_CAPTURE_WET_MV;
  stored.calibrated = false;
  stored.paramsStored = false;

  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) return stored;

  stored.paramsStored = prefs.getUInt(kVer, 0) == kConfigVersion;

  FloodParams p = floodFactoryParams();
  p.wetOnMv = prefs.getUInt(kKeyWetOn, p.wetOnMv);
  p.dryOffMv = prefs.getUInt(kKeyDryOff, p.dryOffMv);
  p.minOnMs = prefs.getUInt(kKeyMinOn, p.minOnMs);
  p.minOffMs = prefs.getUInt(kKeyMinOff, p.minOffMs);
  p.maxOnMs = prefs.getUInt(kKeyMaxOn, p.maxOnMs);
  p.settleMs = prefs.getUInt(kKeySettle, p.settleMs);
  p.maxCycles = static_cast<uint16_t>(prefs.getUShort(kKeyMaxCycles, p.maxCycles));
  // isKey() antes de getString(): NVS registra un [E] si la clave no existe.
  if (prefs.isKey(kKeyPassword)) {
    const String pass = prefs.getString(kKeyPassword, "");
    if (pass.length() > 0) {
      strncpy(p.apPassword, pass.c_str(), sizeof(p.apPassword) - 1);
      p.apPassword[sizeof(p.apPassword) - 1] = '\0';
    }
  }

  const uint32_t dry = prefs.getUInt(kKeyDryMv, 0);
  const uint32_t wet = prefs.getUInt(kKeyWetMv, 0);
  prefs.end();

  // Si la configuracion guardada no valida (version vieja, valores corruptos)
  // se vuelve a fabrica en vez de arrancar con algo incoherente.
  FloodParamError err;
  if (floodValidateParams(p, err)) {
    stored.params = p;
  }

  FloodThresholds th;
  if (floodThresholdsFromCaptures(dry, wet, th)) {
    stored.dryCaptureMv = dry;
    stored.wetCaptureMv = wet;
    stored.calibrated = true;
  }
  return stored;
}

bool storeSaveParams(const FloodParams& params) {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) return false;
  bool ok = true;
  ok = ok && prefs.putUInt(kKeyWetOn, params.wetOnMv) == sizeof(uint32_t);
  ok = ok && prefs.putUInt(kKeyDryOff, params.dryOffMv) == sizeof(uint32_t);
  ok = ok && prefs.putUInt(kKeyMinOn, params.minOnMs) == sizeof(uint32_t);
  ok = ok && prefs.putUInt(kKeyMinOff, params.minOffMs) == sizeof(uint32_t);
  ok = ok && prefs.putUInt(kKeyMaxOn, params.maxOnMs) == sizeof(uint32_t);
  ok = ok && prefs.putUInt(kKeySettle, params.settleMs) == sizeof(uint32_t);
  ok = ok && prefs.putUShort(kKeyMaxCycles, params.maxCycles) == sizeof(uint16_t);
  ok = ok && prefs.putString(kKeyPassword, params.apPassword) > 0;
  ok = ok && prefs.putUInt(kVer, kConfigVersion) == sizeof(uint32_t);
  prefs.end();
  return ok;
}

bool storeSaveCalibration(uint32_t dryMv, uint32_t wetMv) {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) return false;
  bool ok = prefs.putUInt(kKeyDryMv, dryMv) == sizeof(uint32_t);
  ok = ok && prefs.putUInt(kKeyWetMv, wetMv) == sizeof(uint32_t);
  prefs.end();
  return ok;
}

void storeClearAll() {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) return;
  prefs.clear();
  prefs.end();
}
