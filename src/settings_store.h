// ---------------------------------------------------------------------------
// settings_store.h - Persistencia en NVS de parametros, calibracion y AP.
// ---------------------------------------------------------------------------
#pragma once

#include "flood_params.h"

struct StoredConfig {
  FloodParams params;
  uint32_t dryCaptureMv;
  uint32_t wetCaptureMv;
  bool calibrated;
  bool paramsStored;  // true si NVS tenia parametros guardados
};

// Lee todo de NVS. Si no hay nada, devuelve los valores de fabrica.
StoredConfig storeLoad();

bool storeSaveParams(const FloodParams& params);
bool storeSaveCalibration(uint32_t dryMv, uint32_t wetMv);
void storeClearAll();
