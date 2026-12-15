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
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "flood_channels.h"
#include "flood_config_json.h"
#include "flood_config.h"
#include "flood_controller.h"
#include "flood_hold.h"
#include "flood_params.h"
#include "flood_sensor.h"
#include "flood_text.h"

// La pagina web se compila en el host solo para comprobar que los id del HTML y
// los que usa el script coinciden (un id que no casa deja los campos vacios en
// silencio, que es exactamente el fallo que aparecio en la placa real).
#ifndef PROGMEM
#define PROGMEM
#endif
#include "../../src/web_page.h"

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
  uint32_t openStart() const { return onStart_; }  // inicio de la marcha abierta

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

  sim.run(WET_MV, 6000);  // el agua vuelve enseguida (menos de MAX_ON)
  TEST_ASSERT_TRUE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL_UINT16(2, sim.status().cycles);
  TEST_ASSERT_EQUAL(1u, sim.onIntervals().size());  // la 2a marcha sigue abierta

  const uint32_t offMs = sim.openStart() - sim.onIntervals()[0].end;
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.minOffMs, offMs);
}

// ---------------------------------------------------------------------------
// MAX_ON (proteccion de marcha en seco)
// ---------------------------------------------------------------------------

void test_max_on_ends_cycle_and_retries_while_wet() {
  // MAX_ON en modo automatico cierra el ciclo: descansa MIN_OFF y reintenta.
  FloodSettings s = testSettings();
  Sim sim(s);

  sim.run(WET_MV, s.maxOnMs + 200);
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodReason::MaxOnCycleEnd), asInt(sim.status().reason));
  TEST_ASSERT_EQUAL_UINT16(1, sim.status().cycles);
  TEST_ASSERT_EQUAL(1u, sim.onIntervals().size());
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.maxOnMs, intervalLength(sim.onIntervals()[0]));
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(s.maxOnMs + 5 * DT_MS, intervalLength(sim.onIntervals()[0]));

  // El descanso respeta MIN_OFF como minimo.
  sim.run(WET_MV, s.minOffMs / 2);
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_GREATER_THAN_UINT32(0, sim.status().offRemainingMs);

  sim.run(WET_MV, s.minOffMs + s.settleMs + 500);
  TEST_ASSERT_TRUE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL_UINT16(2, sim.status().cycles);
  const uint32_t offMs = sim.onIntervals()[1].start - sim.onIntervals()[0].end;
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.minOffMs, offMs);
}


// ---------------------------------------------------------------------------
// MIN_ON es antirrebote: no es una proteccion y MAX_ON gana siempre
// ---------------------------------------------------------------------------

void test_min_on_zero_disables_antirebote() {
  FloodSettings s = testSettings();
  s.minOnMs = 0;
  Sim sim(s);

  sim.run(WET_MV, 500);
  TEST_ASSERT_TRUE(sim.status().pumpOn);

  sim.run(DRY_MV, 1000);  // se seca: para sin esperar minimo
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(1u, sim.onIntervals().size());
  const uint32_t onMs = intervalLength(sim.onIntervals()[0]);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(500 + 3 * DT_MS, onMs);
}

void test_min_on_never_extends_a_run_past_max_on() {
  FloodSettings s = testSettings();
  s.minOnMs = 9500;    // casi el tope
  s.maxOnMs = 10000;
  Sim sim(s);

  sim.run(WET_MV, s.maxOnMs + 200);  // mojado sostenido hasta el tope
  TEST_ASSERT_FALSE(sim.onIntervals().empty());
  const uint32_t onMs = intervalLength(sim.onIntervals()[0]);
  // El tope manda: nunca se queda mas alla de MAX_ON aunque MIN_ON este cerca.
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(s.maxOnMs + 3 * DT_MS, onMs);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.maxOnMs, onMs);
  TEST_ASSERT_EQUAL(asInt(FloodReason::MaxOnCycleEnd), asInt(sim.status().reason));

  // Y con MIN_ON activo, un secado rapido no alarga la marcha mas de MIN_ON.
  Sim sim2(s);
  sim2.run(WET_MV, 300);
  sim2.run(DRY_MV, 12000);
  const uint32_t onMs2 = intervalLength(sim2.onIntervals()[0]);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.minOnMs, onMs2);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(s.minOnMs + 5 * DT_MS, onMs2);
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
  TEST_ASSERT_FALSE(sim.onIntervals().empty());
  const uint32_t onMs = intervalLength(sim.onIntervals()[0]);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(s.maxOnMs, onMs);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(s.maxOnMs + 5 * DT_MS, onMs);
  // El temporizador no se rompe al desbordar: sigue contando ciclos.
  TEST_ASSERT_GREATER_OR_EQUAL_UINT16(2, sim.status().cycles);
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


void test_cycle_limit_with_sustained_wet_stops_and_rearms_on_dry() {
  FloodSettings s = testSettings();
  s.maxCycles = 2;
  Sim sim(s);

  // Mojado permanente: dos tandas de achique y parada definitiva, sin freir el
  // motor y sin rendirse antes de tiempo.
  sim.run(WET_MV, 60000);
  TEST_ASSERT_EQUAL(2u, sim.onIntervals().size());
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodState::CycleLock), asInt(sim.status().state));
  TEST_ASSERT_EQUAL(asInt(FloodReason::CycleLimit), asInt(sim.status().reason));

  sim.run(WET_MV, 30000);  // sigue mojado: no arranca
  TEST_ASSERT_EQUAL(2u, sim.onIntervals().size());

  sim.run(DRY_MV, 5000);  // seco sostenido: se rearma
  TEST_ASSERT_EQUAL(asInt(FloodState::Idle), asInt(sim.status().state));

  sim.run(WET_MV, 3000);  // sin ciclos disponibles, vuelve a bloquearse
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

