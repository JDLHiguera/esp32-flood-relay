// ---------------------------------------------------------------------------
// main.cpp - Detector de inundacion: lazo de control (core 1), consola serie.
//
// Arquitectura: la bomba manda sobre el WiFi. Este lazo lee el ADC, decide y
// escribe el rele sin esperar nunca a la red; el servidor web corre en su
// propia tarea en el core 0 y solo publica parametros y ordenes.
//
// La inteligencia vive en lib/flood_core (maquina de estados pura y testeable).
// ---------------------------------------------------------------------------
#include <Arduino.h>
#include <WiFi.h>
#include <esp_task_wdt.h>
#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#endif

#include "app_state.h"
#include "flood_channels.h"
#include "flood_config.h"
#include "flood_controller.h"
#include "flood_hold.h"
#include "flood_params.h"
#include "flood_sensor.h"
#include "flood_text.h"
#include "settings_store.h"
#include "web_server.h"

namespace {

FloodSettings g_settings = floodSettingsFromParams(floodFactoryParams());
FloodController g_controller(g_settings);

uint32_t g_nextSampleMs = 0;
uint32_t g_nextLogMs = 0;
uint32_t g_lastMv = 0;
uint32_t g_bootMs = 0;
FloodReason g_lastLoggedReason = FloodReason::BootIdle;
FloodHoldDetector g_bootHold(FLOOD_BOOT_RESET_HOLD_MS);
FloodCalResult g_lastCalResult = FloodCalResult::None;
uint32_t g_lastCalValueMv = 0;
uint8_t g_apClientsCache = 0;

char g_cmd[24];
size_t g_cmdLen = 0;

// --------------------------------------------------------------- utilidades

// Parametros vivos: el lazo los necesita para saber que reles gobierna.
FloodParams g_params = floodFactoryParams();
// Configuracion leida de NVS al arrancar (se lee una sola vez).
StoredConfig g_stored;

int relayLevel(bool on, bool activeLow) {
  if (activeLow) return on ? LOW : HIGH;
  return on ? HIGH : LOW;
}

// Estado de reposo de un rele (bobina sin excitar). Se escribe en las primeras
// instrucciones de setup(), antes de arrancar WiFi, serie o el ADC.
void setRelayRest(uint8_t slot) {
  digitalWrite(g_params.relayPin[slot], relayLevel(false, g_params.relayActiveLow[slot]));
}

// Los dos reles habilitados siguen SIEMPRE la misma decision de control: hay una
// sola sonda, de modo que son dos bombas (o dos contactos) en paralelo.
void applyRelays(bool on) {
  for (uint8_t slot = 0; slot < FLOOD_RELAY_SLOTS; ++slot) {
    if (!g_params.relayEnabled[slot]) continue;
    digitalWrite(g_params.relayPin[slot], relayLevel(on, g_params.relayActiveLow[slot]));
  }
}

// Deja un rele listo para gobernar (salida) o lo suelta como entrada si esta
// deshabilitado, para no pelear con nada que hubiera en ese pin.
void configureRelayPins() {
  for (uint8_t slot = 0; slot < FLOOD_RELAY_SLOTS; ++slot) {
    const uint8_t pin = g_params.relayPin[slot];
    if (!g_params.relayEnabled[slot]) {
      pinMode(pin, INPUT);
      continue;
    }
    pinMode(pin, OUTPUT);
    setRelayRest(slot);
  }
}

void printRelays(const FloodParams& params) {
  Serial.print(F("reles: "));
  for (uint8_t slot = 0; slot < FLOOD_RELAY_SLOTS; ++slot) {
    if (slot > 0) Serial.print(F(" | "));
    Serial.printf("%u) D%u (GPIO%u) %s", static_cast<unsigned>(slot + 1),
                  static_cast<unsigned>(params.relayPin[slot]),
                  static_cast<unsigned>(params.relayPin[slot]),
                  params.relayEnabled[slot] ? (params.relayActiveLow[slot] ? "activo a LOW" : "activo a HIGH")
                                            : "deshabilitado");
  }
  Serial.println();
}

uint32_t readMoistureMv() {
  uint16_t samples[FLOOD_SENSOR_SAMPLES];
  for (size_t i = 0; i < FLOOD_SENSOR_SAMPLES; ++i) {
    samples[i] = static_cast<uint16_t>(analogReadMilliVolts(FLOOD_PIN_MOISTURE));
  }
  return floodTrimmedMean(samples, FLOOD_SENSOR_SAMPLES, FLOOD_SENSOR_TRIM);
}

void publishTelemetry(uint32_t now) {
  if (!appLock()) return;
  FloodTelemetry telemetry;
  telemetry.moistureMv = g_lastMv;
  telemetry.status = g_controller.status();
  telemetry.uptimeMs = now;
  telemetry.dryCaptureMv = g_app.dryCaptureMv;
  telemetry.wetCaptureMv = g_app.wetCaptureMv;
  telemetry.calibrated = g_app.calibrated;
  telemetry.apUp = g_app.apUp;
  telemetry.apClients = g_app.apClients;
  telemetry.lastCalResult = g_lastCalResult;
  telemetry.lastCalValueMv = g_lastCalValueMv;
  telemetry.lastCalAtMs = now;
  g_apClientsCache = g_app.apClients;
  g_app.telemetry.publish(telemetry);
  appUnlock();
}

// ------------------------------------------------------- log de la consola

void printWifiInfo() {
  char ssid[sizeof(g_app.ssid)];
  char ip[sizeof(g_app.ip)];
  char password[sizeof(FloodParams::apPassword)];
  if (appLock()) {
    strncpy(ssid, g_app.ssid, sizeof(ssid));
    ssid[sizeof(ssid) - 1] = '\0';
    strncpy(ip, g_app.ip, sizeof(ip));
    ip[sizeof(ip) - 1] = '\0';
    strncpy(password, g_app.config.current().apPassword, sizeof(password));
    password[sizeof(password) - 1] = '\0';
    appUnlock();
  } else {
    return;
  }
  Serial.println(F("--- acceso ---"));
  Serial.printf("SSID:      %s\n", ssid);
  Serial.printf("contrasena: %s\n", password);
  Serial.printf("pagina:    http://%s/\n", ip);
  Serial.println(F("-------------"));
}

void printConfig() {
  FloodParams params;
  uint32_t dryCapture = 0;
  uint32_t wetCapture = 0;
  bool calibrated = false;
  if (!appLock()) return;
  params = g_app.config.current();
  dryCapture = g_app.dryCaptureMv;
  wetCapture = g_app.wetCaptureMv;
  calibrated = g_app.calibrated;
  appUnlock();

  Serial.println(F("--- configuracion ---"));
  if (calibrated) {
    Serial.printf("calibracion: capturas SECO=%lu mV, MOJADO=%lu mV (calibrada en sitio)\n",
                  static_cast<unsigned long>(dryCapture), static_cast<unsigned long>(wetCapture));
  } else {
    Serial.printf("calibracion: valores de fabrica (SECO=%lu mV, MOJADO=%lu mV); se recomienda calibrar en sitio\n",
                  static_cast<unsigned long>(dryCapture), static_cast<unsigned long>(wetCapture));
  }
  Serial.printf("umbrales: mojado <= %lu mV | seco >= %lu mV (banda %ld mV)\n",
                static_cast<unsigned long>(params.wetOnMv),
                static_cast<unsigned long>(params.dryOffMv),
                static_cast<long>(params.dryOffMv) - static_cast<long>(params.wetOnMv));
  Serial.printf("tiempos: min encendida=%lu s, min apagada=%lu s, max encendida=%lu s (asentamiento fijo %lu s)\n",
                static_cast<unsigned long>(params.minOnMs / 1000),
                static_cast<unsigned long>(params.minOffMs / 1000),
                static_cast<unsigned long>(params.maxOnMs / 1000),
                static_cast<unsigned long>(kSettleMs / 1000));
  printRelays(params);
  Serial.printf("limite de ciclos: %u (0 = sin limite) | forzado caduca a los %lu s\n",
                static_cast<unsigned>(params.maxCycles),
                static_cast<unsigned long>(FLOOD_FORCE_TIMEOUT_MS / 1000));
  Serial.printf("muestreo: %u lecturas ADC, descartando %u por extremo, cada %lu ms\n",
                static_cast<unsigned>(FLOOD_SENSOR_SAMPLES),
                static_cast<unsigned>(FLOOD_SENSOR_TRIM),
                static_cast<unsigned long>(FLOOD_SAMPLE_PERIOD_MS));
  Serial.println(F("---------------------"));
}

void printHelp() {
  Serial.println(F("comandos (una letra + Enter):"));
  Serial.println(F("  d  capturar la lectura actual como SECO"));
  Serial.println(F("  w  capturar la lectura actual como MOJADO (sonda en agua)"));
  Serial.println(F("  p  imprimir configuracion, calibracion y datos del WiFi"));
  Serial.println(F("  s  imprimir el estado ahora"));
  Serial.println(F("  i  imprimir SSID, contrasena y direccion de la pagina"));
  Serial.println(F("  r  restaurar valores de fabrica"));
  Serial.println(F("  h  esta ayuda"));
}

void printStatusLine(uint32_t now) {
  const FloodStatus& st = g_controller.status();
  FloodParams params;
  if (!appLock()) return;
  params = g_app.config.current();
  appUnlock();

  char pumpSummary[96];
  floodPumpSummary(st, pumpSummary, sizeof(pumpSummary));

  // Dos lineas: lo que mide la sonda y lo que hace la bomba. Nunca se mezclan.
  Serial.printf("[%8lu ms] sonda  : %-8s %4lu mV  (mojado<=%lu seco>=%lu)\n",
                static_cast<unsigned long>(now), floodDetectionText(st.detection),
                static_cast<unsigned long>(g_lastMv),
                static_cast<unsigned long>(params.wetOnMv),
                static_cast<unsigned long>(params.dryOffMv));
  Serial.printf("              bomba  : %s  [estado %s, ciclos %u, modo %s]\n", pumpSummary,
                floodStateText(st.state), static_cast<unsigned>(st.cycles),
                floodModeText(st.mode));
}

void logTransition(uint32_t now) {
  const FloodStatus& st = g_controller.status();
  Serial.printf("\n>>> %lu ms | %s | motivo: %s\n", static_cast<unsigned long>(now),
                floodStateText(st.state), floodReasonText(st.reason));
  if (st.reason == FloodReason::MaxOnCycleEnd) {
    Serial.println(F("!!! fin de ciclo por maximo encendido: descansa el minimo apagado y reintenta si sigue mojado"));
  } else if (st.reason == FloodReason::MaxOnProtection) {
    Serial.println(F("!!! corte de seguridad por maximo encendido en modo forzado: no se re-arranca solo"));
  } else if (st.reason == FloodReason::CycleLimit) {
    Serial.println(F("!!! limite de ciclos alcanzado: el agua no baja; revisa bomba o fugas"));
  } else if (st.reason == FloodReason::ReadingInvalid) {
    Serial.println(F("!!! lectura fuera de rango: sonda desconectada o cable roto; bomba apagada"));
  }
}

// ------------------------------------------------- ordenes y calibracion

void capturePoint(bool dryPoint) {
  const uint32_t mv = readMoistureMv();
  uint32_t dryCapture = 0;
  uint32_t wetCapture = 0;
  if (!appLock()) return;
  dryCapture = g_app.dryCaptureMv;
  wetCapture = g_app.wetCaptureMv;
  appUnlock();

  if (dryPoint) {
    dryCapture = mv;
  } else {
    wetCapture = mv;
  }

  FloodThresholds thresholds;
  if (!floodThresholdsFromCaptures(dryCapture, wetCapture, thresholds)) {
    g_lastCalResult = (dryCapture <= wetCapture) ? FloodCalResult::Inverted
                                                 : FloodCalResult::GapTooSmall;
    g_lastCalValueMv = mv;
    Serial.printf("[calibracion] RECHAZADO: SECO=%lu mV / MOJADO=%lu mV; hacen falta %lu mV de separacion y SECO > MOJADO\n",
                  static_cast<unsigned long>(dryCapture), static_cast<unsigned long>(wetCapture),
                  static_cast<unsigned long>(FLOOD_MIN_CAL_GAP_MV));
    return;
  }

  if (!appLock()) return;
  FloodParams params = g_app.config.current();
  params.wetOnMv = thresholds.wetOnMv;
  params.dryOffMv = thresholds.dryOffMv;
  g_app.config.publish(params);
  g_app.dryCaptureMv = dryCapture;
  g_app.wetCaptureMv = wetCapture;
  g_app.calibrated = true;
  g_app.persistRequest |= FLOOD_PERSIST_PARAMS | FLOOD_PERSIST_CALIBRATION;
  appUnlock();

  g_lastCalResult = FloodCalResult::Ok;
  g_lastCalValueMv = mv;
  Serial.printf("[calibracion] %s = %lu mV -> mojado <= %lu mV, seco >= %lu mV\n",
                dryPoint ? "SECO" : "MOJADO", static_cast<unsigned long>(mv),
                static_cast<unsigned long>(thresholds.wetOnMv),
                static_cast<unsigned long>(thresholds.dryOffMv));
}

void handleFactoryReset() {
  FloodParams params = floodFactoryParams();
  char currentPassword[sizeof(params.apPassword)];
  if (!appLock()) return;
  strncpy(currentPassword, g_app.config.current().apPassword, sizeof(currentPassword));
  currentPassword[sizeof(currentPassword) - 1] = '\0';
  // La contrasena del WiFi se conserva: para eso esta el boton BOOT, y asi el
  // "restaurar fabrica" no deja al usuario fuera de la pagina.
  strncpy(params.apPassword, currentPassword, sizeof(params.apPassword));
  g_app.config.publish(params);
  g_app.dryCaptureMv = FLOOD_FACTORY_CAPTURE_DRY_MV;
  g_app.wetCaptureMv = FLOOD_FACTORY_CAPTURE_WET_MV;
  g_app.calibrated = false;
  g_app.persistRequest |= FLOOD_PERSIST_PARAMS | FLOOD_PERSIST_CALIBRATION;
  appUnlock();
  g_lastCalResult = FloodCalResult::None;
  Serial.println(F("[fabrica] valores por defecto restaurados (calibracion incluida)"));
}

void resetApPassword() {
  if (!appLock()) return;
  FloodParams params = g_app.config.current();
  strncpy(params.apPassword, FLOOD_AP_DEFAULT_PASSWORD, sizeof(params.apPassword) - 1);
  params.apPassword[sizeof(params.apPassword) - 1] = '\0';
  g_app.config.publish(params);
  g_app.persistRequest |= FLOOD_PERSIST_PARAMS;
  g_app.pendingApRestart = true;
  appUnlock();
  Serial.printf("[boton] BOOT pulsado %lu s: contrasena del WiFi restaurada a \"%s\"\n",
                static_cast<unsigned long>(FLOOD_BOOT_RESET_HOLD_MS / 1000),
                FLOOD_AP_DEFAULT_PASSWORD);
}

void enqueue(FloodCommandKind kind) {
  if (!appLock()) return;
  const bool ok = g_app.commands.push(kind);
  appUnlock();
  if (!ok) Serial.println(F("[orden] cola llena, orden descartada"));
}

void handleCommand(FloodCommandKind kind) {
  const uint32_t now = millis();
  switch (kind) {
    case FloodCommandKind::CaptureDry:
      capturePoint(true);
      break;
    case FloodCommandKind::CaptureWet:
      capturePoint(false);
      break;
    case FloodCommandKind::FactoryReset:
      handleFactoryReset();
      break;
    case FloodCommandKind::ModeAuto:
      g_controller.setMode(FloodMode::Auto, now);
      Serial.println(F("[modo] automatico"));
      break;
    case FloodCommandKind::ModeOn:
      g_controller.setMode(FloodMode::ForceOn, now);
      Serial.println(F("[modo] forzado encendido: caduca en 10 minutos"));
      break;
    case FloodCommandKind::ModeOff:
      g_controller.setMode(FloodMode::ForceOff, now);
      Serial.println(F("[modo] forzado apagado: caduca en 10 minutos"));
      break;
    case FloodCommandKind::None:
      break;
  }
}

void handleSerialCommand(char cmd) {
  switch (cmd) {
    case 'd':
      enqueue(FloodCommandKind::CaptureDry);
      break;
    case 'w':
      enqueue(FloodCommandKind::CaptureWet);
      break;
    case 'p':
      printConfig();
      printWifiInfo();
      break;
    case 's':
      printStatusLine(millis());
      break;
    case 'i':
      printWifiInfo();
      break;
    case 'r':
      enqueue(FloodCommandKind::FactoryReset);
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
        handleSerialCommand(g_cmd[0]);
        g_cmdLen = 0;
      }
      continue;
    }
    if (g_cmdLen < sizeof(g_cmd) - 1) {
      g_cmd[g_cmdLen++] = static_cast<char>(tolower(c));
    }
  }
}

