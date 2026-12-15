// ---------------------------------------------------------------------------
// Tests de host: maquina de estados pura, validacion de parametros, canales de
// comunicacion con la web y concurrencia config<->lazo.
//
//   pio test -e native
//
// Los tiempos de los tests son cortos (MIN_ON=1 s, MIN_OFF=4 s, MAX_ON=10 s)
// para que la simulacion corra rapido; la logica es la misma que en produccion.
// ---------------------------------------------------------------------------
#include <unity.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#include "flood_channels.h"
#include "flood_config.h"
#include "flood_controller.h"
#include "flood_hold.h"
#include "flood_params.h"
#include "flood_sensor.h"

namespace {

constexpr uint32_t WET_MV = 300;    // claramente mojado con los umbrales de test
constexpr uint32_t DRY_MV = 2800;   // claramente seco
constexpr uint32_t BAND_MV = 2200;  // dentro de la banda de histeresis
constexpr uint32_t DT_MS = 10;      // paso de simulacion

FloodSettings testSettings() {
  FloodSettings s;
  s.wetOnMv = 1800;
  s.dryOffMv = 2500;
  s.minOnMs = 1000;
  s.minOffMs = 4000;
  s.maxOnMs = 10000;
  s.settleMs = 500;
  s.maxCycles = 0;
  s.invalidReadings = 5;
  s.forceTimeoutMs = 600000;
  return s;
}

struct Interval {
  uint32_t start;
  uint32_t end;
};

// Banco de pruebas: alimenta la maquina con (tiempo, mV) y registra cada
// flanco del rele, igual que lo haria el lazo del firmware.
class Sim {
 public:
  explicit Sim(const FloodSettings& settings, uint32_t nowMs = 0)
      : controller_(settings), now_(nowMs) {}

  void step(uint32_t mv) {
    now_ += DT_MS;
    controller_.update(now_, mv);
    const bool pump = controller_.status().pumpOn;
    if (pump != pump_) {
      if (pump) {
        onStart_ = now_;
      } else {
        Interval iv;
        iv.start = onStart_;
        iv.end = now_;
        onIntervals_.push_back(iv);
      }
      pump_ = pump;
      ++transitions_;
    }
  }

  void run(uint32_t mv, uint32_t durationMs) {
    const uint32_t end = now_ + durationMs;
    while (static_cast<int32_t>(end - now_) >= static_cast<int32_t>(DT_MS)) {
      step(mv);
    }
  }

  void setMode(FloodMode mode) { controller_.setMode(mode, now_); }

  const FloodStatus& status() const { return controller_.status(); }
  const std::vector<Interval>& onIntervals() const { return onIntervals_; }
  uint32_t transitions() const { return transitions_; }
  uint32_t now() const { return now_; }

 private:
  FloodController controller_;
  uint32_t now_;
  bool pump_ = false;
  uint32_t onStart_ = 0;
  uint32_t transitions_ = 0;
  std::vector<Interval> onIntervals_;
};

template <typename Enum>
int asInt(Enum value) {
  return static_cast<int>(value);
}

uint32_t intervalLength(const Interval& iv) { return iv.end - iv.start; }

// ---------------------------------------------------------------------------
// Arranque
// ---------------------------------------------------------------------------

void test_pump_is_off_before_any_reading() {
  FloodController controller(testSettings());
  const FloodStatus& st = controller.status();
  TEST_ASSERT_FALSE(st.pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodState::Idle), asInt(st.state));
  TEST_ASSERT_EQUAL(asInt(FloodReason::BootIdle), asInt(st.reason));
  TEST_ASSERT_EQUAL(asInt(FloodMode::Auto), asInt(st.mode));
  TEST_ASSERT_EQUAL_UINT16(0, st.cycles);
}

// ---------------------------------------------------------------------------
// Histeresis
// ---------------------------------------------------------------------------

