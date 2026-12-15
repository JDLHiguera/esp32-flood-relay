#include "flood_hold.h"

FloodHoldDetector::FloodHoldDetector(uint32_t holdMs) : holdMs_(holdMs) {}

bool FloodHoldDetector::update(uint32_t nowMs, bool pressed) {
  if (!pressed) {
    pressed_ = false;
    fired_ = false;
    return false;
  }
  if (!pressed_) {
    pressed_ = true;
    sinceMs_ = nowMs;
    fired_ = false;
    return false;
  }
  if (!fired_ && static_cast<uint32_t>(nowMs - sinceMs_) >= holdMs_) {
    fired_ = true;
    return true;
  }
  return false;
}