void test_forced_cut_reports_pump_off_and_no_retry() {
  // Visto en el log de la placa: tras el corte por MAX_ON en forzado, el estado
  // decia BOMBA ON con la bomba apagada y anunciaba "reintento en 299 s", que en
  // forzado no existe.
  FloodSettings s = testSettings();
  s.forceTimeoutMs = 600000;
  Sim sim(s);

  sim.setMode(FloodMode::ForceOn);
  sim.run(DRY_MV, s.maxOnMs + 200);
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodState::Idle), asInt(sim.status().state));
  TEST_ASSERT_EQUAL(asInt(FloodMode::ForceOn), asInt(sim.status().mode));
  TEST_ASSERT_EQUAL_UINT32(0, sim.status().offRemainingMs);
  TEST_ASSERT_EQUAL(asInt(FloodBlock::None), asInt(sim.status().blockedBy));

  char summary[160];
  floodPumpSummary(sim.status(), summary, sizeof(summary));
  TEST_ASSERT_NULL(std::strstr(summary, "reintento en"));
  TEST_ASSERT_NOT_NULL(std::strstr(summary, "corte por maximo encendido"));

  // Forzado apagado tampoco promete reintento.
  Sim sim2(s);
  sim2.setMode(FloodMode::ForceOff);
  sim2.run(WET_MV, 1000);
  TEST_ASSERT_FALSE(sim2.status().pumpOn);
  floodPumpSummary(sim2.status(), summary, sizeof(summary));
  TEST_ASSERT_NULL(std::strstr(summary, "reintento en"));

  // De vuelta en automatico la cuenta de descanso vuelve a existir.
  sim.setMode(FloodMode::Auto);
  sim.run(DRY_MV, 200);
  TEST_ASSERT_EQUAL(asInt(FloodMode::Auto), asInt(sim.status().mode));
  TEST_ASSERT_GREATER_THAN_UINT32(0, sim.status().offRemainingMs);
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

  // Vuelve la lectura buena: sigue bloqueado. Un fallo de sonda no es un
  // ciclo, asi que hay que leer seco de forma sostenida para rearmar.
  sim.run(WET_MV, 6000);
  TEST_ASSERT_TRUE(sim.status().readingValid);
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodState::FaultLock), asInt(sim.status().state));
  TEST_ASSERT_EQUAL(asInt(FloodReason::ReadingRestored), asInt(sim.status().reason));

  sim.run(DRY_MV, 5000);  // seco sostenido: se rearma
  TEST_ASSERT_EQUAL(asInt(FloodState::Idle), asInt(sim.status().state));

  sim.run(WET_MV, 6000);  // vuelve el agua: arranca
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
  p.minOnMs = 400000;  // por encima de 300 s
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::MinOn), asInt(err.field));

  p = floodFactoryParams();
  p.minOffMs = 4000000;
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::MinOff), asInt(err.field));

  p = floodFactoryParams();
  p.maxOnMs = 500;  // por debajo de 1 s
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::MaxOn), asInt(err.field));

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
  TEST_ASSERT_EQUAL_UINT16(FLOOD_MAX_CYCLES, p.maxCycles);
  TEST_ASSERT_TRUE(std::strcmp(p.apPassword, FLOOD_AP_DEFAULT_PASSWORD) == 0);
  TEST_ASSERT_TRUE(floodValidateParams(p, err));

  const FloodSettings s = floodSettingsFromParams(p);
  TEST_ASSERT_EQUAL_UINT32(p.dryOffMv, s.dryOffMv);
  TEST_ASSERT_EQUAL_UINT16(FLOOD_INVALID_READINGS, s.invalidReadings);
  TEST_ASSERT_EQUAL_UINT32(FLOOD_FORCE_TIMEOUT_MS, s.forceTimeoutMs);
}