void test_hysteresis_starts_only_below_wet_threshold() {
  FloodSettings s = testSettings();
  Sim sim(s);

  sim.run(DRY_MV, 5000);
  TEST_ASSERT_EQUAL(0u, sim.transitions());

  sim.run(BAND_MV, 5000);  // dentro de la banda: no arranca
  TEST_ASSERT_EQUAL(0u, sim.transitions());
  TEST_ASSERT_FALSE(sim.status().pumpOn);

  sim.run(WET_MV, 200);  // cruza el umbral de mojado
  TEST_ASSERT_TRUE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(1u, sim.transitions());

  sim.run(BAND_MV, 5000);  // vuelve a la banda: la bomba sigue (histeresis)
  TEST_ASSERT_TRUE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(1u, sim.transitions());

  sim.run(DRY_MV, 2000);  // cruza el umbral de seco: para
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(2u, sim.transitions());

  sim.run(BAND_MV, 20000);  // otra vez en la banda: no rearranca
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(2u, sim.transitions());
}

void test_low_voltage_means_water() {
  // La sonda es inversa. Con los umbrales de fabrica, un valor de agua real
  // debe arrancar la bomba y un valor seco debe pararla.
  FloodSettings s = floodSettingsFromParams(floodFactoryParams());
  Sim sim(s);

  sim.run(2259, 3000);  // valor medido en seco
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  sim.run(142, 300);  // valor medido empapada
  TEST_ASSERT_TRUE(sim.status().pumpOn);
  sim.run(2259, 15000);  // se seca: para en cuanto se cumple MIN_ON (8 s)
  TEST_ASSERT_FALSE(sim.status().pumpOn);
}

// ---------------------------------------------------------------------------
// MIN_ON / MIN_OFF
// ---------------------------------------------------------------------------

void test_min_on_holds_pump_until_minimum_run_time() {
  FloodSettings s = testSettings();
  Sim sim(s);

  sim.run(WET_MV, 300);  // arranca
  TEST_ASSERT_TRUE(sim.status().pumpOn);

  sim.run(DRY_MV, 10000);  // la sonda se seca a los 300 ms de marcha
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(1u, sim.onIntervals().size());

  const uint32_t onMs = intervalLength(sim.onIntervals()[0]);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.minOnMs, onMs);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(s.minOnMs + 5 * DT_MS, onMs);
}

void test_min_off_delays_restart() {
  FloodSettings s = testSettings();
  Sim sim(s);

  sim.run(WET_MV, 3000);
  TEST_ASSERT_TRUE(sim.status().pumpOn);
  sim.run(DRY_MV, 6000);  // para (MIN_ON cumplido) y espera MIN_OFF
  TEST_ASSERT_FALSE(sim.status().pumpOn);

  sim.run(WET_MV, 30000);  // el agua vuelve enseguida
  TEST_ASSERT_EQUAL(2u, sim.onIntervals().size());

  const uint32_t offMs = sim.onIntervals()[1].start - sim.onIntervals()[0].end;
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.minOffMs, offMs);
}

// ---------------------------------------------------------------------------
// MAX_ON (proteccion de marcha en seco)
// ---------------------------------------------------------------------------

void test_max_on_cuts_pump_and_requires_dry_to_rearm() {
  FloodSettings s = testSettings();
  Sim sim(s);

  sim.run(WET_MV, 60000);  // mojado permanente: la bomba no puede seguir
  TEST_ASSERT_EQUAL(1u, sim.onIntervals().size());
  const uint32_t onMs = intervalLength(sim.onIntervals()[0]);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.maxOnMs, onMs);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(s.maxOnMs + 5 * DT_MS, onMs);
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodState::FaultLock), asInt(sim.status().state));

  sim.run(WET_MV, 120000);  // sigue mojada: no rearranca
  TEST_ASSERT_EQUAL(1u, sim.onIntervals().size());

  sim.run(DRY_MV, 3000);  // lectura seca sostenida: se rearma
  TEST_ASSERT_EQUAL(asInt(FloodState::Idle), asInt(sim.status().state));
  TEST_ASSERT_EQUAL(asInt(FloodReason::Rearmed), asInt(sim.status().reason));

  sim.run(WET_MV, 500);  // vuelve el agua: arranca otra vez
  TEST_ASSERT_TRUE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodReason::StartedWet), asInt(sim.status().reason));
}

