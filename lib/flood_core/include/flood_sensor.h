// ---------------------------------------------------------------------------
// flood_sensor.h - Procesado puro de la senal de la sonda (sin Arduino).
// ---------------------------------------------------------------------------
#pragma once

#include <stddef.h>
#include <stdint.h>

// Media recortada: ordena las muestras in situ y promedia solo las centrales,
// descartando 'trim' por cada lado. Sirve para que un pico del ADC (ruido,
// bomba arrancando) no mueva la lectura.
uint32_t floodTrimmedMean(uint16_t* samples, size_t count, size_t trim);

struct FloodThresholds {
  uint32_t wetOnMv;  // <= este valor: mojado
  uint32_t dryOffMv; // >= este valor: seco
};

// Deriva los umbrales con histeresis a partir de dos capturas en sitio.
// Devuelve false si las capturas no sirven (separacion menor que
// FLOOD_MIN_CAL_GAP_MV o invertidas: la sonda es inversa, seco > mojado).
bool floodThresholdsFromCaptures(uint32_t dryCaptureMv, uint32_t wetCaptureMv,
                                FloodThresholds& out);
