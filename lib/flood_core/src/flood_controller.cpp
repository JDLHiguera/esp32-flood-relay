#include "flood_controller.h"

FloodController::FloodController(const FloodSettings& settings) : cfg_(settings) {}

void FloodController::setSettings(const FloodSettings& settings) {
  // Solo cambian los umbrales/tiempos; el estado y los cronometros se
  // mantienen, de modo que recalibrar no arranca ni para la bomba.
  cfg_ = settings;
}

bool FloodController::minOffElapsed(uint32_t nowMs) const {
  return !haveStopped_ || since(nowMs, stopSince_) >= cfg_.minOffMs;
}

void FloodController::startPump(uint32_t nowMs) {
  state_ = FloodState::Pumping;
  reason_ = FloodReason::StartedWet;
  pumpSince_ = nowMs;
}

void FloodController::update(uint32_t nowMs, uint32_t moistureMv) {
  // Histeresis: el juicio solo cambia al cruzar los umbrales exteriores.
  if (moistureMv <= cfg_.wetOnMv) {
    wet_ = true;
  } else if (moistureMv >= cfg_.dryOffMv) {
    wet_ = false;
  }

  switch (state_) {
    case FloodState::Idle:
      if (wet_ && minOffElapsed(nowMs)) startPump(nowMs);
      break;

    case FloodState::Pumping:
      // La seguridad manda: MAX_ON se comprueba antes que el umbral de seco.
      if (since(nowMs, pumpSince_) >= cfg_.maxOnMs) {
        state_ = FloodState::FaultLock;
        reason_ = FloodReason::MaxOnProtection;
        haveStopped_ = true;
        stopSince_ = nowMs;
        haveDrySince_ = false;
      } else if (wet_) {
        break;
      } else if (since(nowMs, pumpSince_) >= cfg_.minOnMs) {
        state_ = FloodState::Settling;
        reason_ = FloodReason::StoppedDry;
        haveStopped_ = true;
        stopSince_ = nowMs;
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
  }

  refreshStatus(nowMs);
}

void FloodController::refreshStatus(uint32_t nowMs) {
  status_.state = state_;
  status_.reason = reason_;
  status_.pumpOn = (state_ == FloodState::Pumping);
  status_.wet = wet_;

  if (status_.pumpOn) {
    const uint32_t on = since(nowMs, pumpSince_);
    status_.pumpOnMs = on;
    status_.pumpRemainingMs = (cfg_.maxOnMs > on) ? (cfg_.maxOnMs - on) : 0;
  } else {
    status_.pumpOnMs = 0;
    status_.pumpRemainingMs = 0;
  }

  if (!status_.pumpOn && haveStopped_) {
    const uint32_t off = since(nowMs, stopSince_);
    status_.offRemainingMs = (cfg_.minOffMs > off) ? (cfg_.minOffMs - off) : 0;
  } else {
    status_.offRemainingMs = 0;
  }
}
