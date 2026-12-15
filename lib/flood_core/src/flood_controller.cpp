#include "flood_controller.h"

#include "flood_config.h"

FloodController::FloodController(const FloodSettings& settings) : cfg_(settings) {
  status_.state = state_;
  status_.reason = reason_;
}

void FloodController::setSettings(const FloodSettings& settings) {
  // Solo cambian los umbrales/tiempos; el estado y los cronometros se
  // mantienen, de modo que recargar la configuracion no arranca ni para la
  // bomba por si sola.
  cfg_ = settings;
}

void FloodController::setMode(FloodMode mode, uint32_t nowMs) {
  if (mode_ == mode) return;
  mode_ = mode;
  modeSince_ = nowMs;
  forceCut_ = false;
}

bool FloodController::minOffElapsed(uint32_t nowMs) const {
  return !haveStopped_ || since(nowMs, stopSince_) >= cfg_.minOffMs;
}

bool FloodController::cyclesAllowed() const {
  return cfg_.maxCycles == 0 || cycles_ < cfg_.maxCycles;
}

bool FloodController::validReading(uint32_t mv) const {
  return mv >= FLOOD_MV_VALID_MIN && mv <= FLOOD_MV_VALID_MAX;
}

void FloodController::startPump(uint32_t nowMs) {
  pumpOn_ = true;
  pumpSince_ = nowMs;
  if (cycles_ < 0xFFFF) ++cycles_;
}

void FloodController::stopPump(uint32_t nowMs) {
  if (pumpOn_) pumpAccumMs_ += since(nowMs, pumpSince_);
  pumpOn_ = false;
  haveStopped_ = true;
  stopSince_ = nowMs;
}

void FloodController::enterLock(FloodState lock, FloodReason reason, uint32_t nowMs) {
  state_ = lock;
  reason_ = reason;
  haveDrySince_ = false;
  (void)nowMs;
}

void FloodController::update(uint32_t nowMs, uint32_t moistureMv) {
  // 1) El modo forzado caduca solo: nunca se queda la bomba forzada porque el
  //    usuario cerro el movil.
  if (mode_ != FloodMode::Auto && since(nowMs, modeSince_) >= cfg_.forceTimeoutMs) {
    mode_ = FloodMode::Auto;
    reason_ = FloodReason::ForceExpired;
    // Si el forzado dejo la bomba en marcha, la maquina automatica toma el
    // relevo con esa marcha ya contada en MIN_ON/MAX_ON.
    state_ = pumpOn_ ? FloodState::Pumping : FloodState::Idle;
    haveDrySince_ = false;
  }

  // 2) Fail-safe de lectura: sonda desconectada o cable roto no puede dejar la
  //    bomba encendida. Hacen falta varias lecturas malas seguidas para no
  //    reaccionar a un pico de ruido.
  if (!validReading(moistureMv)) {
    if (invalidCount_ < 0xFFFF) ++invalidCount_;
    readingValid_ = false;
    if (invalidCount_ >= cfg_.invalidReadings) {
      if (pumpOn_) stopPump(nowMs);
      state_ = FloodState::Invalid;
      reason_ = FloodReason::ReadingInvalid;
      refreshStatus(nowMs);
      return;
    }
    refreshStatus(nowMs);
    return;
  }
  if (invalidCount_ > 0 || state_ == FloodState::Invalid) {
    invalidCount_ = 0;
    if (state_ == FloodState::Invalid) {
      // Un fallo de sonda no es un ciclo de bombeo: para rearmar hace falta
      // volver a leer seco de forma sostenida.
      enterLock(FloodState::FaultLock, FloodReason::ReadingRestored, nowMs);
    }
  }
  readingValid_ = true;

  // 3) Histeresis: el juicio solo cambia al cruzar los umbrales exteriores.
  if (moistureMv <= cfg_.wetOnMv) {
    wet_ = true;
  } else if (moistureMv >= cfg_.dryOffMv) {
    wet_ = false;
  }

  // 4) Tope de un ciclo de bombeo (MAX_ON). Se evalua ANTES que MIN_ON y que
  //    cualquier otra regla: el tope gana siempre. MIN_ON solo puede retrasar
  //    la parada por seco, nunca mantener la bomba mas alla de este tope.
  //    En modo automatico NO es un bloqueo: cierra el ciclo, deja descansar al
  //    menos MIN_OFF y, si la sonda sigue mojada, vuelve a intentarlo. Asi una
  //    inundacion grande se achica en tandas sin freir el motor.
  //    El unico tope duro es el limite de ciclos (ver Idle).
  if (pumpOn_ && since(nowMs, pumpSince_) >= cfg_.maxOnMs) {
    stopPump(nowMs);
    if (mode_ == FloodMode::Auto) {
      state_ = FloodState::Settling;
      reason_ = FloodReason::MaxOnCycleEnd;
    } else {
      // Forzado: una orden manual no debe crear un bucle. El corte deja la
      // bomba apagada hasta que el usuario cambie de modo o el forzado caduque.
      forceCut_ = true;
      state_ = FloodState::Idle;
      reason_ = FloodReason::MaxOnProtection;
      haveDrySince_ = false;
    }
    refreshStatus(nowMs);
    return;
  }

  // 5) Modos forzados (comisionamiento). No saltan MIN_ON/MIN_OFF porque son
  //    una orden manual, pero si respetan MAX_ON (paso 4).
  if (mode_ == FloodMode::ForceOn) {
    if (!pumpOn_ && !forceCut_) {
      startPump(nowMs);
      reason_ = FloodReason::ForcedOn;
    }
    // Tras el corte por MAX_ON la bomba esta parada y no se re-arranca sola: el
    // estado lo dice tal cual. Antes se publicaba BOMBA ON con la bomba apagada
    // (visto en el log de la placa).
    state_ = pumpOn_ ? FloodState::Pumping : FloodState::Idle;
    refreshStatus(nowMs);
    return;
  }
  if (mode_ == FloodMode::ForceOff) {
    if (pumpOn_) {
      stopPump(nowMs);
      reason_ = FloodReason::ForcedOff;
    }
    state_ = FloodState::Idle;
    haveDrySince_ = false;
    refreshStatus(nowMs);
    return;
  }

  // 6) Maquina automatica.
  switch (state_) {
    case FloodState::Idle:
      if (wet_ && minOffElapsed(nowMs)) {
        if (cyclesAllowed()) {
          startPump(nowMs);
          state_ = FloodState::Pumping;
          reason_ = FloodReason::StartedWet;
        } else {
          enterLock(FloodState::CycleLock, FloodReason::CycleLimit, nowMs);
        }
      }
      break;

    case FloodState::Pumping:
      if (wet_) {
        break;
      }
      if (since(nowMs, pumpSince_) >= cfg_.minOnMs) {
        stopPump(nowMs);
        state_ = FloodState::Settling;
        reason_ = FloodReason::StoppedDry;
      } else {
        reason_ = FloodReason::MinOnHold;
      }
      break;

    case FloodState::Settling:
      if (since(nowMs, stopSince_) >= cfg_.settleMs) {
        state_ = FloodState::Idle;
        reason_ = FloodReason::SettleDone;
      }
      break;

    case FloodState::FaultLock:
    case FloodState::CycleLock:
      // Para rearmar hace falta ver seco de forma sostenida, no un pico.
      if (moistureMv >= cfg_.dryOffMv) {
        if (!haveDrySince_) {
          drySince_ = nowMs;
          haveDrySince_ = true;
        } else if (since(nowMs, drySince_) >= cfg_.settleMs) {
          state_ = FloodState::Idle;
          reason_ = FloodReason::Rearmed;
          haveDrySince_ = false;
        }
      } else {
        haveDrySince_ = false;
      }
      break;

    case FloodState::Invalid:
      // Se sale por el bloque de lectura valida (paso 2).
      break;
  }

  refreshStatus(nowMs);
}

