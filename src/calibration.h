// ---------------------------------------------------------------------------
// calibration.h - Persistencia de la calibracion en sitio (NVS / Preferences).
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

struct FloodCalibration {
  bool valid;     // true = cargada de NVS (calibrada en sitio)
  uint32_t dryMv; // captura de la sonda seca
  uint32_t wetMv; // captura de la sonda empapada
};

// Lee la calibracion de NVS. Si no hay nada valido devuelve valid=false con
// los valores nominales del datasheet.
FloodCalibration calibrationLoad();

// Valida (separacion suficiente, seco > mojado) y persiste. false = no guardada.
bool calibrationSave(const FloodCalibration& cal);

// Borra la calibracion de NVS.
void calibrationClear();