// ---------------------------------------------------------------------------
// Sensor que oscila: el rele no debe hacer chatter
// ---------------------------------------------------------------------------

void test_oscillating_sensor_does_not_chatter() {
  FloodSettings s = testSettings();
  Sim sim(s);

  const uint32_t totalMs = 10u * 60u * 1000u;  // 10 minutos de oleaje
  uint32_t elapsedMs = 0;
  while (elapsedMs < totalMs) {
    sim.run(WET_MV, 200);
    sim.run(DRY_MV, 200);
    elapsedMs += 400;
  }

  const std::vector<Interval>& iv = sim.onIntervals();
  std::printf("[osc] 600 s de sonda oscilando: arranques=%u flancos=%u\n",
              static_cast<unsigned>(iv.size()), static_cast<unsigned>(sim.transitions()));

  // Cada ciclo completo cuesta al menos MIN_ON + MIN_OFF.
  const uint32_t maxStarts = totalMs / (s.minOnMs + s.minOffMs) + 2;
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(maxStarts, static_cast<uint32_t>(iv.size()));
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(1u, static_cast<uint32_t>(iv.size()));

  for (size_t i = 0; i < iv.size(); ++i) {
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.minOnMs, intervalLength(iv[i]));
    if (i + 1 < iv.size()) {
      const uint32_t offMs = iv[i + 1].start - iv[i].end;
      TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.minOffMs, offMs);
    }
  }
}

// ---------------------------------------------------------------------------
// Desbordamiento de millis()
// ---------------------------------------------------------------------------

void test_millis_rollover_does_not_break_timers() {
  FloodSettings s = testSettings();
  Sim sim(s, 0xFFFFFF00u);  // arranca ~250 ms antes del desbordamiento

  sim.run(WET_MV, 30000);
  TEST_ASSERT_EQUAL(1u, sim.onIntervals().size());
  const uint32_t onMs = intervalLength(sim.onIntervals()[0]);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.maxOnMs, onMs);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(s.maxOnMs + 5 * DT_MS, onMs);
  TEST_ASSERT_FALSE(sim.status().pumpOn);
}

// ---------------------------------------------------------------------------
// Limite de ciclos
// ---------------------------------------------------------------------------

void test_cycle_limit_stops_pump_and_requires_dry() {
  FloodSettings s = testSettings();
  s.maxCycles = 2;
  s.minOffMs = 500;
  s.settleMs = 100;
  Sim sim(s);

  sim.run(WET_MV, 2000);
  sim.run(DRY_MV, 5000);
  sim.run(WET_MV, 2000);
  sim.run(DRY_MV, 5000);
  TEST_ASSERT_EQUAL(2u, sim.onIntervals().size());
  TEST_ASSERT_EQUAL_UINT16(2, sim.status().cycles);

  // Tercer intento con agua: no arranca, queda bloqueado por ciclos.
  sim.run(WET_MV, 10000);
  TEST_ASSERT_EQUAL(2u, sim.onIntervals().size());
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodState::CycleLock), asInt(sim.status().state));
  TEST_ASSERT_EQUAL(asInt(FloodReason::CycleLimit), asInt(sim.status().reason));

  // Se seca: se rearma, pero sin ciclos disponibles vuelve a bloquearse.
  sim.run(DRY_MV, 5000);
  TEST_ASSERT_EQUAL(asInt(FloodState::Idle), asInt(sim.status().state));
  sim.run(WET_MV, 3000);
  TEST_ASSERT_EQUAL(asInt(FloodState::CycleLock), asInt(sim.status().state));
  TEST_ASSERT_EQUAL(2u, sim.onIntervals().size());
}

