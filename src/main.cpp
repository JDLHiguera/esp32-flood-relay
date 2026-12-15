// ---------------------------------------------------------------------------
// main.cpp - Cableado del detector de inundacion: rele, sonda, LED, serie.
//
// La inteligencia vive en lib/flood_core (maquina de estados pura y testeable).
// Aqui solo se hace I/O: leer el ADC, escribir el rele, consola de calibracion.
// ---------------------------------------------------------------------------
#include <Arduino.h>
#include <esp_task_wdt.h>
#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#endif

#include "calibration.h"
#include "flood_config.h"
#include "flood_controller.h"
#include "flood_sensor.h"

namespace {

FloodSettings defaultSettings() {
  FloodSettings s;
  s.wetOnMv = FLOOD_DEFAULT_WET_ON_MV;
  s.dryOffMv = FLOOD_DEFAULT_DRY_OFF_MV;
  s.minOnMs = FLOOD_MIN_ON_MS;
  s.minOffMs = FLOOD_MIN_OFF_MS;
  s.maxOnMs = FLOOD_MAX_ON_MS;
  s.settleMs = FLOOD_SETTLE_MS;
  return s;
}

FloodSettings g_settings = defaultSettings();
FloodController g_controller(g_settings);
FloodCalibration g_cal = {false, FLOOD_NOMINAL_DRY_MV, FLOOD_NOMINAL_WET_MV};

uint32_t g_startMs = 0;
uint32_t g_nextSampleMs = 0;
uint32_t g_nextLogMs = 0;
uint32_t g_lastMv = 0;
FloodReason g_lastLoggedReason = FloodReason::BootIdle;

char g_cmd[24];
size_t g_cmdLen = 0;

int relayLevel(bool on) {
  if (FLOOD_RELAY_ACTIVE_LOW != 0) return on ? LOW : HIGH;
  return on ? HIGH : LOW;
}

void applySettings() {
  FloodSettings s = defaultSettings();
  FloodThresholds th;
  if (g_cal.valid && floodThresholdsFromCaptures(g_cal.dryMv, g_cal.wetMv, th)) {
    s.wetOnMv = th.wetOnMv;
    s.dryOffMv = th.dryOffMv;
  }
  g_settings = s;
  g_controller.setSettings(s);
}

uint32_t readMoistureMv() {
  uint16_t samples[FLOOD_SENSOR_SAMPLES];
  for (size_t i = 0; i < FLOOD_SENSOR_SAMPLES; ++i) {
    samples[i] = static_cast<uint16_t>(analogReadMilliVolts(FLOOD_PIN_MOISTURE));
  }
  return floodTrimmedMean(samples, FLOOD_SENSOR_SAMPLES, FLOOD_SENSOR_TRIM);
}

const char* stateName(FloodState state) {
  switch (state) {
    case FloodState::Idle:
      return "SECO";
    case FloodState::Pumping:
      return "BOMBA ON";
    case FloodState::Settling:
      return "ASENTANDO";
    case FloodState::FaultLock:
      return "BLOQUEADO";
  }
  return "?";
}

const char* reasonName(FloodReason reason) {
  switch (reason) {
    case FloodReason::BootIdle:
      return "arranque";
    case FloodReason::StartedWet:
      return "sonda mojada -> arranca bomba";
    case FloodReason::StoppedDry:
      return "sonda seca -> para bomba (MIN_ON cumplido)";
    case FloodReason::MinOnHold:
      return "seca pero aun en MIN_ON";
    case FloodReason::MaxOnProtection:
      return "MAX_ON -> corte de seguridad";
    case FloodReason::SettleDone:
      return "fin de asentamiento";
    case FloodReason::Rearmed:
      return "rearmado tras MAX_ON";
  }
  return "?";
}

void printConfig() {
  Serial.println(F("--- configuracion ---"));
  if (g_cal.valid) {
    Serial.printf("calibracion: NVS (captura SECO=%lu mV, captura MOJADO=%lu mV)\n",
                  (unsigned long)g_cal.dryMv, (unsigned long)g_cal.wetMv);
  } else {
    Serial.printf("calibracion: SIN CALIBRAR (nominales datasheet: seco ~%lu mV, mojado ~%lu mV)\n",
                  (unsigned long)FLOOD_NOMINAL_DRY_MV, (unsigned long)FLOOD_NOMINAL_WET_MV);
  }
  Serial.printf("umbrales con histeresis: mojado <= %lu mV | seco >= %lu mV (banda %lu mV)\n",
                (unsigned long)g_settings.wetOnMv, (unsigned long)g_settings.dryOffMv,
                (unsigned long)(g_settings.dryOffMv - g_settings.wetOnMv));
  Serial.printf("tiempos: MIN_ON=%lu ms MIN_OFF=%lu ms MAX_ON=%lu ms SETTLE=%lu ms\n",
                (unsigned long)g_settings.minOnMs, (unsigned long)g_settings.minOffMs,
                (unsigned long)g_settings.maxOnMs, (unsigned long)g_settings.settleMs);
  Serial.printf("muestreo: %u lecturas ADC, descartando %u por extremo, cada %lu ms\n",
                (unsigned)FLOOD_SENSOR_SAMPLES, (unsigned)FLOOD_SENSOR_TRIM,
                (unsigned long)FLOOD_SAMPLE_PERIOD_MS);
  Serial.println(F("---------------------"));
}

void printHelp() {
  Serial.println(F("comandos (una letra + Enter):"));
  Serial.println(F("  d  capturar la lectura actual como SECO"));
  Serial.println(F("  w  capturar la lectura actual como MOJADO (sonda en agua)"));
  Serial.println(F("  p  imprimir configuracion y umbrales"));
  Serial.println(F("  s  imprimir el estado ahora"));
  Serial.println(F("  r  borrar calibracion y volver a los valores nominales"));
  Serial.println(F("  h  esta ayuda"));
}

const char* moistureName(uint32_t mv) {
  if (mv <= g_settings.wetOnMv) return "MOJADA";
  if (mv >= g_settings.dryOffMv) return "SECA";
  return "en banda";
}

void printStatusLine(uint32_t now) {
  const FloodStatus& st = g_controller.status();
  Serial.printf("[%8lu ms] sonda %4lu mV (%s) | mojado<=%lu seco>=%lu | %-9s | bomba %s | ",
                (unsigned long)now, (unsigned long)g_lastMv, moistureName(g_lastMv),
                (unsigned long)g_settings.wetOnMv, (unsigned long)g_settings.dryOffMv,
                stateName(st.state), st.pumpOn ? "ON " : "OFF");
  if (st.pumpOn) {
    Serial.printf("marcha %lu ms, restan %lu ms hasta MAX_ON\n", (unsigned long)st.pumpOnMs,
                  (unsigned long)st.pumpRemainingMs);
  } else {
    Serial.printf("MIN_OFF restante %lu ms\n", (unsigned long)st.offRemainingMs);
  }
}

void logTransition(uint32_t now) {
  const FloodStatus& st = g_controller.status();
  Serial.printf("\n>>> %lu ms | %s | motivo: %s\n", (unsigned long)now, stateName(st.state),
                reasonName(st.reason));
  if (st.reason == FloodReason::MaxOnProtection) {
    Serial.println(F("!!! MAX_ON: corte de seguridad por posible marcha en seco."));
    Serial.println(F("!!! La bomba no vuelve a arrancar hasta leer SECO sostenido."));
  }
}

void capturePoint(bool dryPoint) {
  const uint32_t mv = readMoistureMv();
  FloodCalibration candidate = g_cal;
  if (dryPoint) {
    candidate.dryMv = mv;
  } else {
    candidate.wetMv = mv;
  }
  candidate.valid = true;

  FloodThresholds th;
  if (!floodThresholdsFromCaptures(candidate.dryMv, candidate.wetMv, th)) {
    Serial.printf("[calibracion] RECHAZADO: SECO=%lu mV / MOJADO=%lu mV. Hacen falta al menos %lu mV de separacion y SECO > MOJADO (la sonda es inversa).\n",
                  (unsigned long)candidate.dryMv, (unsigned long)candidate.wetMv,
                  (unsigned long)FLOOD_MIN_CAL_GAP_MV);
    return;
  }
  if (!calibrationSave(candidate)) {
    Serial.println(F("[calibracion] ERROR: no se pudo escribir en NVS"));
    return;
  }
  g_cal = candidate;
  applySettings();
  Serial.printf("[calibracion] %s = %lu mV -> mojado <= %lu mV, seco >= %lu mV (guardado en NVS)\n",
                dryPoint ? "SECO" : "MOJADO", (unsigned long)mv, (unsigned long)th.wetOnMv,
                (unsigned long)th.dryOffMv);
}

void resetCalibration() {
  calibrationClear();
  g_cal.valid = false;
  g_cal.dryMv = FLOOD_NOMINAL_DRY_MV;
  g_cal.wetMv = FLOOD_NOMINAL_WET_MV;
  applySettings();
  Serial.println(F("[calibracion] borrada: umbrales nominales del datasheet restaurados"));
  printConfig();
}

void handleCommand(char cmd) {
  switch (cmd) {
    case 'd':
      capturePoint(true);
      break;
    case 'w':
      capturePoint(false);
      break;
    case 'p':
      printConfig();
      break;
    case 's':
      printStatusLine(millis());
      break;
    case 'r':
      resetCalibration();
      break;
    case 'h':
    case '?':
      printHelp();
      break;
    default:
      Serial.printf("[serie] comando desconocido '%c' (h = ayuda)\n", cmd);
      break;
  }
}

void pollSerial() {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0) break;
    if (c == '\r') continue;
    if (c == '\n') {
      if (g_cmdLen > 0) {
        handleCommand(g_cmd[0]);
        g_cmdLen = 0;
      }
      continue;
    }
    if (g_cmdLen < sizeof(g_cmd) - 1) {
      g_cmd[g_cmdLen++] = static_cast<char>(tolower(c));
    }
  }
}

