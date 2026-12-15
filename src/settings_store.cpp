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
constexpr const char* kKeyMaxCycles = "maxCycles";
constexpr const char* kKeyPassword = "apPass";
constexpr const char* kKeyDryMv = "dryMv";
constexpr const char* kKeyWetMv = "wetMv";
// Reles: una clave por slot y ajuste (relEn1, relPin1, relLow1, ...). Si no
// existen (equipo con firmware anterior) quedan los valores de fabrica, que es
// justo la migracion que se busca: rele 1 en GPIO26 activo a nivel bajo y el
// segundo deshabilitado.
constexpr const char* kKeyRelayEnabled[FLOOD_RELAY_SLOTS] = {"relEn1", "relEn2"};
constexpr const char* kKeyRelayPin[FLOOD_RELAY_SLOTS] = {"relPin1", "relPin2"};
constexpr const char* kKeyRelayActiveLow[FLOOD_RELAY_SLOTS] = {"relLow1", "relLow2"};
constexpr uint32_t kConfigVersion = 4;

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

  // Cualquier version guardada (no una del futuro) cuenta como configuracion
  // existente: cada clave se lee con su valor de fabrica de reserva, asi que una
  // version anterior se migra sola. Antes, subir kConfigVersion hacia que un
  // equipo ya configurado avisara "sin configuracion guardada" sin ser verdad.
  const uint32_t storedVersion = prefs.getUInt(kVer, 0);
  stored.paramsStored = storedVersion != 0 && storedVersion <= kConfigVersion;

  FloodParams p = floodFactoryParams();
  p.wetOnMv = prefs.getUInt(kKeyWetOn, p.wetOnMv);
  p.dryOffMv = prefs.getUInt(kKeyDryOff, p.dryOffMv);
  p.minOnMs = prefs.getUInt(kKeyMinOn, p.minOnMs);
  p.minOffMs = prefs.getUInt(kKeyMinOff, p.minOffMs);
  p.maxOnMs = prefs.getUInt(kKeyMaxOn, p.maxOnMs);
  p.maxCycles = static_cast<uint16_t>(prefs.getUShort(kKeyMaxCycles, p.maxCycles));
  for (uint8_t slot = 0; slot < FLOOD_RELAY_SLOTS; ++slot) {
    p.relayEnabled[slot] =
        prefs.getBool(kKeyRelayEnabled[slot], p.relayEnabled[slot]);
    p.relayPin[slot] = static_cast<uint8_t>(prefs.getUChar(kKeyRelayPin[slot], p.relayPin[slot]));
    p.relayActiveLow[slot] =
        prefs.getBool(kKeyRelayActiveLow[slot], p.relayActiveLow[slot]);
  }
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
  ok = ok && prefs.putUShort(kKeyMaxCycles, params.maxCycles) == sizeof(uint16_t);
  for (uint8_t slot = 0; slot < FLOOD_RELAY_SLOTS; ++slot) {
    ok = ok && prefs.putBool(kKeyRelayEnabled[slot], params.relayEnabled[slot]) == 1;
    ok = ok && prefs.putUChar(kKeyRelayPin[slot], params.relayPin[slot]) == sizeof(uint8_t);
    ok = ok && prefs.putBool(kKeyRelayActiveLow[slot], params.relayActiveLow[slot]) == 1;
  }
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