// ---------------------------------------------------------------------------
// Modo forzado
// ---------------------------------------------------------------------------

void test_forced_on_starts_pump_and_expires_to_auto() {
  FloodSettings s = testSettings();
  s.forceTimeoutMs = 3000;
  Sim sim(s);

  sim.run(DRY_MV, 1000);  // seco: la bomba esta apagada
  TEST_ASSERT_FALSE(sim.status().pumpOn);

  sim.setMode(FloodMode::ForceOn);
  sim.run(DRY_MV, 500);
  TEST_ASSERT_TRUE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodMode::ForceOn), asInt(sim.status().mode));
  TEST_ASSERT_GREATER_THAN_UINT32(0, sim.status().forceRemainingMs);

  sim.run(DRY_MV, 4000);  // caduca solo a los 3 s y vuelve a AUTO
  TEST_ASSERT_EQUAL(asInt(FloodMode::Auto), asInt(sim.status().mode));
  TEST_ASSERT_FALSE(sim.status().pumpOn);  // seco + MIN_ON cumplido: para
  TEST_ASSERT_EQUAL_UINT32(0, sim.status().forceRemainingMs);
}

void test_forced_off_keeps_pump_off_even_wet() {
  FloodSettings s = testSettings();
  s.forceTimeoutMs = 5000;
  Sim sim(s);

  sim.run(WET_MV, 1000);
  TEST_ASSERT_TRUE(sim.status().pumpOn);

  sim.setMode(FloodMode::ForceOff);
  sim.run(WET_MV, 2000);
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodMode::ForceOff), asInt(sim.status().mode));

  sim.run(WET_MV, 6000);  // caduca: vuelve a AUTO y, con agua, rearranca
  TEST_ASSERT_EQUAL(asInt(FloodMode::Auto), asInt(sim.status().mode));
  TEST_ASSERT_TRUE(sim.status().pumpOn);
}

void test_forced_on_respects_max_on() {
  FloodSettings s = testSettings();
  s.forceTimeoutMs = 60000;
  Sim sim(s);

  sim.setMode(FloodMode::ForceOn);
  sim.run(DRY_MV, 30000);  // forzado permanente sobre seco
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodReason::MaxOnProtection), asInt(sim.status().reason));
  TEST_ASSERT_EQUAL(asInt(FloodMode::ForceOn), asInt(sim.status().mode));
}

// ---------------------------------------------------------------------------
// Lectura invalida (fail-safe)
// ---------------------------------------------------------------------------

void test_invalid_reading_cuts_pump_and_recovers() {
  FloodSettings s = testSettings();
  Sim sim(s);

  sim.run(WET_MV, 2000);
  TEST_ASSERT_TRUE(sim.status().pumpOn);

  for (int i = 0; i < 4; ++i) sim.step(4000);  // fuera de rango, pero no 5 seguidas
  TEST_ASSERT_TRUE(sim.status().pumpOn);
  TEST_ASSERT_NOT_EQUAL(asInt(FloodState::Invalid), asInt(sim.status().state));

  sim.step(4000);  // quinta lectura mala: corte
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_FALSE(sim.status().readingValid);
  TEST_ASSERT_EQUAL(asInt(FloodState::Invalid), asInt(sim.status().state));
  TEST_ASSERT_EQUAL(asInt(FloodReason::ReadingInvalid), asInt(sim.status().reason));

  sim.run(WET_MV, 6000);  // vuelve la lectura buena: recupera y rearranca
  TEST_ASSERT_TRUE(sim.status().readingValid);
  TEST_ASSERT_TRUE(sim.status().pumpOn);
}

// ---------------------------------------------------------------------------
// Validacion de parametros y valores de fabrica
// ---------------------------------------------------------------------------