void updateStatusLed(uint32_t now) {
#if FLOOD_ENABLE_STATUS_LED
  uint32_t periodMs = 2000;  // SECO: parpadeo lento
  uint32_t onMs = 60;
  switch (g_controller.status().state) {
    case FloodState::Pumping:  // bomba en marcha: parpadeo rapido
      periodMs = 250;
      onMs = 125;
      break;
    case FloodState::Settling:  // asentando
      periodMs = 500;
      onMs = 250;
      break;
    case FloodState::FaultLock:  // destello corto cada 1.5 s
      periodMs = 1500;
      onMs = 150;
      break;
    case FloodState::Idle:
      break;
  }
  const bool on = (now % periodMs) < onMs;
  digitalWrite(FLOOD_PIN_STATUS_LED, on == (FLOOD_STATUS_LED_ACTIVE_HIGH != 0) ? HIGH : LOW);
#else
  (void)now;
#endif
}

void setupWatchdog() {
  esp_err_t err = ESP_OK;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t wdtConfig = {};
  wdtConfig.timeout_ms = FLOOD_WDT_TIMEOUT_S * 1000;
  wdtConfig.idle_core_mask = 0;
  wdtConfig.trigger_panic = true;
  err = esp_task_wdt_init(&wdtConfig);
  if (err == ESP_ERR_INVALID_STATE) {
    err = esp_task_wdt_reconfigure(&wdtConfig);
  }
#else
  err = esp_task_wdt_init(FLOOD_WDT_TIMEOUT_S, true);
#endif
  if (err != ESP_OK) {
    Serial.printf("[WDT] aviso: no se pudo fijar el timeout (err=%d), se mantiene el del core\n",
                  static_cast<int>(err));
  }
  if (esp_task_wdt_add(NULL) != ESP_OK) {
    Serial.println(F("[WDT] aviso: la tarea del lazo ya estaba suscrita"));
  }
  esp_task_wdt_reset();
  Serial.printf("[WDT] task watchdog %lu s activo (solo se alimenta si el lazo gira)\n",
                (unsigned long)FLOOD_WDT_TIMEOUT_S);
}

}  // namespace

