#include "flood_text.h"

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