void test_defaults_are_coherent() {
  // El minimo encendido es antirrebote: corto por defecto y desactivable.
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(3000, FLOOD_MIN_ON_MS);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(500, FLOOD_MIN_ON_MS);
  TEST_ASSERT_EQUAL_UINT32(0, FLOOD_P_MIN_ON_MS_MIN);  // 0 = desactivado
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(10000, FLOOD_MIN_OFF_MS);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(kSettleMs, FLOOD_MIN_OFF_MS);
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

  // Publicacion inicial sincrona: asi el lazo ve siempre al menos un cambio,
  // sin depender de como de rapido arranque el hilo escritor.
  {
    FloodParams first = floodFactoryParams();
    first.minOnMs = 5000;
    std::lock_guard<std::mutex> guard(mutex);
    channel.publish(first);
  }

  std::thread writer([&]() {
    for (uint32_t i = 0; i < 3000; ++i) {
      FloodParams p = floodFactoryParams();
      p.wetOnMv = 500 + (i % 200);
      p.dryOffMv = p.wetOnMv + 500;
      p.minOnMs = 2000 + (i % 100) * 1000;
      p.minOffMs = (i % 50) * 1000;
      p.maxOnMs = p.minOnMs + 10000 + (i % 10) * 1000;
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
      std::this_thread::yield();
    }
  });

  uint32_t applied = 0;
  uint32_t lastMoisture = 0;
  FloodTelemetry publishedTelemetry;

  uint32_t iterations = 0;
  for (uint32_t now = DT_MS; now <= 10000; now += DT_MS) {
    if ((++iterations % 50) == 0) std::this_thread::yield();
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



// ---------------------------------------------------------------------------
// Perfil de fabrica: tandas cortas y espaciadas
// ---------------------------------------------------------------------------

void test_factory_profile_is_short_spaced_bursts() {
  const FloodParams p = floodFactoryParams();
  TEST_ASSERT_EQUAL_UINT32(5000, FLOOD_MAX_ON_MS);    // 5 s de tanda
  TEST_ASSERT_EQUAL_UINT32(1000, FLOOD_MIN_ON_MS);    // antirrebote de 1 s
  TEST_ASSERT_EQUAL_UINT32(300000, FLOOD_MIN_OFF_MS); // 300 s de descanso
  TEST_ASSERT_EQUAL_UINT32(5000, kSettleMs);  // fijo, no configurable
  TEST_ASSERT_EQUAL_UINT32(5000, p.maxOnMs);
  TEST_ASSERT_EQUAL_UINT32(1000, p.minOnMs);
  TEST_ASSERT_EQUAL_UINT32(300000, p.minOffMs);

  // Ciclo de trabajo ~1.7 %: la documentacion lo advierte, el firmware no lo
  // impide (es una decision de instalacion, no un error de validacion).
  const uint32_t dutyPermille =
      (p.maxOnMs * 1000UL) / (p.maxOnMs + p.minOffMs);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(20, dutyPermille);

  // El perfil de fabrica es valido tal cual.
  FloodParamError err;
  TEST_ASSERT_TRUE(floodValidateParams(p, err));

  // El rango de MAX_ON admite 1 s y MIN_ON <= MAX_ON se valida.
  FloodParams one = floodFactoryParams();
  one.minOnMs = 0;
  one.maxOnMs = FLOOD_P_MAX_ON_MS_MIN;  // 1 s
  TEST_ASSERT_TRUE(floodValidateParams(one, err));
  one.minOnMs = 500;   // por debajo del maximo: valido
  TEST_ASSERT_TRUE(floodValidateParams(one, err));
  one.minOnMs = 1000;  // igual al maximo: invalido (el tope tiene que ser mayor)
  TEST_ASSERT_FALSE(floodValidateParams(one, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::MaxOnVsMinOn), asInt(err.field));
}

void test_settle_is_fixed_and_locks_need_sustained_dry() {
  // El asentamiento no es configurable: sale de kSettleMs.
  const FloodSettings s = floodSettingsFromParams(floodFactoryParams());
  TEST_ASSERT_EQUAL_UINT32(kSettleMs, s.settleMs);

  // Y sigue siendo lo que exige secO sostenido para rearmar un bloqueo.
  FloodSettings custom = testSettings();
  custom.maxCycles = 1;
  Sim sim(custom);
  sim.run(WET_MV, 60000);  // agota el ciclo -> CycleLock
  TEST_ASSERT_EQUAL(asInt(FloodState::CycleLock), asInt(sim.status().state));

  sim.run(DRY_MV, 200);  // un pico de seco no rearma
  TEST_ASSERT_EQUAL(asInt(FloodState::CycleLock), asInt(sim.status().state));

  sim.run(DRY_MV, custom.settleMs + 200);  // seco sostenido: rearma
  TEST_ASSERT_EQUAL(asInt(FloodState::Idle), asInt(sim.status().state));
}

// ---------------------------------------------------------------------------
// Documento de configuracion JSON (exportar / importar)
// ---------------------------------------------------------------------------

std::string docJson(const std::string& paramsBody, const std::string& extra = std::string()) {
  std::string json = "{\"schemaVersion\":2,\"device\":\"FloodRelay-E874\",\"firmware\":\"1.1.0\",";
  json += "\"params\":{" + paramsBody + "}" + extra + "}";
  return json;
}

const char* kValidBody =
    "\"wetOnMv\":777,\"dryOffMv\":1623,\"minOnSec\":1,\"minOffSec\":300,\"maxOnSec\":5,"
    "\"maxCycles\":0";

void test_config_json_roundtrip() {
  FloodParams params = floodFactoryParams();
  params.minOnMs = 2000;
  params.maxOnMs = 30000;
  params.maxCycles = 5;
  std::strcpy(params.apPassword, "Clave \"rara\" 2026");

  FloodConfigDoc doc;
  floodConfigDocBuild(doc, params, 2259, 142, true);
  std::strcpy(doc.device, "FloodRelay-E874");
  std::strcpy(doc.firmware, FLOOD_FW_VERSION);

  char json[1024];
  const size_t needed = floodConfigToJson(doc, true, json, sizeof(json));
  TEST_ASSERT_LESS_THAN_UINT32(sizeof(json), static_cast<uint32_t>(needed));
  TEST_ASSERT_NOT_NULL(std::strstr(json, "\"schemaVersion\":3"));
  TEST_ASSERT_NOT_NULL(std::strstr(json, "Clave \\\"rara\\\" 2026"));
  TEST_ASSERT_NOT_NULL(std::strstr(json, "\"dryMv\":2259"));

  FloodConfigDoc parsed;
  parsed.params = floodFactoryParams();
  FloodConfigError err;
  TEST_ASSERT_TRUE(floodConfigFromJson(json, std::strlen(json), parsed, err));

  TEST_ASSERT_EQUAL_UINT32(params.wetOnMv, parsed.params.wetOnMv);
  TEST_ASSERT_EQUAL_UINT32(params.dryOffMv, parsed.params.dryOffMv);
  TEST_ASSERT_EQUAL_UINT32(params.minOnMs, parsed.params.minOnMs);
  TEST_ASSERT_EQUAL_UINT32(params.minOffMs, parsed.params.minOffMs);
  TEST_ASSERT_EQUAL_UINT32(params.maxOnMs, parsed.params.maxOnMs);
  TEST_ASSERT_EQUAL_UINT16(params.maxCycles, parsed.params.maxCycles);
  TEST_ASSERT_EQUAL_STRING(params.apPassword, parsed.params.apPassword);
  TEST_ASSERT_EQUAL_UINT32(2259, parsed.dryCaptureMv);
  TEST_ASSERT_EQUAL_UINT32(142, parsed.wetCaptureMv);
  TEST_ASSERT_TRUE(parsed.calibrated);
  TEST_ASSERT_FALSE(parsed.legacySettleIgnored);

  // Sin contrasena en el archivo: el documento exportado no la lleva.
  const size_t withoutPassword = floodConfigToJson(doc, false, json, sizeof(json));
  TEST_ASSERT_LESS_THAN_UINT32(sizeof(json), static_cast<uint32_t>(withoutPassword));
  TEST_ASSERT_NULL(std::strstr(json, "apPassword"));
}

void test_import_rejects_invalid_documents() {
  FloodConfigDoc target;
  floodConfigDocBuild(target, floodFactoryParams(), 2259, 142, true);
  FloodConfigError err;

  struct Case {
    std::string json;
    FloodConfigErrorCode code;
  };

  std::vector<Case> cases;
  cases.push_back({docJson(std::string(kValidBody) + ",\"extra\":1"),
                   FloodConfigErrorCode::UnknownField});
  cases.push_back({docJson(std::string(kValidBody) + ",\"apSsid\":\"X\",\"nuevo\":true"),
                   FloodConfigErrorCode::UnknownField});
  cases.push_back({"{\"schemaVersion\":4,\"params\":{" + std::string(kValidBody) + "}}",
                   FloodConfigErrorCode::UnsupportedSchemaVersion});
  cases.push_back({docJson("\"wetOnMv\":\"777\",\"dryOffMv\":1623,\"minOnSec\":8,"
                           "\"minOffSec\":20,\"maxOnSec\":120,\"maxCycles\":0"),
                   FloodConfigErrorCode::WrongType});
  cases.push_back({docJson("\"wetOnMv\":-5,\"dryOffMv\":1623,\"minOnSec\":8,\"minOffSec\":20,"
                           "\"maxOnSec\":120,\"maxCycles\":0"),
                   FloodConfigErrorCode::WrongType});
  cases.push_back({docJson("\"wetOnMv\":4000,\"dryOffMv\":4500,\"minOnSec\":8,\"minOffSec\":20,"
                           "\"maxOnSec\":120,\"maxCycles\":0"),
                   FloodConfigErrorCode::OutOfRange});
  cases.push_back({docJson("\"wetOnMv\":1600,\"dryOffMv\":1650,\"minOnSec\":8,\"minOffSec\":20,"
                           "\"maxOnSec\":120,\"maxCycles\":0"),
                   FloodConfigErrorCode::BadRelation});
  cases.push_back({docJson("\"wetOnMv\":777,\"dryOffMv\":1623,\"minOnSec\":400,\"minOffSec\":20,"
                           "\"maxOnSec\":600,\"maxCycles\":0"),
                   FloodConfigErrorCode::OutOfRange});
  cases.push_back({docJson("\"wetOnMv\":777,\"dryOffMv\":1623,\"minOnSec\":8,\"minOffSec\":20,"
                           "\"maxOnSec\":0,\"maxCycles\":0"),
                   FloodConfigErrorCode::OutOfRange});
  cases.push_back({docJson("\"wetOnMv\":777,\"dryOffMv\":1623,\"minOnSec\":30,\"minOffSec\":20,"
                           "\"maxOnSec\":20,\"maxCycles\":0"),
                   FloodConfigErrorCode::BadRelation});
  cases.push_back({docJson("\"wetOnMv\":777,\"dryOffMv\":1623,\"minOnSec\":8,\"minOffSec\":20,"
                           "\"maxOnSec\":120,\"maxCycles\":0,"
                           "\"apPassword\":\"corta\""),
                   FloodConfigErrorCode::OutOfRange});
  cases.push_back({docJson("\"wetOnMv\":777,\"dryOffMv\":1623,\"minOnSec\":8,\"minOffSec\":20,"
                           "\"maxOnSec\":120"),
                   FloodConfigErrorCode::MissingField});
  cases.push_back({"{\"schemaVersion\":1}", FloodConfigErrorCode::MissingField});
  cases.push_back({"{\"params\":{" + std::string(kValidBody) + "}}",
                   FloodConfigErrorCode::MissingField});
  cases.push_back({"{ esto no es json", FloodConfigErrorCode::Malformed});
  cases.push_back({docJson(kValidBody, ",\"calibration\":{\"dryMv\":100,\"wetMv\":200}"),
                   FloodConfigErrorCode::BadCalibration});
  cases.push_back({docJson(kValidBody, ",\"calibration\":{\"dryMv\":2000}"),
                   FloodConfigErrorCode::MissingField});

  for (size_t i = 0; i < cases.size(); ++i) {
    FloodConfigDoc candidate = target;
    const bool ok =
        floodConfigFromJson(cases[i].json.c_str(), cases[i].json.length(), candidate, err);
    if (ok) {
      std::printf("[json] caso %u aceptado por error: %s\n", static_cast<unsigned>(i),
                  cases[i].json.c_str());
    }
    TEST_ASSERT_FALSE(ok);
    TEST_ASSERT_EQUAL(asInt(cases[i].code), asInt(err.code));

    char message[FLOOD_CONFIG_ERROR_TEXT];
    floodConfigErrorText(err, message, sizeof(message));
    TEST_ASSERT_TRUE(std::strlen(message) > 10);
  }
}

void test_import_rejected_leaves_config_untouched() {
  FloodParams params = floodFactoryParams();
  params.maxCycles = 4;
  FloodConfigDoc original;
  floodConfigDocBuild(original, params, 2400, 150, true);

  FloodConfigDoc target = original;
  FloodConfigError err;
  const std::string bad = docJson("\"wetOnMv\":777,\"dryOffMv\":1623,\"minOnSec\":8,"
                                  "\"minOffSec\":20,\"maxOnSec\":120,\"settleSec\":5,"
                                  "\"maxCycles\":0,\"apPassword\":\"clavevalida\"",
                                  ",\"campoRaro\":1");
  TEST_ASSERT_FALSE(floodConfigFromJson(bad.c_str(), bad.length(), target, err));

  // Todo igual que antes del intento fallido.
  TEST_ASSERT_EQUAL_UINT32(original.params.wetOnMv, target.params.wetOnMv);
  TEST_ASSERT_EQUAL_UINT32(original.params.dryOffMv, target.params.dryOffMv);
  TEST_ASSERT_EQUAL_UINT16(original.params.maxCycles, target.params.maxCycles);
  TEST_ASSERT_EQUAL_UINT32(original.dryCaptureMv, target.dryCaptureMv);
  TEST_ASSERT_EQUAL_UINT32(original.wetCaptureMv, target.wetCaptureMv);
  TEST_ASSERT_TRUE(target.calibrated);

  // Y un documento valido si se aplica entero.
  const std::string good = docJson(kValidBody);
  TEST_ASSERT_TRUE(floodConfigFromJson(good.c_str(), good.length(), target, err));
  TEST_ASSERT_EQUAL_UINT32(777, target.params.wetOnMv);
  TEST_ASSERT_EQUAL_UINT32(1623, target.params.dryOffMv);
}

void test_import_accepts_legacy_v1_and_ignores_settle() {
  // Un archivo exportado con la version anterior (settleSec configurable) tiene
  // que importarse sin fallar, ignorando ese campo.
  const std::string legacy =
      "{\"schemaVersion\":1,\"device\":\"FloodRelay-E874\",\"firmware\":\"1.0.0\","
      "\"params\":{\"wetOnMv\":777,\"dryOffMv\":1623,\"minOnSec\":3,\"minOffSec\":20,"
      "\"maxOnSec\":120,\"settleSec\":5,\"maxCycles\":0}}";

  FloodConfigDoc doc;
  doc.params = floodFactoryParams();
  FloodConfigError err;
  TEST_ASSERT_TRUE(floodConfigFromJson(legacy.c_str(), legacy.length(), doc, err));
  TEST_ASSERT_TRUE(doc.legacySettleIgnored);
  TEST_ASSERT_EQUAL_UINT32(120000, doc.params.maxOnMs);
  TEST_ASSERT_EQUAL_UINT32(20000, doc.params.minOffMs);

  // Un settleSec con tipo raro si se rechaza.
  const std::string bad =
      "{\"schemaVersion\":1,\"params\":{\"wetOnMv\":777,\"dryOffMv\":1623,\"minOnSec\":3,"
      "\"minOffSec\":20,\"maxOnSec\":120,\"settleSec\":\"cinco\",\"maxCycles\":0}}";
  FloodConfigDoc other;
  TEST_ASSERT_FALSE(floodConfigFromJson(bad.c_str(), bad.length(), other, err));
  TEST_ASSERT_EQUAL(asInt(FloodConfigErrorCode::WrongType), asInt(err.code));
}

void test_config_diff_reports_changes() {
  FloodConfigDoc current;
  floodConfigDocBuild(current, floodFactoryParams(), 2259, 142, true);

  FloodConfigDoc next = current;
  next.params.minOnMs = 30000;
  next.params.maxCycles = 3;
  std::strcpy(next.params.apPassword, "OtraClave2026");

  FloodConfigChange changes[8];
  const size_t count = floodConfigDiff(current, next, changes, 8);
  TEST_ASSERT_EQUAL_UINT32(3, static_cast<uint32_t>(count));
  TEST_ASSERT_EQUAL(asInt(FloodConfigField::MinOnSec), asInt(changes[0].field));
  TEST_ASSERT_EQUAL_UINT32(floodFactoryParams().minOnMs / 1000, changes[0].fromValue);
  TEST_ASSERT_EQUAL_UINT32(30, changes[0].toValue);
  TEST_ASSERT_EQUAL(asInt(FloodConfigField::MaxCycles), asInt(changes[1].field));
  TEST_ASSERT_EQUAL(asInt(FloodConfigField::ApPassword), asInt(changes[2].field));

  // Sin cambios reales no se reporta nada.
  TEST_ASSERT_EQUAL_UINT32(0, static_cast<uint32_t>(floodConfigDiff(current, current, changes, 8)));
}

void test_section_resets_keep_the_rest() {
  FloodParams params = floodFactoryParams();
  params.wetOnMv = 900;
  params.dryOffMv = 2000;
  params.minOnMs = 60000;
  params.maxCycles = 7;
  std::strcpy(params.apPassword, "MiClaveLarga1");

  const FloodParams times = floodApplyFactoryTimes(params);
  TEST_ASSERT_EQUAL_UINT32(FLOOD_MIN_ON_MS, times.minOnMs);
  TEST_ASSERT_EQUAL_UINT16(FLOOD_MAX_CYCLES, times.maxCycles);
  TEST_ASSERT_EQUAL_UINT32(900, times.wetOnMv);  // umbrales intactos
  TEST_ASSERT_EQUAL_STRING("MiClaveLarga1", times.apPassword);

  const FloodParams thresholds = floodApplyFactoryThresholds(params);
  TEST_ASSERT_EQUAL_UINT32(floodFactoryParams().wetOnMv, thresholds.wetOnMv);
  TEST_ASSERT_EQUAL_UINT32(floodFactoryParams().dryOffMv, thresholds.dryOffMv);
  TEST_ASSERT_EQUAL_UINT32(60000, thresholds.minOnMs);  // tiempos intactos
  TEST_ASSERT_EQUAL_STRING("MiClaveLarga1", thresholds.apPassword);
}



// ---------------------------------------------------------------------------
// Deteccion de la sonda y estado de la bomba son independientes
// (fallo reportado: la pagina decia SECO con la sonda metida en el agua)
// ---------------------------------------------------------------------------

void test_detection_is_wet_while_pump_waits_for_min_off() {
  FloodSettings s = testSettings();
  Sim sim(s);

  sim.run(WET_MV, 2000);   // arranca
  TEST_ASSERT_TRUE(sim.status().pumpOn);
  sim.run(DRY_MV, 2000);   // se seca: para (MIN_ON cumplido)
  TEST_ASSERT_FALSE(sim.status().pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodDetection::Dry), asInt(sim.status().detection));

  // Se vuelve a mojar enseguida: la bomba NO puede arrancar (MIN_OFF), pero la
  // deteccion tiene que decir MOJADO.
  sim.step(WET_MV);
  const FloodStatus& st = sim.status();
  TEST_ASSERT_EQUAL(asInt(FloodDetection::Wet), asInt(st.detection));
  TEST_ASSERT_FALSE(st.pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodBlock::MinOff), asInt(st.blockedBy));
  TEST_ASSERT_GREATER_THAN_UINT32(0, st.offRemainingMs);

  char summary[96];
  floodPumpSummary(st, summary, sizeof(summary));
  TEST_ASSERT_NOT_NULL(std::strstr(summary, "APAGADA"));
  TEST_ASSERT_NOT_NULL(std::strstr(summary, "reintento en"));
  TEST_ASSERT_NOT_NULL(std::strstr(summary, "mojado detectado"));
}