void test_parameter_validation_ranges() {
  FloodParamError err;
  FloodParams p = floodFactoryParams();
  TEST_ASSERT_TRUE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::None), asInt(err.field));

  p = floodFactoryParams();
  p.wetOnMv = 4000;
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::WetOnMv), asInt(err.field));

  p = floodFactoryParams();
  p.dryOffMv = 5000;
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::DryOffMv), asInt(err.field));

  p = floodFactoryParams();
  p.dryOffMv = p.wetOnMv + 100;  // banda insuficiente
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::Hysteresis), asInt(err.field));

  p = floodFactoryParams();
  p.minOnMs = 1000;  // por debajo de 2 s
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::MinOn), asInt(err.field));

  p = floodFactoryParams();
  p.minOffMs = 4000000;
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::MinOff), asInt(err.field));

  p = floodFactoryParams();
  p.maxOnMs = 5000;
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::MaxOn), asInt(err.field));

  p = floodFactoryParams();
  p.settleMs = 61000;
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::Settle), asInt(err.field));

  p = floodFactoryParams();
  p.minOnMs = 20000;
  p.maxOnMs = 20000;  // MAX_ON no puede ser <= MIN_ON
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::MaxOnVsMinOn), asInt(err.field));

  p = floodFactoryParams();
  p.maxCycles = FLOOD_P_MAX_CYCLES_MAX + 1;
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::MaxCycles), asInt(err.field));

  p = floodFactoryParams();
  std::strcpy(p.apPassword, "corta");
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::ApPassword), asInt(err.field));

  p = floodFactoryParams();
  std::strcpy(p.apPassword, "12345678");
  TEST_ASSERT_TRUE(floodValidateParams(p, err));

  // Los rangos aceptados por la web son los mismos que valida el modulo.
  p = floodFactoryParams();
  p.minOnMs = FLOOD_P_MIN_ON_MS_MIN;
  p.minOffMs = FLOOD_P_MIN_OFF_MS_MIN;
  p.maxOnMs = FLOOD_P_MAX_ON_MS_MAX;
  p.settleMs = FLOOD_P_SETTLE_MS_MIN;
  p.maxCycles = FLOOD_P_MAX_CYCLES_MAX;
  TEST_ASSERT_TRUE(floodValidateParams(p, err));
}

void test_factory_defaults_come_from_measured_captures() {
  const FloodParams p = floodFactoryParams();
  FloodParamError err;

  TEST_ASSERT_EQUAL_UINT32(2259, FLOOD_FACTORY_CAPTURE_DRY_MV);
  TEST_ASSERT_EQUAL_UINT32(142, FLOOD_FACTORY_CAPTURE_WET_MV);
  TEST_ASSERT_EQUAL_UINT32(777, p.wetOnMv);
  TEST_ASSERT_EQUAL_UINT32(1623, p.dryOffMv);

  FloodThresholds th;
  TEST_ASSERT_TRUE(
      floodThresholdsFromCaptures(FLOOD_FACTORY_CAPTURE_DRY_MV, FLOOD_FACTORY_CAPTURE_WET_MV, th));
  TEST_ASSERT_EQUAL_UINT32(th.wetOnMv, p.wetOnMv);
  TEST_ASSERT_EQUAL_UINT32(th.dryOffMv, p.dryOffMv);

  TEST_ASSERT_EQUAL_UINT32(FLOOD_MIN_ON_MS, p.minOnMs);
  TEST_ASSERT_EQUAL_UINT32(FLOOD_MIN_OFF_MS, p.minOffMs);
  TEST_ASSERT_EQUAL_UINT32(FLOOD_MAX_ON_MS, p.maxOnMs);
  TEST_ASSERT_EQUAL_UINT32(FLOOD_SETTLE_MS, p.settleMs);
  TEST_ASSERT_EQUAL_UINT16(FLOOD_MAX_CYCLES, p.maxCycles);
  TEST_ASSERT_TRUE(std::strcmp(p.apPassword, FLOOD_AP_DEFAULT_PASSWORD) == 0);
  TEST_ASSERT_TRUE(floodValidateParams(p, err));

  const FloodSettings s = floodSettingsFromParams(p);
  TEST_ASSERT_EQUAL_UINT32(p.dryOffMv, s.dryOffMv);
  TEST_ASSERT_EQUAL_UINT16(FLOOD_INVALID_READINGS, s.invalidReadings);
  TEST_ASSERT_EQUAL_UINT32(FLOOD_FORCE_TIMEOUT_MS, s.forceTimeoutMs);
}

