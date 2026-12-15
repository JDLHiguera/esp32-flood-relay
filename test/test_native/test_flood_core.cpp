// ---------------------------------------------------------------------------
// Tests de host de la maquina de estados pura (sin hardware, sin Arduino).
//
//   pio test -e native
//
// Los tiempos de los tests son cortos (MIN_ON=1 s, MIN_OFF=4 s, MAX_ON=10 s)
// para que la simulacion corra rapido; la logica es la misma que en produccion.
// ---------------------------------------------------------------------------
#include <unity.h>

#include <cstdint>
#include <cstdio>
#include <vector>

#include "flood_config.h"
#include "flood_controller.h"
#include "flood_sensor.h"

namespace {

constexpr uint32_t WET_MV = 1400;   // por debajo del umbral de mojado
constexpr uint32_t DRY_MV = 2800;   // por encima del umbral de seco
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

  const FloodStatus& status() const { return controller_.status(); }
  const std::vector<Interval>& onIntervals() const { return onIntervals_; }
  uint32_t transitions() const { return transitions_; }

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

// ---------------------------------------------------------------------------
// Arranque
// ---------------------------------------------------------------------------

void test_pump_is_off_before_any_reading() {
  FloodController controller(testSettings());
  const FloodStatus& st = controller.status();
  TEST_ASSERT_FALSE(st.pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodState::Idle), asInt(st.state));
  TEST_ASSERT_EQUAL(asInt(FloodReason::BootIdle), asInt(st.reason));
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
  // La sonda es inversa: 0.8-1.5 V empapada, 2.9-3.2 V seca. Con los umbrales
  // de produccion, un valor de agua real debe arrancar la bomba.
  FloodSettings s = testSettings();
  s.wetOnMv = FLOOD_DEFAULT_WET_ON_MV;
  s.dryOffMv = FLOOD_DEFAULT_DRY_OFF_MV;
  Sim sim(s);

  sim.run(3100, 3000);  // seca
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  sim.run(1100, 300);  // empapada
  TEST_ASSERT_TRUE(sim.status().pumpOn);
  sim.run(3000, 3000);  // seca otra vez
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

  const uint32_t onMs = sim.onIntervals()[0].end - sim.onIntervals()[0].start;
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
  const uint32_t onMs = sim.onIntervals()[0].end - sim.onIntervals()[0].start;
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
    const uint32_t onMs = iv[i].end - iv[i].start;
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.minOnMs, onMs);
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
  const uint32_t onMs = sim.onIntervals()[0].end - sim.onIntervals()[0].start;
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.maxOnMs, onMs);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(s.maxOnMs + 5 * DT_MS, onMs);
  TEST_ASSERT_FALSE(sim.status().pumpOn);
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

void test_defaults_are_coherent() {
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(FLOOD_NOMINAL_WET_MV, FLOOD_DEFAULT_WET_ON_MV);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(FLOOD_NOMINAL_DRY_MV, FLOOD_DEFAULT_DRY_OFF_MV);
  TEST_ASSERT_GREATER_THAN_UINT32(FLOOD_DEFAULT_WET_ON_MV, FLOOD_DEFAULT_DRY_OFF_MV);
  // Carga inductiva (taladro): nada de ciclos cortos.
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(5000, FLOOD_MIN_ON_MS);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(10000, FLOOD_MIN_OFF_MS);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(FLOOD_SETTLE_MS, FLOOD_MIN_OFF_MS);
  TEST_ASSERT_GREATER_THAN_UINT32(FLOOD_MIN_ON_MS, FLOOD_MAX_ON_MS);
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
  RUN_TEST(test_trimmed_mean_rejects_adc_spikes);
  RUN_TEST(test_thresholds_from_site_calibration);
  RUN_TEST(test_defaults_are_coherent);
  return UNITY_END();
}