// ---------------------------------------------------------------- LED y WDT

void updateStatusLed(uint32_t now) {
#if FLOOD_ENABLE_STATUS_LED
  const FloodStatus& st = g_controller.status();
  uint32_t periodMs = 2000;  // latido del AP: un destello cada 2 s
  uint32_t onMs = 60;
  bool doubleBlink = g_apClientsCache > 0;  // segundo destello si hay movil conectado

  switch (st.state) {
    case FloodState::Pumping:
      periodMs = 250;
      onMs = 125;
      doubleBlink = false;
      break;
    case FloodState::Settling:
      periodMs = 500;
      onMs = 250;
      doubleBlink = false;
      break;
    case FloodState::FaultLock:
    case FloodState::CycleLock:
      periodMs = 2000;
      onMs = 60;
      doubleBlink = true;
      break;
    case FloodState::Invalid:
      periodMs = 1000;
      onMs = 60;
      doubleBlink = true;
      break;
    case FloodState::Idle:
      break;
  }

  const uint32_t phase = now % periodMs;
  bool on = phase < onMs;
  if (doubleBlink) {
    on = on || (phase >= onMs * 3 && phase < onMs * 4);
  }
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
                static_cast<unsigned long>(FLOOD_WDT_TIMEOUT_S));
}

}  // namespace

