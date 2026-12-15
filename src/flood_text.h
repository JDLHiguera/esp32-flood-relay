// ---------------------------------------------------------------------------
// flood_text.h - Nombres legibles de estados, modos y motivos (compartidos
// entre el log serie y la API JSON).
// ---------------------------------------------------------------------------
#pragma once

#include "flood_controller.h"

const char* floodStateText(FloodState state);
const char* floodModeText(FloodMode mode);
const char* floodReasonText(FloodReason reason);
