#include "flood_sensor.h"

#include "flood_config.h"

uint32_t floodTrimmedMean(uint16_t* samples, size_t count, size_t trim) {
  if (samples == nullptr || count == 0) return 0;
  if (trim * 2 >= count) trim = 0;

  for (size_t i = 1; i < count; ++i) {
    const uint16_t value = samples[i];
    size_t j = i;
    while (j > 0 && samples[j - 1] > value) {
      samples[j] = samples[j - 1];
      --j;
    }
    samples[j] = value;
  }

  uint32_t sum = 0;
  size_t used = 0;
  for (size_t i = trim; i < count - trim; ++i) {
    sum += samples[i];
    ++used;
  }
  return used == 0 ? 0 : sum / used;
}

bool floodThresholdsFromCaptures(uint32_t dryCaptureMv, uint32_t wetCaptureMv,
                                FloodThresholds& out) {
  if (dryCaptureMv <= wetCaptureMv) return false;
  const uint32_t span = dryCaptureMv - wetCaptureMv;
  if (span < FLOOD_MIN_CAL_GAP_MV) return false;

  out.wetOnMv = wetCaptureMv + (span * FLOOD_CAL_WET_PCT) / 100;
  out.dryOffMv = wetCaptureMv + (span * FLOOD_CAL_DRY_PCT) / 100;
  return true;
}
