#include "web_server.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
#include <string.h>

#include "app_state.h"
#include "flood_config.h"
#include "flood_config_json.h"
#include "flood_params.h"
#include "flood_text.h"
#include "settings_store.h"
#include "web_page.h"

namespace {

WebServer server(80);
DNSServer dns;

// ------------------------------------------------------------------- utils

void sendJson(int code, const String& body) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json; charset=utf-8", body);
}

String jsonEscaped(const char* text) {
  String out;
  for (const char* c = text; *c != '\0'; ++c) {
    if (*c == '"' || *c == '\\') out += '\\';
    out += *c;
  }
  return out;
}

// Objeto "params" tal y como lo ve la pagina (tiempos en segundos).
void appendParamsJson(String& body, const FloodParams& params, bool includePassword) {
  body += F("{\"wetOnMv\":");
  body += static_cast<unsigned long>(params.wetOnMv);
  body += F(",\"dryOffMv\":");
  body += static_cast<unsigned long>(params.dryOffMv);
  body += F(",\"minOnSec\":");
  body += static_cast<unsigned long>(params.minOnMs / 1000UL);
  body += F(",\"minOffSec\":");
  body += static_cast<unsigned long>(params.minOffMs / 1000UL);
  body += F(",\"maxOnSec\":");
  body += static_cast<unsigned long>(params.maxOnMs / 1000UL);
  body += F(",\"maxCycles\":");
  body += static_cast<unsigned>(params.maxCycles);
  for (uint8_t slot = 0; slot < FLOOD_RELAY_SLOTS; ++slot) {
    body += F(",\"relay");
    body += static_cast<unsigned>(slot + 1);
    body += F("Enabled\":");
    body += params.relayEnabled[slot] ? F("true") : F("false");
    body += F(",\"relay");
    body += static_cast<unsigned>(slot + 1);
    body += F("Pin\":");
    body += static_cast<unsigned>(params.relayPin[slot]);
    body += F(",\"relay");
    body += static_cast<unsigned>(slot + 1);
    body += F("ActiveLow\":");
    body += params.relayActiveLow[slot] ? F("true") : F("false");
  }
  if (includePassword) {
    body += F(",\"apPassword\":\"");
    body += jsonEscaped(params.apPassword);
    body += '"';
  }
  body += '}';
}

// Foto del equipo (bajo mutex).
struct Snapshot {
  FloodParams params;
  FloodTelemetry telemetry;
  uint32_t dryCaptureMv = 0;
  uint32_t wetCaptureMv = 0;
  bool calibrated = false;
  char ssid[sizeof(g_app.ssid)] = {0};
  char ip[sizeof(g_app.ip)] = {0};
  bool apUp = false;
  uint8_t apClients = 0;
};

bool takeSnapshot(Snapshot& snapshot) {
  if (!appLock(200)) return false;
  snapshot.params = g_app.config.current();
  snapshot.telemetry = g_app.telemetry.snapshot();
  snapshot.dryCaptureMv = g_app.dryCaptureMv;
  snapshot.wetCaptureMv = g_app.wetCaptureMv;
  snapshot.calibrated = g_app.calibrated;
  strncpy(snapshot.ssid, g_app.ssid, sizeof(snapshot.ssid) - 1);
  strncpy(snapshot.ip, g_app.ip, sizeof(snapshot.ip) - 1);
  snapshot.apUp = g_app.apUp;
  snapshot.apClients = g_app.apClients;
  appUnlock();
  return true;
}

void sendBusy() {
  sendJson(503, F("{\"ok\":false,\"error\":\"equipo ocupado, reintenta\"}"));
}

// ------------------------------------------------------------- rutas HTTP

void handleRoot() {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", FLOOD_INDEX_HTML);
}

