// ---------------------------------------------------------------------------
// flood_text.h - Textos legibles del estado (compartidos por la web, el log
// serie y los tests). Modulo PURO: solo formatea, no depende de Arduino.
//
// Deteccion y bomba son DOS COSAS INDEPENDIENTES: la deteccion sale del latch
// de histeresis de la sonda (lo que mide el sensor ahora), y el estado de la
// bomba sale de la maquina. Nunca se deriva una de la otra.
// ---------------------------------------------------------------------------
#pragma once

#include <stddef.h>

#include "flood_controller.h"

const char* floodStateText(FloodState state);
const char* floodModeText(FloodMode mode);
const char* floodReasonText(FloodReason reason);

const char* floodDetectionText(FloodDetection detection);  // SECO / MOJADO / INVALIDA
const char* floodBlockText(FloodBlock block);              // MIN_OFF / CICLOS / SONDA / ""

// Resumen de una linea del estado de la bomba con su motivo, p. ej.
//   "ENCENDIDA - quedan 118 s de tanda"
//   "APAGADA - en descanso (mojado detectado), reintento en 7 s"
//   "APAGADA - limite de ciclos alcanzado, rearmar con la sonda seca"
void floodPumpSummary(const FloodStatus& status, char* out, size_t capacity);
