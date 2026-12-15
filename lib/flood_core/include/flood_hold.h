// ---------------------------------------------------------------------------
// flood_hold.h - Detector de pulsacion larga (modulo puro, sin Arduino).
//
// Se usa para el boton BOOT (GPIO0): mantenerlo pulsado 5 s con el equipo ya
// arrancado restaura la contrasena del punto de acceso.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

class FloodHoldDetector {
 public:
  explicit FloodHoldDetector(uint32_t holdMs);

  // Alimentar periodicamente. Devuelve true una sola vez, en la llamada en la
  // que la pulsacion continua alcanza holdMs.
  bool update(uint32_t nowMs, bool pressed);

 private:
  uint32_t holdMs_;
  uint32_t sinceMs_ = 0;
  bool pressed_ = false;
  bool fired_ = false;
};