void setup() {
  // (1) Los reles quedan en reposo ANTES de cualquier otra cosa. Para saber en
  //     que pin esta cada uno hay que leer la configuracion (NVS, milisegundos),
  //     y por eso es lo unico que va antes: HL-52S es activo a nivel bajo, asi
  //     que la bobina solo se excita cuando se le pide explicitamente.
  g_stored = storeLoad();
  g_params = g_stored.params;
  configureRelayPins();

#if FLOOD_ENABLE_STATUS_LED
  pinMode(FLOOD_PIN_STATUS_LED, OUTPUT);
  digitalWrite(FLOOD_PIN_STATUS_LED, FLOOD_STATUS_LED_ACTIVE_HIGH != 0 ? LOW : HIGH);
#endif
  pinMode(FLOOD_PIN_BOOT_BUTTON, INPUT_PULLUP);

  Serial.begin(FLOOD_SERIAL_BAUD);
  Serial.println();
  Serial.println(F("=== ESP32 flood relay: detector de inundacion ==="));
  Serial.printf("sonda: D%u (GPIO%u, ADC1)\n", static_cast<unsigned>(FLOOD_PIN_MOISTURE),
                static_cast<unsigned>(FLOOD_PIN_MOISTURE));

  appInit();

  const StoredConfig& stored = g_stored;
  g_params = stored.params;
  g_settings = floodSettingsFromParams(stored.params);
  g_controller.setSettings(g_settings);
  if (appLock()) {
    g_app.config.publish(stored.params);
    g_app.dryCaptureMv = stored.dryCaptureMv;
    g_app.wetCaptureMv = stored.wetCaptureMv;
    g_app.calibrated = stored.calibrated;
    appUnlock();
  }
  if (stored.paramsStored) {
    Serial.println(F("[config] parametros cargados de NVS"));
  } else {
    Serial.println(F("[config] AVISO: sin configuracion guardada; uso los valores de fabrica"));
  }

  // 12 bits crudos y atenuacion 11 dB: cubre el rango 0-3.3 V de la sonda.
  analogReadResolution(12);
  analogSetPinAttenuation(FLOOD_PIN_MOISTURE, ADC_11db);

  printConfig();

  // SSID unico por placa: FloodRelay-XXXX con los 4 ultimos digitos de la MAC.
  uint8_t mac[6] = {0};
  WiFi.macAddress(mac);
  char ssid[sizeof(g_app.ssid)];
  snprintf(ssid, sizeof(ssid), "%s%02X%02X", FLOOD_AP_SSID_PREFIX, mac[4], mac[5]);
  webStart(ssid, stored.params.apPassword);
  printWifiInfo();
  printHelp();

  setupWatchdog();

  g_bootMs = millis();
  g_nextSampleMs = g_bootMs + FLOOD_STARTUP_GRACE_MS;
  g_nextLogMs = g_bootMs + FLOOD_LOG_PERIOD_MS;
  Serial.println(F("[arranque] reles en reposo, bomba apagada"));
}