void test_defaults_are_coherent() {
  // Carga inductiva (taladro): nada de ciclos cortos de fabrica.
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(5000, FLOOD_MIN_ON_MS);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(10000, FLOOD_MIN_OFF_MS);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(FLOOD_SETTLE_MS, FLOOD_MIN_OFF_MS);
  TEST_ASSERT_GREATER_THAN_UINT32(FLOOD_MIN_ON_MS, FLOOD_MAX_ON_MS);
  // El forzado no puede durar para siempre.
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(15u * 60u * 1000u, FLOOD_FORCE_TIMEOUT_MS);
}

// ---------------------------------------------------------------------------
// Detector de pulsacion larga (boton BOOT)
// ---------------------------------------------------------------------------

void test_boot_button_hold_detector() {
  FloodHoldDetector detector(5000);
  TEST_ASSERT_FALSE(detector.update(0, false));
  TEST_ASSERT_FALSE(detector.update(1000, true));
  TEST_ASSERT_FALSE(detector.update(5999, true));
  TEST_ASSERT_TRUE(detector.update(6000, true));    // 5 s pulsado
  TEST_ASSERT_FALSE(detector.update(7000, true));   // solo dispara una vez
  TEST_ASSERT_FALSE(detector.update(7100, false));  // suelta
  TEST_ASSERT_FALSE(detector.update(7200, true));   // nueva pulsacion
  TEST_ASSERT_TRUE(detector.update(12500, true));
}

// ---------------------------------------------------------------------------
// Canales web <-> lazo
// ---------------------------------------------------------------------------

void test_config_channel_publishes_whole_struct() {
  FloodConfigChannel channel;
  FloodParams current = channel.current();
  TEST_ASSERT_EQUAL_UINT32(floodFactoryParams().wetOnMv, current.wetOnMv);

  FloodParams incoming;
  TEST_ASSERT_FALSE(channel.poll(incoming));  // nada nuevo al principio

  FloodParams changed = floodFactoryParams();
  changed.minOnMs = 30000;
  changed.apPassword[0] = 'X';
  channel.publish(changed);
  TEST_ASSERT_TRUE(channel.poll(incoming));
  TEST_ASSERT_EQUAL_UINT32(30000, incoming.minOnMs);
  TEST_ASSERT_EQUAL_CHAR('X', incoming.apPassword[0]);
  TEST_ASSERT_FALSE(channel.poll(incoming));  // ya consumida
}

void test_command_queue_is_bounded_and_fifo() {
  FloodCommandQueue queue;
  for (uint8_t i = 0; i < FloodCommandQueue::kCapacity; ++i) {
    TEST_ASSERT_TRUE(queue.push(i % 2 == 0 ? FloodCommandKind::CaptureDry
                                          : FloodCommandKind::CaptureWet));
  }
  TEST_ASSERT_FALSE(queue.push(FloodCommandKind::FactoryReset));  // cola llena
  TEST_ASSERT_EQUAL_UINT8(FloodCommandQueue::kCapacity, queue.size());

  FloodCommandKind kind = FloodCommandKind::None;
  TEST_ASSERT_TRUE(queue.pop(kind));
  TEST_ASSERT_EQUAL(asInt(FloodCommandKind::CaptureDry), asInt(kind));
  TEST_ASSERT_TRUE(queue.pop(kind));
  TEST_ASSERT_EQUAL(asInt(FloodCommandKind::CaptureWet), asInt(kind));
  TEST_ASSERT_FALSE(queue.push(FloodCommandKind::None));  // None nunca entra
  TEST_ASSERT_EQUAL_UINT8(FloodCommandQueue::kCapacity - 2, queue.size());
}

