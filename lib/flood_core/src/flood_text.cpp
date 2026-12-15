#include "flood_text.h"

#include <stdio.h>

const char* floodStateText(FloodState state) {
  switch (state) {
    case FloodState::Idle:
      return "SECO";
    case FloodState::Pumping:
      return "BOMBA ON";
    case FloodState::Settling:
      return "ASENTANDO";
    case FloodState::FaultLock:
      return "BLOQUEO SONDA";
    case FloodState::CycleLock:
      return "BLOQUEO CICLOS";
    case FloodState::Invalid:
      return "LECTURA INVALIDA";
  }
  return "?";
}

const char* floodModeText(FloodMode mode) {
  switch (mode) {
    case FloodMode::Auto:
      return "AUTOMATICO";
    case FloodMode::ForceOn:
      return "FORZADO ENCENDIDO";
    case FloodMode::ForceOff:
      return "FORZADO APAGADO";
  }
  return "?";
}

const char* floodReasonText(FloodReason reason) {
  switch (reason) {
    case FloodReason::BootIdle:
      return "arranque";
    case FloodReason::StartedWet:
      return "sonda mojada -> arranca bomba";
    case FloodReason::StoppedDry:
      return "sonda seca -> para bomba";
    case FloodReason::MinOnHold:
      return "seca pero aun en el minimo encendido";
    case FloodReason::MaxOnProtection:
      return "corte de seguridad por maximo encendido (forzado)";
    case FloodReason::MaxOnCycleEnd:
      return "maximo encendido alcanzado: descanso y nuevo intento";
    case FloodReason::SettleDone:
      return "fin de asentamiento";
    case FloodReason::Rearmed:
      return "rearmado tras bloqueo";
    case FloodReason::CycleLimit:
      return "limite de ciclos alcanzado";
    case FloodReason::ReadingInvalid:
      return "lectura invalida (sonda desconectada?)";
    case FloodReason::ReadingRestored:
      return "lectura recuperada";
    case FloodReason::ForcedOn:
      return "forzado: bomba encendida";
    case FloodReason::ForcedOff:
      return "forzado: bomba apagada";
    case FloodReason::ForceExpired:
      return "el forzado caduco -> automatico";
  }
  return "?";
}

const char* floodDetectionText(FloodDetection detection) {
  switch (detection) {
    case FloodDetection::Dry:
      return "SECO";
    case FloodDetection::Wet:
      return "MOJADO";
    case FloodDetection::Invalid:
      return "INVALIDA";
  }
  return "?";
}

const char* floodBlockText(FloodBlock block) {
  switch (block) {
    case FloodBlock::None:
      return "";
    case FloodBlock::MinOff:
      return "MIN_OFF";
    case FloodBlock::Cycles:
      return "CICLOS";
    case FloodBlock::Sensor:
      return "SONDA";
  }
  return "";
}

void floodPumpSummary(const FloodStatus& status, char* out, size_t capacity) {
  if (out == nullptr || capacity == 0) return;
  if (status.pumpOn) {
    snprintf(out, capacity, "ENCENDIDA - quedan %lu s de tanda",
             static_cast<unsigned long>(status.pumpRemainingMs / 1000UL));
    return;
  }
  // En los modos forzados no hay reintento automatico: se dice lo que pasa y
  // no se promete una cuenta atras que no va a ocurrir.
  if (status.mode != FloodMode::Auto) {
    if (status.mode == FloodMode::ForceOn && status.reason == FloodReason::MaxOnProtection) {
      snprintf(out, capacity,
               "APAGADA - corte por maximo encendido: no se re-arranca sola (vuelve a automatico o cambia de modo)");
    } else if (status.mode == FloodMode::ForceOff) {
      snprintf(out, capacity, "APAGADA - forzado apagado (sin reintento automatico)");
    } else {
      snprintf(out, capacity, "APAGADA - en forzado encendido, sin reintento automatico");
    }
    return;
  }
  switch (status.blockedBy) {
    case FloodBlock::MinOff:
      if (status.detection == FloodDetection::Wet) {
        snprintf(out, capacity, "APAGADA - en descanso (mojado detectado), reintento en %lu s",
                 static_cast<unsigned long>(status.offRemainingMs / 1000UL));
      } else {
        snprintf(out, capacity, "APAGADA - en descanso, reintento en %lu s",
                 static_cast<unsigned long>(status.offRemainingMs / 1000UL));
      }
      return;
    case FloodBlock::Cycles:
      snprintf(out, capacity, "APAGADA - limite de ciclos alcanzado, rearmar con la sonda seca");
      return;
    case FloodBlock::Sensor:
      snprintf(out, capacity, "APAGADA - fallo de sonda, rearmar con la sonda seca");
      return;
    case FloodBlock::None:
      break;
  }
  if (status.detection == FloodDetection::Dry) {
    snprintf(out, capacity, "APAGADA - sonda seca");
  } else if (status.detection == FloodDetection::Invalid) {
    snprintf(out, capacity, "APAGADA - lectura invalida");
  } else {
    snprintf(out, capacity, "APAGADA - esperando");
  }
}