void test_detection_is_dry_while_pump_still_in_min_on() {
  FloodSettings s = testSettings();  // MIN_ON 1 s
  Sim sim(s);

  sim.run(WET_MV, 300);
  TEST_ASSERT_TRUE(sim.status().pumpOn);
  sim.step(DRY_MV);  // se seca con MIN_ON vigente
  const FloodStatus& st = sim.status();
  TEST_ASSERT_EQUAL(asInt(FloodDetection::Dry), asInt(st.detection));
  TEST_ASSERT_TRUE(st.pumpOn);
  TEST_ASSERT_EQUAL(asInt(FloodBlock::None), asInt(st.blockedBy));

  char summary[96];
  floodPumpSummary(st, summary, sizeof(summary));
  TEST_ASSERT_NOT_NULL(std::strstr(summary, "ENCENDIDA"));
}

void test_blocked_by_reports_cycles_and_sensor() {
  FloodSettings s = testSettings();
  s.maxCycles = 1;
  s.minOffMs = 500;
  s.settleMs = 100;
  Sim sim(s);

  sim.run(WET_MV, 60000);  // agota el unico ciclo permitido
  TEST_ASSERT_EQUAL(asInt(FloodBlock::Cycles), asInt(sim.status().blockedBy));
  TEST_ASSERT_EQUAL(asInt(FloodDetection::Wet), asInt(sim.status().detection));

  // Fallo de sonda: bloqueo por SONDA, deteccion INVALIDA.
  FloodSettings s2 = testSettings();
  Sim sim2(s2);
  sim2.run(WET_MV, 2000);
  for (int i = 0; i < 5; ++i) sim2.step(4000);
  TEST_ASSERT_EQUAL(asInt(FloodDetection::Invalid), asInt(sim2.status().detection));
  TEST_ASSERT_EQUAL(asInt(FloodBlock::Sensor), asInt(sim2.status().blockedBy));
  TEST_ASSERT_FALSE(sim2.status().pumpOn);
}