void test_telemetry_snapshot_is_internally_consistent() {
  FloodTelemetryChannel channel;
  FloodTelemetry telemetry;
  telemetry.moistureMv = 1234;
  telemetry.status.pumpOn = true;
  telemetry.status.cycles = 7;
  telemetry.status.state = FloodState::Pumping;
  telemetry.calibrated = true;
  telemetry.dryCaptureMv = 2259;
  telemetry.apClients = 2;
  channel.publish(telemetry);

  const FloodTelemetry snapshot = channel.snapshot();
  TEST_ASSERT_EQUAL_UINT32(1234, snapshot.moistureMv);
  TEST_ASSERT_TRUE(snapshot.status.pumpOn);
  TEST_ASSERT_EQUAL_UINT16(7, snapshot.status.cycles);
  TEST_ASSERT_EQUAL(asInt(FloodState::Pumping), asInt(snapshot.status.state));
  TEST_ASSERT_TRUE(snapshot.calibrated);
  TEST_ASSERT_EQUAL_UINT32(2259, snapshot.dryCaptureMv);
  TEST_ASSERT_EQUAL_UINT8(2, snapshot.apClients);
}

// ---------------------------------------------------------------------------
// Concurrencia: 10 s de lazo mientras la web cambia la configuracion
// ---------------------------------------------------------------------------

void test_concurrent_config_updates_do_not_break_control() {
  std::mutex mutex;  // en el firmware es un mutex de FreeRTOS
  FloodConfigChannel channel;
  FloodTelemetryChannel telemetry;
  FloodController controller(floodSettingsFromParams(floodFactoryParams()));

  std::atomic<uint32_t> published{0};
  std::atomic<uint32_t> rejected{0};

  std::thread writer([&]() {
    for (uint32_t i = 0; i < 3000; ++i) {
      FloodParams p = floodFactoryParams();
      p.wetOnMv = 500 + (i % 200);
      p.dryOffMv = p.wetOnMv + 500;
      p.minOnMs = 2000 + (i % 100) * 1000;
      p.minOffMs = (i % 50) * 1000;
      p.maxOnMs = p.minOnMs + 10000 + (i % 10) * 1000;
      p.settleMs = (i % 60) * 1000;
      p.maxCycles = (i % 3 == 0) ? 0 : static_cast<uint16_t>(1 + (i % 5));

      FloodParamError err;
      if (!floodValidateParams(p, err)) {
        ++rejected;
        continue;
      }
      {
        std::lock_guard<std::mutex> guard(mutex);
        channel.publish(p);
      }
      ++published;
      std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
  });

  uint32_t applied = 0;
  uint32_t lastMoisture = 0;
  FloodTelemetry publishedTelemetry;

  for (uint32_t now = DT_MS; now <= 10000; now += DT_MS) {
    FloodParams incoming;
    bool changed = false;
    {
      std::lock_guard<std::mutex> guard(mutex);
      changed = channel.poll(incoming);
    }
    if (changed) {
      controller.setSettings(floodSettingsFromParams(incoming));
      ++applied;
    }

    // Sonda alternando agua/seco: el lazo tiene que seguir gobernando.
    lastMoisture = ((now / 700) % 2 == 0) ? 300u : 1900u;
    controller.update(now, lastMoisture);

    publishedTelemetry = FloodTelemetry();
    publishedTelemetry.moistureMv = lastMoisture;
    publishedTelemetry.status = controller.status();
    publishedTelemetry.uptimeMs = now;
    {
      std::lock_guard<std::mutex> guard(mutex);
      telemetry.publish(publishedTelemetry);
    }

    TEST_ASSERT_TRUE(controller.status().mode == FloodMode::Auto);
    TEST_ASSERT_NOT_EQUAL(asInt(FloodState::Invalid), asInt(controller.status().state));
    TEST_ASSERT_EQUAL_UINT32(lastMoisture, telemetry.snapshot().moistureMv);
  }

  writer.join();

  std::printf("[concurrencia] publicados=%u rechazados=%u aplicados=%u ciclos=%u\n",
              static_cast<unsigned>(published.load()), static_cast<unsigned>(rejected.load()),
              static_cast<unsigned>(applied), static_cast<unsigned>(controller.status().cycles));
  TEST_ASSERT_GREATER_THAN_UINT32(0, applied);
  TEST_ASSERT_GREATER_THAN_UINT32(0, published.load());
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(1, published.load());
}

// ---------------------------------------------------------------------------
// Procesado de la senal y calibracion
// ---------------------------------------------------------------------------

void test_trimmed_mean_rejects_adc_spikes() {
  uint16_t samples[FLOOD_SENSOR_SAMPLES];
  for (size_t i = 0; i < FLOOD_SENSOR_SAMPLES; ++i) {
    samples[i] = static_cast<uint16_t>(2000 + (i % 3) * 2);
  }
  samples[0] = 200;   // pico bajo (ruido de conmutacion)
  samples[1] = 100;
  samples[2] = 3300;  // pico alto
  samples[3] = 3200;

  const uint32_t mv = floodTrimmedMean(samples, FLOOD_SENSOR_SAMPLES, FLOOD_SENSOR_TRIM);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(1998, mv);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(2006, mv);
  TEST_ASSERT_EQUAL_UINT32(0, floodTrimmedMean(nullptr, 0, 0));
}

void test_thresholds_from_site_calibration() {
  FloodThresholds th;
  TEST_ASSERT_TRUE(floodThresholdsFromCaptures(3000, 1200, th));
  TEST_ASSERT_EQUAL_UINT32(1740, th.wetOnMv);
  TEST_ASSERT_EQUAL_UINT32(2460, th.dryOffMv);
  TEST_ASSERT_TRUE(th.wetOnMv < th.dryOffMv);

  TEST_ASSERT_FALSE(floodThresholdsFromCaptures(2000, 1900, th));  // demasiado juntas
  TEST_ASSERT_FALSE(floodThresholdsFromCaptures(1000, 2000, th));  // invertidas
}

}  // namespace