void loop() {
  const uint32_t now = millis();
  esp_task_wdt_reset();
  pollSerial();

  // Parametros nuevos o una orden pendiente (web o serie).
  FloodParams incoming;
  bool paramsChanged = false;
  FloodCommandKind command = FloodCommandKind::None;
  if (appLock()) {
    paramsChanged = g_app.config.poll(incoming);
    g_app.commands.pop(command);
    appUnlock();
  }
  if (paramsChanged) {
    const FloodParams previous = g_params;
    g_params = incoming;
    g_settings = floodSettingsFromParams(incoming);
    g_controller.setSettings(g_settings);
    // Si el usuario movio un rele de pin o de polaridad, los pines se
    // reconfiguran y se reaplica la decision vigente sin esperar al ADC.
    if (memcmp(previous.relayEnabled, g_params.relayEnabled, sizeof(g_params.relayEnabled)) != 0 ||
        memcmp(previous.relayPin, g_params.relayPin, sizeof(g_params.relayPin)) != 0 ||
        memcmp(previous.relayActiveLow, g_params.relayActiveLow,
               sizeof(g_params.relayActiveLow)) != 0) {
      configureRelayPins();
      applyRelays(g_controller.status().pumpOn);
      Serial.println(F("[reles] configuracion aplicada"));
      printRelays(g_params);
    }
  }
  if (command != FloodCommandKind::None) {
    handleCommand(command);
  }

  // Lazo de control: no bloqueante, cadencia fija.
  if (static_cast<int32_t>(now - g_nextSampleMs) >= 0) {
    g_nextSampleMs = now + FLOOD_SAMPLE_PERIOD_MS;
    g_lastMv = readMoistureMv();
    g_controller.update(now, g_lastMv);

    const FloodStatus& st = g_controller.status();
    applyRelays(st.pumpOn);

    if (st.reason != g_lastLoggedReason) {
      g_lastLoggedReason = st.reason;
      logTransition(now);
    }
    publishTelemetry(now);
  }

  updateStatusLed(now);

  // Boton BOOT mantenido 5 s con el equipo en marcha: recupera la contrasena.
  if (g_bootHold.update(now, digitalRead(FLOOD_PIN_BOOT_BUTTON) == LOW)) {
    resetApPassword();
  }

  if (static_cast<int32_t>(now - g_nextLogMs) >= 0) {
    g_nextLogMs = now + FLOOD_LOG_PERIOD_MS;
    printStatusLine(now);
  }
}