// ---------------------------------------------------------------------------
// Reles: dos canales del HL-52S con pin y polaridad configurables
// ---------------------------------------------------------------------------

void test_factory_relays_default_to_one_channel_on_gpio26() {
  const FloodParams params = floodFactoryParams();
  TEST_ASSERT_TRUE(params.relayEnabled[0]);
  TEST_ASSERT_EQUAL_UINT8(26, params.relayPin[0]);
  TEST_ASSERT_TRUE(params.relayActiveLow[0]);
  TEST_ASSERT_FALSE(params.relayEnabled[1]);
  TEST_ASSERT_EQUAL_UINT8(25, params.relayPin[1]);
  TEST_ASSERT_TRUE(params.relayActiveLow[1]);

  FloodParamError err;
  TEST_ASSERT_TRUE(floodValidateParams(params, err));
}

void test_relay_pins_are_validated() {
  const FloodParams base = floodFactoryParams();
  FloodParamError err;

  // Pin fuera de la lista permitida (12 es de strapping).
  FloodParams p = base;
  p.relayPin[0] = 12;
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::Relay1Pin), asInt(err.field));
  TEST_ASSERT_TRUE(std::strlen(floodParamErrorMessage(err)) > 20);

  p = base;
  p.relayEnabled[1] = true;
  p.relayPin[1] = 6;  // flash SPI
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::Relay2Pin), asInt(err.field));

  // El pin de la sonda y el del LED tienen mensaje propio, con la serigrafia.
  p = base;
  p.relayPin[0] = FLOOD_PIN_MOISTURE;
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::RelayPinSensor), asInt(err.field));
  TEST_ASSERT_NOT_NULL(std::strstr(floodParamErrorMessage(err), "D34"));

  p = base;
  p.relayPin[0] = FLOOD_PIN_STATUS_LED;
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::RelayPinLed), asInt(err.field));
  TEST_ASSERT_NOT_NULL(std::strstr(floodParamErrorMessage(err), "D2 "));

  // Dos reles habilitados no pueden compartir pin.
  p = base;
  p.relayEnabled[1] = true;
  p.relayPin[1] = p.relayPin[0];
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_EQUAL(asInt(FloodParamField::RelayPinClash), asInt(err.field));

  // Valido: segundo canal en otro pin permitido y con polaridad alta.
  p = base;
  p.relayEnabled[1] = true;
  p.relayPin[1] = 33;
  p.relayActiveLow[1] = false;
  TEST_ASSERT_TRUE(floodValidateParams(p, err));

  // Un rele deshabilitado no ocupa su pin: puede repetirlo sin molestar.
  p = base;
  p.relayPin[1] = p.relayPin[0];
  TEST_ASSERT_TRUE(floodValidateParams(p, err));

  // La lista de pines permitidos es la que se publica en la pagina.
  TEST_ASSERT_TRUE(floodRelayPinAllowed(4));
  TEST_ASSERT_TRUE(floodRelayPinAllowed(33));
  TEST_ASSERT_FALSE(floodRelayPinAllowed(6));
  TEST_ASSERT_FALSE(floodRelayPinAllowed(FLOOD_PIN_MOISTURE));
}