void handleStatus() {
  Snapshot snapshot;
  if (!takeSnapshot(snapshot)) {
    sendBusy();
    return;
  }
  const FloodStatus& st = snapshot.telemetry.status;

  char pumpSummary[96];
  floodPumpSummary(st, pumpSummary, sizeof(pumpSummary));

  String body;
  body.reserve(1800);
  // Deteccion de la sonda: lo que mide ahora, independiente de la bomba.
  body += F("{\"detection\":\"");
  body += floodDetectionText(st.detection);
  body += F("\",\"detectionCodigo\":");
  body += static_cast<int>(st.detection);
  body += F(",\"moistureMv\":");
  body += static_cast<unsigned long>(snapshot.telemetry.moistureMv);
  body += F(",\"valid\":");
  body += st.readingValid ? F("true") : F("false");
  // Estado de la bomba con su motivo y por que esta retenida.
  body += F(",\"pumpOn\":");
  body += st.pumpOn ? F("true") : F("false");
  body += F(",\"pumpReasonCodigo\":");
  body += static_cast<int>(st.reason);
  body += F(",\"pumpReasonTexto\":\"");
  body += jsonEscaped(pumpSummary);
  body += F("\",\"blockedBy\":\"");
  body += floodBlockText(st.blockedBy);
  body += F("\",\"retryInSec\":");
  body += static_cast<unsigned long>(st.offRemainingMs / 1000UL);
  body += F(",\"state\":\"");
  body += floodStateText(st.state);
  body += F("\",\"stateCode\":");
  body += static_cast<int>(st.state);
  body += F(",\"mode\":\"");
  body += floodModeText(st.mode);
  body += F("\",\"modeCode\":");
  body += static_cast<int>(st.mode);
  body += F(",\"runSec\":");
  body += static_cast<unsigned long>(st.pumpOnMs / 1000);
  body += F(",\"maxOnRemainingSec\":");
  body += static_cast<unsigned long>(st.pumpRemainingMs / 1000);
  body += F(",\"forceRemainingSec\":");
  body += static_cast<unsigned long>(st.forceRemainingMs / 1000);
  body += F(",\"cycles\":");
  body += static_cast<unsigned>(st.cycles);
  body += F(",\"totalPumpSec\":");
  body += static_cast<unsigned long>(st.totalPumpMs / 1000);
  body += F(",\"reason\":\"");
  body += jsonEscaped(floodReasonText(st.reason));
  body += F("\",\"uptimeSec\":");
  body += static_cast<unsigned long>(snapshot.telemetry.uptimeMs / 1000);
  body += F(",\"dryCaptureMv\":");
  body += static_cast<unsigned long>(snapshot.dryCaptureMv);
  body += F(",\"wetCaptureMv\":");
  body += static_cast<unsigned long>(snapshot.wetCaptureMv);
  body += F(",\"calibrated\":");
  body += snapshot.calibrated ? F("true") : F("false");
  body += F(",\"apUp\":");
  body += snapshot.apUp ? F("true") : F("false");
  body += F(",\"apClients\":");
  body += static_cast<unsigned>(snapshot.apClients);
  body += F(",\"device\":\"");
  body += jsonEscaped(snapshot.ssid);
  body += F("\",\"ssid\":\"");
  body += jsonEscaped(snapshot.ssid);
  body += F("\",\"ip\":\"");
  body += jsonEscaped(snapshot.ip);
  body += F("\",\"fw\":\"");
  body += F(FLOOD_FW_VERSION);
  // Estado de cada rele. Los habilitados siguen la decision de la bomba; el
  // deshabilitado se publica igual para que la pagina pueda decirlo.
  body += F("\",\"relays\":[");
  for (uint8_t slot = 0; slot < FLOOD_RELAY_SLOTS; ++slot) {
    if (slot > 0) body += ',';
    body += F("{\"index\":");
    body += static_cast<unsigned>(slot + 1);
    body += F(",\"enabled\":");
    body += snapshot.params.relayEnabled[slot] ? F("true") : F("false");
    body += F(",\"pin\":");
    body += static_cast<unsigned>(snapshot.params.relayPin[slot]);
    body += F(",\"activeLow\":");
    body += snapshot.params.relayActiveLow[slot] ? F("true") : F("false");
    body += F(",\"on\":");
    body += (snapshot.params.relayEnabled[slot] && st.pumpOn) ? F("true") : F("false");
    body += '}';
  }
  body += F("]");
  body += F(",\"config\":");
  appendParamsJson(body, snapshot.params, true);
  body += F(",\"defaults\":");
  appendParamsJson(body, floodFactoryParams(), false);
  body += '}';
  sendJson(200, body);
}