void setUp(void) {}

void tearDown(void) {}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_pump_is_off_before_any_reading);
  RUN_TEST(test_hysteresis_starts_only_below_wet_threshold);
  RUN_TEST(test_low_voltage_means_water);
  RUN_TEST(test_min_on_holds_pump_until_minimum_run_time);
  RUN_TEST(test_min_off_delays_restart);
  RUN_TEST(test_max_on_cuts_pump_and_requires_dry_to_rearm);
  RUN_TEST(test_oscillating_sensor_does_not_chatter);
  RUN_TEST(test_millis_rollover_does_not_break_timers);
  RUN_TEST(test_cycle_limit_stops_pump_and_requires_dry);
  RUN_TEST(test_forced_on_starts_pump_and_expires_to_auto);
  RUN_TEST(test_forced_off_keeps_pump_off_even_wet);
  RUN_TEST(test_forced_on_respects_max_on);
  RUN_TEST(test_invalid_reading_cuts_pump_and_recovers);
  RUN_TEST(test_parameter_validation_ranges);
  RUN_TEST(test_factory_defaults_come_from_measured_captures);
  RUN_TEST(test_defaults_are_coherent);
  RUN_TEST(test_boot_button_hold_detector);
  RUN_TEST(test_config_channel_publishes_whole_struct);
  RUN_TEST(test_command_queue_is_bounded_and_fifo);
  RUN_TEST(test_telemetry_snapshot_is_internally_consistent);
  RUN_TEST(test_concurrent_config_updates_do_not_break_control);
  RUN_TEST(test_trimmed_mean_rejects_adc_spikes);
  RUN_TEST(test_thresholds_from_site_calibration);
  return UNITY_END();
}