void test_config_json_carries_relays_and_tolerates_old_files() {
  FloodParams params = floodFactoryParams();
  params.relayEnabled[1] = true;
  params.relayPin[1] = 33;
  params.relayActiveLow[1] = false;

  FloodConfigDoc doc;
  floodConfigDocBuild(doc, params, 2259, 142, true);
  char json[1024];
  const size_t needed = floodConfigToJson(doc, true, json, sizeof(json));
  TEST_ASSERT_LESS_THAN_UINT32(sizeof(json), static_cast<uint32_t>(needed));
  TEST_ASSERT_NOT_NULL(std::strstr(json, "\"relay1Enabled\":true"));
  TEST_ASSERT_NOT_NULL(std::strstr(json, "\"relay1Pin\":26"));
  TEST_ASSERT_NOT_NULL(std::strstr(json, "\"relay1ActiveLow\":true"));
  TEST_ASSERT_NOT_NULL(std::strstr(json, "\"relay2Enabled\":true"));
  TEST_ASSERT_NOT_NULL(std::strstr(json, "\"relay2Pin\":33"));
  TEST_ASSERT_NOT_NULL(std::strstr(json, "\"relay2ActiveLow\":false"));

  FloodConfigDoc parsed;
  parsed.params = floodFactoryParams();
  FloodConfigError err;
  TEST_ASSERT_TRUE(floodConfigFromJson(json, std::strlen(json), parsed, err));
  TEST_ASSERT_TRUE(parsed.params.relayEnabled[1]);
  TEST_ASSERT_EQUAL_UINT8(33, parsed.params.relayPin[1]);
  TEST_ASSERT_FALSE(parsed.params.relayActiveLow[1]);

  // Un archivo v2 (sin campos de rele) se acepta y deja los reles del equipo:
  // asi una copia antigua no cambia el cableado por sorpresa.
  FloodParams current = floodFactoryParams();
  current.relayEnabled[1] = true;
  current.relayPin[1] = 33;
  FloodConfigDoc target;
  floodConfigDocBuild(target, current, 2259, 142, true);
  const std::string v2 = docJson(kValidBody);
  TEST_ASSERT_TRUE(floodConfigFromJson(v2.c_str(), v2.length(), target, err));
  TEST_ASSERT_TRUE(target.params.relayEnabled[1]);
  TEST_ASSERT_EQUAL_UINT8(33, target.params.relayPin[1]);
  TEST_ASSERT_EQUAL_UINT8(26, target.params.relayPin[0]);

  // Un pin no permitido en el archivo se rechaza entero.
  const std::string bad = docJson(std::string(kValidBody) + ",\"relay1Pin\":7");
  FloodConfigDoc reject;
  floodConfigDocBuild(reject, floodFactoryParams(), 2259, 142, true);
  TEST_ASSERT_FALSE(floodConfigFromJson(bad.c_str(), bad.length(), reject, err));
  TEST_ASSERT_EQUAL(asInt(FloodConfigErrorCode::OutOfRange), asInt(err.code));
  TEST_ASSERT_EQUAL_STRING("params.relay1Pin", err.field);

  // Y un tipo raro en el interruptor tampoco pasa.
  const std::string wrong = docJson(std::string(kValidBody) + ",\"relay2Enabled\":\"si\"");
  FloodConfigDoc reject2;
  floodConfigDocBuild(reject2, floodFactoryParams(), 2259, 142, true);
  TEST_ASSERT_FALSE(floodConfigFromJson(wrong.c_str(), wrong.length(), reject2, err));
  TEST_ASSERT_EQUAL(asInt(FloodConfigErrorCode::WrongType), asInt(err.code));
}