// Documento de configuracion completo: el mismo que se exporta a archivo.
void handleConfigGet() {
  Snapshot snapshot;
  if (!takeSnapshot(snapshot)) {
    sendBusy();
    return;
  }
  FloodConfigDoc doc;
  floodConfigDocBuild(doc, snapshot.params, snapshot.dryCaptureMv, snapshot.wetCaptureMv,
                      snapshot.calibrated);
  strncpy(doc.device, snapshot.ssid, sizeof(doc.device) - 1);
  strncpy(doc.firmware, FLOOD_FW_VERSION, sizeof(doc.firmware) - 1);

  const bool redact = server.hasArg("redact") && server.arg("redact") != "0";
  char buffer[768];
  const size_t needed = floodConfigToJson(doc, !redact, buffer, sizeof(buffer));
  if (needed >= sizeof(buffer)) {
    sendJson(500, F("{\"ok\":false,\"error\":\"no cabe el documento\"}"));
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", buffer);
}

// PUT /api/config            -> aplica el documento
// PUT /api/config?dryRun=1   -> solo valida y resume los cambios
void handleConfigPut() {
  Snapshot snapshot;
  if (!takeSnapshot(snapshot)) {
    sendBusy();
    return;
  }

  FloodConfigDoc current;
  floodConfigDocBuild(current, snapshot.params, snapshot.dryCaptureMv, snapshot.wetCaptureMv,
                      snapshot.calibrated);
  strncpy(current.device, snapshot.ssid, sizeof(current.device) - 1);
  strncpy(current.firmware, FLOOD_FW_VERSION, sizeof(current.firmware) - 1);

  const String body = server.arg("plain");
  FloodConfigDoc incoming = current;
  FloodConfigError err;
  if (!floodConfigFromJson(body.c_str(), body.length(), incoming, err)) {
    char message[FLOOD_CONFIG_ERROR_TEXT];
    floodConfigErrorText(err, message, sizeof(message));
    String json = F("{\"ok\":false,\"field\":");
    json += static_cast<int>(err.code);
    json += F(",\"error\":\"");
    json += jsonEscaped(message);
    json += F("\"}");
    sendJson(400, json);
    return;
  }

  // Lo que el documento no trae se conserva (contraseña y calibración).
  if (!incoming.hasPassword) {
    strncpy(incoming.params.apPassword, current.params.apPassword,
            sizeof(incoming.params.apPassword));
  }
  if (!incoming.hasCalibration) {
    incoming.dryCaptureMv = current.dryCaptureMv;
    incoming.wetCaptureMv = current.wetCaptureMv;
    incoming.calibrated = current.calibrated;
  }

  const bool passwordChanged =
      strcmp(current.params.apPassword, incoming.params.apPassword) != 0;

  FloodConfigChange changes[12];
  const size_t changeCount = floodConfigDiff(current, incoming, changes, 12);

  const bool legacySettle = incoming.legacySettleIgnored;

  if (server.hasArg("dryRun")) {
    String json = F("{\"ok\":true,\"dryRun\":true,\"passwordChanged\":");
    json += passwordChanged ? F("true") : F("false");
    json += F(",\"legacySettle\":");
    json += legacySettle ? F("true") : F("false");
    json += F(",\"changes\":[");
    for (size_t i = 0; i < changeCount && i < 12; ++i) {
      if (i > 0) json += ',';
      json += F("{\"kind\":");
      json += static_cast<int>(changes[i].field);
      json += F(",\"label\":\"");
      json += jsonEscaped(floodConfigFieldLabel(changes[i].field));
      json += F("\",\"unit\":\"");
      json += jsonEscaped(floodConfigFieldUnit(changes[i].field));
      json += F("\",\"from\":");
      json += static_cast<unsigned long>(changes[i].fromValue);
      json += F(",\"to\":");
      json += static_cast<unsigned long>(changes[i].toValue);
      json += '}';
    }
    json += F("]}");
    sendJson(200, json);
    return;
  }

  if (!appLock(300)) {
    sendBusy();
    return;
  }
  g_app.config.publish(incoming.params);
  if (incoming.hasCalibration) {
    g_app.dryCaptureMv = incoming.dryCaptureMv;
    g_app.wetCaptureMv = incoming.wetCaptureMv;
    g_app.calibrated = incoming.calibrated;
    g_app.persistRequest |= FLOOD_PERSIST_CALIBRATION;
  }
  g_app.persistRequest |= FLOOD_PERSIST_PARAMS;
  if (passwordChanged) g_app.pendingApRestart = true;
  appUnlock();

  String json = F("{\"ok\":true,\"applied\":");
  json += static_cast<unsigned>(changeCount);
  json += F(",\"passwordChanged\":");
  json += passwordChanged ? F("true") : F("false");
  json += F(",\"legacySettle\":");
  json += legacySettle ? F("true") : F("false");
  json += '}';
  sendJson(200, json);
}

void handleCalibrate() {
  const String point = server.arg("point");
  FloodCommandKind kind = FloodCommandKind::None;
  if (point == "dry") {
    kind = FloodCommandKind::CaptureDry;
  } else if (point == "wet") {
    kind = FloodCommandKind::CaptureWet;
  }
  if (kind == FloodCommandKind::None) {
    sendJson(400, F("{\"ok\":false,\"error\":\"indica point=dry o point=wet\"}"));
    return;
  }
  bool queued = false;
  if (appLock(200)) {
    queued = g_app.commands.push(kind);
    appUnlock();
  }
  sendJson(queued ? 200 : 503, queued ? F("{\"ok\":true}")
                                      : F("{\"ok\":false,\"error\":\"cola llena, reintenta\"}"));
}

void handleMode() {
  const String mode = server.arg("mode");
  FloodCommandKind kind = FloodCommandKind::None;
  if (mode == "auto") {
    kind = FloodCommandKind::ModeAuto;
  } else if (mode == "on") {
    kind = FloodCommandKind::ModeOn;
  } else if (mode == "off") {
    kind = FloodCommandKind::ModeOff;
  }
  if (kind == FloodCommandKind::None) {
    sendJson(400, F("{\"ok\":false,\"error\":\"modo no valido\"}"));
    return;
  }
  bool queued = false;
  if (appLock(200)) {
    queued = g_app.commands.push(kind);
    appUnlock();
  }
  sendJson(queued ? 200 : 503, queued ? F("{\"ok\":true}")
                                      : F("{\"ok\":false,\"error\":\"cola llena, reintenta\"}"));
}

void handleFactory() {
  bool queued = false;
  if (appLock(200)) {
    queued = g_app.commands.push(FloodCommandKind::FactoryReset);
    appUnlock();
  }
  sendJson(queued ? 200 : 503, queued ? F("{\"ok\":true}")
                                      : F("{\"ok\":false,\"error\":\"cola llena, reintenta\"}"));
}

// Portal cautivo: cualquier URL desconocida (incluidos los sondeos de Android
// y iOS) redirige a la pagina del equipo.
void handleNotFound() {
  server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
  server.send(302, "text/plain", "");
}

// ------------------------------------------------- mantenimiento de la tarea

void servicePersistence() {
  uint8_t request = 0;
  FloodParams params;
  uint32_t dryMv = 0;
  uint32_t wetMv = 0;
  if (!appLock(20)) return;
  request = g_app.persistRequest;
  g_app.persistRequest = 0;
  if ((request & FLOOD_PERSIST_PARAMS) != 0) params = g_app.config.current();
  if ((request & FLOOD_PERSIST_CALIBRATION) != 0) {
    dryMv = g_app.dryCaptureMv;
    wetMv = g_app.wetCaptureMv;
  }
  appUnlock();

  if (request == 0) return;
  if ((request & FLOOD_PERSIST_PARAMS) != 0 && !storeSaveParams(params)) {
    Serial.println(F("[nvs] ERROR guardando parametros"));
  }
  if ((request & FLOOD_PERSIST_CALIBRATION) != 0 && !storeSaveCalibration(dryMv, wetMv)) {
    Serial.println(F("[nvs] ERROR guardando calibracion"));
  }
}

void startAp(const char* ssid, const char* password) {
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);
  IPAddress ip(192, 168, 4, 1);
  IPAddress mask(255, 255, 255, 0);
  WiFi.softAPConfig(ip, ip, mask);
  const bool ok = WiFi.softAP(ssid, password, FLOOD_AP_CHANNEL, 0, FLOOD_AP_MAX_CLIENTS);
  const String address = WiFi.softAPIP().toString();

  if (appLock(50)) {
    g_app.apUp = ok;
    snprintf(g_app.ip, sizeof(g_app.ip), "%s", address.c_str());
    appUnlock();
  }
  Serial.printf("[wifi] punto de acceso %s: SSID \"%s\" contrasena \"%s\" -> http://%s/\n",
                ok ? "ACTIVO" : "FALLO", ssid, password, address.c_str());
}

