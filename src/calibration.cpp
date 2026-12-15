#include "calibration.h"

#include <Preferences.h>

#include "flood_config.h"
#include "flood_sensor.h"

namespace {
// Namespace y claves de NVS (Preferences admite claves de hasta 15 caracteres).
constexpr const char* kNvsNamespace = "flood";
constexpr const char* kKeyDryMv = "dryMv";
constexpr const char* kKeyWetMv = "wetMv";
}  // namespace

FloodCalibration calibrationLoad() {
  FloodCalibration cal;
  cal.valid = false;
  cal.dryMv = FLOOD_NOMINAL_DRY_MV;
  cal.wetMv = FLOOD_NOMINAL_WET_MV;

  // Lectura con el namespace abierto en modo lectura-escritura a proposito: en
  // modo solo-lectura, si el namespace todavia no existe (primer arranque), el
  // core registra un [E] nvs_open failed: NOT_FOUND en el log de arranque.
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    return cal;
  }
  const uint32_t dry = prefs.getUInt(kKeyDryMv, 0);
  const uint32_t wet = prefs.getUInt(kKeyWetMv, 0);
  prefs.end();

  FloodThresholds th;
  if (floodThresholdsFromCaptures(dry, wet, th)) {
    cal.valid = true;
    cal.dryMv = dry;
    cal.wetMv = wet;
  }
  return cal;
}

bool calibrationSave(const FloodCalibration& cal) {
  FloodThresholds th;
  if (!floodThresholdsFromCaptures(cal.dryMv, cal.wetMv, th)) {
    return false;
  }

  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    return false;
  }
  const bool ok = prefs.putUInt(kKeyDryMv, cal.dryMv) == sizeof(uint32_t) &&
                  prefs.putUInt(kKeyWetMv, cal.wetMv) == sizeof(uint32_t);
  prefs.end();
  return ok;
}

void calibrationClear() {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    return;
  }
  prefs.remove(kKeyDryMv);
  prefs.remove(kKeyWetMv);
  prefs.end();
}