void test_config_diff_reports_relay_changes() {
  FloodParams params = floodFactoryParams();
  FloodConfigDoc before;
  floodConfigDocBuild(before, params, 2259, 142, true);

  params.relayEnabled[1] = true;
  params.relayPin[1] = 27;
  FloodConfigDoc after;
  floodConfigDocBuild(after, params, 2259, 142, true);

  FloodConfigChange changes[12];
  const size_t count = floodConfigDiff(before, after, changes, 12);
  TEST_ASSERT_EQUAL_UINT32(1u, static_cast<unsigned>(count));
  TEST_ASSERT_EQUAL(asInt(FloodConfigField::Relay2), asInt(changes[0].field));
  TEST_ASSERT_EQUAL_STRING("rele 2", floodConfigFieldLabel(changes[0].field));

  // Cambiar solo la polaridad del otro rele tambien cuenta como cambio.
  params.relayActiveLow[0] = false;
  FloodConfigDoc third;
  floodConfigDocBuild(third, params, 2259, 142, true);
  const size_t polaridad = floodConfigDiff(after, third, changes, 12);
  TEST_ASSERT_EQUAL_UINT32(1u, static_cast<unsigned>(polaridad));
  TEST_ASSERT_EQUAL(asInt(FloodConfigField::Relay1), asInt(changes[0].field));
}

void test_web_page_poll_never_refills_inputs() {
  const std::string html(FLOOD_INDEX_HTML);

  // El sondeo periodico usa render(d, false): con fill=false no se toca ningun
  // input, que era el fallo real ("el valor vuelve al anterior al escribir").
  const size_t start = html.find("function poll(){");
  TEST_ASSERT_TRUE(start != std::string::npos);
  const size_t next = html.find("\n  EDITABLE.forEach", start);
  TEST_ASSERT_TRUE(next != std::string::npos);
  const std::string pollBody = html.substr(start, next - start);
  TEST_ASSERT_NULL(std::strstr(pollBody.c_str(), "applyConfigToInputs"));
  TEST_ASSERT_NOT_NULL(std::strstr(pollBody.c_str(), "render(d, false)"));

  // Solo las acciones explicitas vuelven a rellenar los campos.
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, "function refreshNow(){\n    return fetchStatus().then(function(d){ render(d, true); })"));
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, "if (fill) {\n      applyConfigToInputs(d.config);"));

  // Estado "sucio" visible y boton de descartar.
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, "id=\"dirtyBar\""));
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, "id=\"discardBtn\""));
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, "function setDirty"));

  // Los campos de los dos reles existen y los pines ofrecidos son los mismos
  // que acepta el firmware.
  const char* relayIds[] = {"relay1Enabled", "relay1Pin", "relay1ActiveLow",
                            "relay2Enabled", "relay2Pin", "relay2ActiveLow",
                            "relay1State",  "relay2State"};
  for (size_t i = 0; i < sizeof(relayIds) / sizeof(relayIds[0]); ++i) {
    const std::string needle = std::string("id=\"") + relayIds[i] + "\"";
    TEST_ASSERT_TRUE(html.find(needle) != std::string::npos);
  }
  for (size_t i = 0; i < FLOOD_RELAY_ALLOWED_PIN_COUNT; ++i) {
    char option[32];
    std::snprintf(option, sizeof(option), "value=\"%u\"", static_cast<unsigned>(FLOOD_RELAY_ALLOWED_PINS[i]));
    TEST_ASSERT_TRUE(html.find(option) != std::string::npos);
  }
}

void test_pin_labels_use_board_silkscreen() {
  const std::string html(FLOOD_INDEX_HTML);

  // Los desplegables y la telemetria hablan como la placa (D26), no como el
  // GPIO suelto: el dueño lee D26 en la serigrafia.
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, ">D26 (GPIO26)</option>"));
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, ">D25 (GPIO25)</option>"));
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, ">D33 (GPIO33)</option>"));
  TEST_ASSERT_NULL(std::strstr(FLOOD_INDEX_HTML, ">GPIO26</option>"));
  // La tarjeta de estado tambien usa la serigrafia.
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, "'D' + relay.pin + ' · '"));
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, "'deshabilitado (D' + relay.pin + ')'"));

  // Ningun mensaje de validacion deja la nomenclatura tecnica suelta.
  FloodParams p = floodFactoryParams();
  FloodParamError err;
  p.relayPin[0] = FLOOD_PIN_MOISTURE;
  TEST_ASSERT_FALSE(floodValidateParams(p, err));
  TEST_ASSERT_NULL(std::strstr(floodParamErrorMessage(err), "GPIO34;"));

  // El error del documento importado tambien nombra D34 y D2.
  FloodConfigError configError;
  configError.code = FloodConfigErrorCode::BadRelation;
  std::snprintf(configError.field, sizeof(configError.field), "params.relayPin");
  char message[FLOOD_CONFIG_ERROR_TEXT];
  floodConfigErrorText(configError, message, sizeof(message));
  TEST_ASSERT_NOT_NULL(std::strstr(message, "D34"));
  TEST_ASSERT_NOT_NULL(std::strstr(message, "D2)"));

  // La lista ofrecida no tiene ni un pin de mas: los 16 rotulados de la HW-394.
  TEST_ASSERT_EQUAL_UINT32(16u, static_cast<unsigned>(FLOOD_RELAY_ALLOWED_PIN_COUNT));
}