void serviceApRestart() {
  char ssid[sizeof(g_app.ssid)];
  char password[sizeof(FloodParams::apPassword)];
  bool restart = false;
  if (!appLock(20)) return;
  if (g_app.pendingApRestart) {
    restart = true;
    g_app.pendingApRestart = false;
    const FloodParams params = g_app.config.current();
    strncpy(password, params.apPassword, sizeof(password));
    password[sizeof(password) - 1] = '\0';
    strncpy(ssid, g_app.ssid, sizeof(ssid));
    ssid[sizeof(ssid) - 1] = '\0';
    g_app.apClients = 0;
  }
  appUnlock();

  if (!restart) return;
  Serial.println(F("[wifi] reiniciando el punto de acceso con la nueva contrasena"));
  WiFi.softAPdisconnect(false);
  delay(200);
  startAp(ssid, password);
}

void webTask(void*) {
  for (;;) {
    dns.processNextRequest();
    server.handleClient();
    servicePersistence();
    serviceApRestart();

    const uint8_t clients = WiFi.softAPgetStationNum();
    if (appLock(5)) {
      g_app.apClients = clients;
      appUnlock();
    }
    vTaskDelay(pdMS_TO_TICKS(FLOOD_WEB_POLL_MS));
  }
}

}  // namespace

void webStart(const char* ssid, const char* password) {
  if (appLock(100)) {
    snprintf(g_app.ssid, sizeof(g_app.ssid), "%s", ssid);
    appUnlock();
  }

  startAp(ssid, password);

  // Portal cautivo: cualquier nombre resuelve a la IP del equipo.
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/config", HTTP_GET, handleConfigGet);
  server.on("/api/config", HTTP_PUT, handleConfigPut);
  server.on("/api/calibrate", HTTP_POST, handleCalibrate);
  server.on("/api/mode", HTTP_POST, handleMode);
  server.on("/api/factory", HTTP_POST, handleFactory);
  server.onNotFound(handleNotFound);
  server.begin();

  xTaskCreatePinnedToCore(&webTask, "web", FLOOD_WEB_TASK_STACK, nullptr,
                          FLOOD_WEB_TASK_PRIORITY, nullptr, FLOOD_WEB_TASK_CORE);
  Serial.printf("[web] servidor HTTP arrancado en el core 0 (pagina en flash: %u bytes)\n",
                static_cast<unsigned>(sizeof(FLOOD_INDEX_HTML) - 1));
}