void FloodController::refreshStatus(uint32_t nowMs) {
  status_.state = state_;
  status_.reason = reason_;
  status_.mode = mode_;
  status_.pumpOn = pumpOn_;
  status_.wet = wet_;
  status_.readingValid = readingValid_;
  status_.cycles = cycles_;

  if (pumpOn_) {
    const uint32_t on = since(nowMs, pumpSince_);
    status_.pumpOnMs = on;
    status_.pumpRemainingMs = (cfg_.maxOnMs > on) ? (cfg_.maxOnMs - on) : 0;
    status_.totalPumpMs = pumpAccumMs_ + on;
  } else {
    status_.pumpOnMs = 0;
    status_.pumpRemainingMs = 0;
    status_.totalPumpMs = pumpAccumMs_;
  }

  // La cuenta de "reintento en N s" solo tiene sentido en automatico: en los
  // modos forzados no hay reintento, y anunciarlo era mentir en la pagina.
  if (!pumpOn_ && haveStopped_ && mode_ == FloodMode::Auto) {
    const uint32_t off = since(nowMs, stopSince_);
    status_.offRemainingMs = (cfg_.minOffMs > off) ? (cfg_.minOffMs - off) : 0;
  } else {
    status_.offRemainingMs = 0;
  }

  // Deteccion: SOLO del latch de histeresis y de si la lectura es valida.
  // Nunca se deriva del estado de la maquina (era el fallo reportado: la pagina
  // decia SECO con la sonda en el agua porque estaba en descanso).
  status_.detection = !readingValid_ ? FloodDetection::Invalid
                                     : (wet_ ? FloodDetection::Wet : FloodDetection::Dry);

  // Motivo del apagado, si hay algo que retiene la bomba.
  if (pumpOn_) {
    status_.blockedBy = FloodBlock::None;
  } else if (state_ == FloodState::Invalid || state_ == FloodState::FaultLock) {
    status_.blockedBy = FloodBlock::Sensor;
  } else if (state_ == FloodState::CycleLock) {
    status_.blockedBy = FloodBlock::Cycles;
  } else if (status_.offRemainingMs > 0) {
    status_.blockedBy = FloodBlock::MinOff;
  } else {
    status_.blockedBy = FloodBlock::None;
  }

  if (mode_ != FloodMode::Auto) {
    const uint32_t held = since(nowMs, modeSince_);
    status_.forceRemainingMs =
        (cfg_.forceTimeoutMs > held) ? (cfg_.forceTimeoutMs - held) : 0;
  } else {
    status_.forceRemainingMs = 0;
  }
}