// ---------------------------------------------------------------------------
// Pagina web: coherencia entre los id del HTML y los que usa el script
// ---------------------------------------------------------------------------

void test_web_page_ids_match_script() {
  const std::string html(FLOOD_INDEX_HTML);
  TEST_ASSERT_TRUE(html.size() > 5000);

  // Todos los $('id') literales del script tienen su id="id" en el HTML.
  // Los que se construyen concatenando ($('def' + cap(id))) no se comprueban.
  const std::string marker = "$('";
  size_t pos = 0;
  uint32_t checked = 0;
  while ((pos = html.find(marker, pos)) != std::string::npos) {
    size_t cursor = pos + marker.size();
    std::string id;
    while (cursor < html.size() &&
           (std::isalnum(static_cast<unsigned char>(html[cursor])) || html[cursor] == '_')) {
      id += html[cursor++];
    }
    const bool literal = cursor + 1 < html.size() && html[cursor] == '\'' && html[cursor + 1] == ')';
    if (!literal || id.empty()) {
      pos = cursor;
      continue;
    }
    const std::string needle = "id=\"" + id + "\"";
    if (html.find(needle) == std::string::npos) {
      std::printf("[web] el script usa $('%s') pero no existe id=\"%s\"\n", id.c_str(), id.c_str());
    }
    TEST_ASSERT_TRUE(html.find(needle) != std::string::npos);
    ++checked;
    pos = cursor;
  }
  std::printf("[web] ids comprobados: %u\n", static_cast<unsigned>(checked));
  TEST_ASSERT_GREATER_THAN_UINT32(20, checked);

  // Los campos de tiempos y limites tienen que estar todos en el HTML.
  const char* fields[] = {"wetOnMv", "dryOffMv", "minOnSec", "minOffSec",
                          "maxOnSec", "maxCycles", "apPassword"};
  for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
    const std::string needle = std::string("id=\"") + fields[i] + "\"";
    TEST_ASSERT_TRUE(html.find(needle) != std::string::npos);
    std::string capitalized(fields[i]);
    capitalized[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(capitalized[0])));
    const std::string defNeedle = std::string("id=\"def") + capitalized + "\"";
    if (std::string(fields[i]) != "apPassword") {
      TEST_ASSERT_TRUE(html.find(defNeedle) != std::string::npos);
    }
  }

  // El relleno de campos va antes que el resto del pintado y hay aviso de
  // conexion perdida: si esto desaparece, vuelve el fallo de los campos vacios.
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, "function applyConfigToInputs"));
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, "applyConfigToInputs(d.config);"));
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, "function setOnline"));
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, "id=\"offlineWarn\""));
  TEST_ASSERT_NOT_NULL(std::strstr(FLOOD_INDEX_HTML, "refreshNow()"));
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
  RUN_TEST(test_min_on_zero_disables_antirebote);
  RUN_TEST(test_min_on_never_extends_a_run_past_max_on);
  RUN_TEST(test_max_on_ends_cycle_and_retries_while_wet);
  RUN_TEST(test_oscillating_sensor_does_not_chatter);
  RUN_TEST(test_millis_rollover_does_not_break_timers);
  RUN_TEST(test_cycle_limit_stops_pump_and_requires_dry);
  RUN_TEST(test_cycle_limit_with_sustained_wet_stops_and_rearms_on_dry);
  RUN_TEST(test_forced_on_starts_pump_and_expires_to_auto);
  RUN_TEST(test_forced_off_keeps_pump_off_even_wet);
  RUN_TEST(test_forced_on_respects_max_on);
  RUN_TEST(test_forced_cut_reports_pump_off_and_no_retry);
  RUN_TEST(test_invalid_reading_cuts_pump_and_recovers);
  RUN_TEST(test_parameter_validation_ranges);
  RUN_TEST(test_factory_defaults_come_from_measured_captures);
  RUN_TEST(test_defaults_are_coherent);
  RUN_TEST(test_factory_profile_is_short_spaced_bursts);
  RUN_TEST(test_settle_is_fixed_and_locks_need_sustained_dry);
  RUN_TEST(test_boot_button_hold_detector);
  RUN_TEST(test_config_channel_publishes_whole_struct);
  RUN_TEST(test_command_queue_is_bounded_and_fifo);
  RUN_TEST(test_telemetry_snapshot_is_internally_consistent);
  RUN_TEST(test_concurrent_config_updates_do_not_break_control);
  RUN_TEST(test_trimmed_mean_rejects_adc_spikes);
  RUN_TEST(test_thresholds_from_site_calibration);
  RUN_TEST(test_config_json_roundtrip);
  RUN_TEST(test_import_rejects_invalid_documents);
  RUN_TEST(test_import_rejected_leaves_config_untouched);
  RUN_TEST(test_import_accepts_legacy_v1_and_ignores_settle);
  RUN_TEST(test_config_diff_reports_changes);
  RUN_TEST(test_section_resets_keep_the_rest);
  RUN_TEST(test_detection_is_wet_while_pump_waits_for_min_off);
  RUN_TEST(test_detection_is_dry_while_pump_still_in_min_on);
  RUN_TEST(test_blocked_by_reports_cycles_and_sensor);
  RUN_TEST(test_factory_relays_default_to_one_channel_on_gpio26);
  RUN_TEST(test_relay_pins_are_validated);
  RUN_TEST(test_config_json_carries_relays_and_tolerates_old_files);
  RUN_TEST(test_config_diff_reports_relay_changes);
  RUN_TEST(test_web_page_poll_never_refills_inputs);
  RUN_TEST(test_pin_labels_use_board_silkscreen);
  RUN_TEST(test_web_page_ids_match_script);
  return UNITY_END();
}
