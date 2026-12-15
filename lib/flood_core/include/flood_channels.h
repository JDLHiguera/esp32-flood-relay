// ---------------------------------------------------------------------------
// flood_channels.h - Canales de comunicacion entre el lazo de control y la web.
//
// Modulo PURO: ninguna de estas clases bloquea ni crea hilos. El llamante
// aporta la exclusion mutua (en el firmware, un mutex de FreeRTOS; en los
// tests, std::mutex), de modo que la misma logica se prueba en el host.
//
//   web  --publish(params)-->  FloodConfigChannel  --poll()-->  lazo
//   lazo --publish(estado)-->  FloodTelemetryChannel --snapshot()--> web
//   web  --push(orden)---->    FloodCommandQueue   --pop()-->   lazo
//
// El lazo de control es el unico que escribe el rele y el unico que lee el
// ADC, y nunca espera a la red: si no hay clientes WiFi, sigue igual.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

#include "flood_controller.h"
#include "flood_params.h"

// Resultado de la ultima orden de calibracion, para poder contarlo en la web.
enum class FloodCalResult : uint8_t {
  None = 0,
  Ok = 1,
  GapTooSmall = 2,
  Inverted = 3,
  StorageError = 4
};

// Foto completa del estado que publica el lazo cada ciclo.
struct FloodTelemetry {
  uint32_t moistureMv = 0;
  FloodStatus status;
  uint32_t uptimeMs = 0;
  uint32_t dryCaptureMv = 0;
  uint32_t wetCaptureMv = 0;
  bool calibrated = false;
  bool apUp = false;
  uint8_t apClients = 0;
  FloodCalResult lastCalResult = FloodCalResult::None;
  uint32_t lastCalValueMv = 0;
  uint32_t lastCalAtMs = 0;
};

// Ordenes que la web (o el puerto serie) encola para el lazo de control.
// Ninguna toca el rele directamente: la maquina de estados decide.
enum class FloodCommandKind : uint8_t {
  None = 0,
  CaptureDry,
  CaptureWet,
  FactoryReset,
  ModeAuto,
  ModeOn,
  ModeOff
};

// Params publicados por el escritor (web/serie) y consumidos por el lazo.
class FloodConfigChannel {
 public:
  void publish(const FloodParams& params) {
    params_ = params;
    ++version_;
  }

  // true si hay una version nueva que el lazo todavia no ha aplicado.
  bool poll(FloodParams& out) {
    if (consumed_ == version_) return false;
    consumed_ = version_;
    out = params_;
    return true;
  }

  FloodParams current() const { return params_; }
  uint32_t version() const { return version_; }

 private:
  FloodParams params_ = floodFactoryParams();
  uint32_t version_ = 0;
  uint32_t consumed_ = 0;
};

class FloodTelemetryChannel {
 public:
  void publish(const FloodTelemetry& telemetry) {
    telemetry_ = telemetry;
    ++version_;
  }

  FloodTelemetry snapshot() const { return telemetry_; }
  uint32_t version() const { return version_; }

 private:
  FloodTelemetry telemetry_;
  uint32_t version_ = 0;
};

// Cola pequena (8 ordenes): si el usuario machaca el boton, las ordenes
// sobrantes se descartan en vez de crecer sin control.
class FloodCommandQueue {
 public:
  static constexpr uint8_t kCapacity = 8;

  bool push(FloodCommandKind kind) {
    if (kind == FloodCommandKind::None || count_ >= kCapacity) return false;
    buffer_[tail_] = kind;
    tail_ = static_cast<uint8_t>((tail_ + 1) % kCapacity);
    ++count_;
    return true;
  }

  bool pop(FloodCommandKind& out) {
    if (count_ == 0) return false;
    out = buffer_[head_];
    head_ = static_cast<uint8_t>((head_ + 1) % kCapacity);
    --count_;
    return true;
  }

  uint8_t size() const { return count_; }

 private:
  FloodCommandKind buffer_[kCapacity] = {};
  uint8_t head_ = 0;
  uint8_t tail_ = 0;
  uint8_t count_ = 0;
};