void setup() {
  // (1) El rele queda en reposo ANTES de cualquier otra instruccion.
  //     HL-52S es activo a nivel bajo: HIGH = bobina sin excitar.
  pinMode(FLOOD_PIN_RELAY, OUTPUT);
  digitalWrite(FLOOD_PIN_RELAY, relayLevel(false));

#if FLOOD_ENABLE_STATUS_LED
  pinMode(FLOOD_PIN_STATUS_LED, OUTPUT);
  digitalWrite(FLOOD_PIN_STATUS_LED, FLOOD_STATUS_LED_ACTIVE_HIGH != 0 ? LOW : HIGH);
#endif

  Serial.begin(FLOOD_SERIAL_BAUD);
  Serial.println();
  Serial.println(F("=== ESP32 flood relay: detector de inundacion ==="));
  Serial.printf("rele: GPIO%u (activo a %s) | sonda: GPIO%u (ADC1)\n",
                static_cast<unsigned>(FLOOD_PIN_RELAY),
                FLOOD_RELAY_ACTIVE_LOW != 0 ? "LOW" : "HIGH",
                static_cast<unsigned>(FLOOD_PIN_MOISTURE));

  // 12 bits crudos y atenuacion 11 dB: es la que cubre el rango 0-3.3 V de la
  // sonda. Con 0 dB el ADC satura en ~1.1 V y no veriamos la parte seca.
  analogReadResolution(12);
  analogSetPinAttenuation(FLOOD_PIN_MOISTURE, ADC_11db);

  g_cal = calibrationLoad();
  applySettings();
  if (g_cal.valid) {
    Serial.printf("[calibracion] cargada de NVS: SECO=%lu mV, MOJADO=%lu mV\n",
                  (unsigned long)g_cal.dryMv, (unsigned long)g_cal.wetMv);
  } else {
    Serial.println(F("[calibracion] AVISO: sin calibracion en NVS; uso los valores nominales"));
    Serial.println(F("[calibracion] del datasheet (seco ~3000 mV, mojado ~1200 mV)."));
    Serial.println(F("[calibracion] Calibra en sitio: sonda seca -> 'd', sonda en agua -> 'w'."));
  }
  printConfig();
  printHelp();

  setupWatchdog();

  g_startMs = millis();
  g_nextSampleMs = g_startMs + FLOOD_STARTUP_GRACE_MS;
  g_nextLogMs = g_startMs + FLOOD_LOG_PERIOD_MS;
  Serial.println(F("[arranque] rele en reposo, bomba apagada"));
}

void loop() {
  const uint32_t now = millis();
  esp_task_wdt_reset();
  pollSerial();

  // Lazo no bloqueante: se compara contra un instante objetivo (arimetico sin
  // signo, seguro frente al desbordamiento de millis()).
  if (static_cast<int32_t>(now - g_nextSampleMs) >= 0) {
    g_nextSampleMs = now + FLOOD_SAMPLE_PERIOD_MS;
    g_lastMv = readMoistureMv();
    g_controller.update(now, g_lastMv);

    const FloodStatus& st = g_controller.status();
    digitalWrite(FLOOD_PIN_RELAY, relayLevel(st.pumpOn));

    if (st.reason != g_lastLoggedReason) {
      g_lastLoggedReason = st.reason;
      logTransition(now);
    }
  }

  updateStatusLed(now);

  if (static_cast<int32_t>(now - g_nextLogMs) >= 0) {
    g_nextLogMs = now + FLOOD_LOG_PERIOD_MS;
    printStatusLine(now);
  }
}
