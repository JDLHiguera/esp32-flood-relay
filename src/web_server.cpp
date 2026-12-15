#include "web_server.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
#include <string.h>

#include "app_state.h"
#include "flood_config.h"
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

// ------------------------------------------------------------- rutas HTTP

void handleRoot() {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", FLOOD_INDEX_HTML);
}

void handleStatus() {
  FloodTelemetry telemetry;
  FloodParams params;
  char ssid[33];
  char ip[16];
  if (!appLock(100)) {
    sendJson(503, F("{\"error\":\"equipo ocupado, reintenta\"}"));
    return;
  }
  telemetry = g_app.telemetry.snapshot();
  params = g_app.config.current();
  strncpy(ssid, g_app.ssid, sizeof(ssid) - 1);
  ssid[sizeof(ssid) - 1] = '\0';
  strncpy(ip, g_app.ip, sizeof(ip) - 1);
  ip[sizeof(ip) - 1] = '\0';
  const bool apUp = g_app.apUp;
  const uint8_t clients = g_app.apClients;
  appUnlock();

  const FloodStatus& st = telemetry.status;
  String body;
  body.reserve(1100);
  body += F("{\"mv\":");
  body += static_cast<unsigned long>(telemetry.moistureMv);
  body += F(",\"valid\":");
  body += st.readingValid ? F("true") : F("false");
  body += F(",\"state\":\"");
  body += floodStateText(st.state);
  body += F("\",\"stateCode\":");
  body += static_cast<int>(st.state);
  body += F(",\"pumpOn\":");
  body += st.pumpOn ? F("true") : F("false");
  body += F(",\"mode\":\"");
  body += floodModeText(st.mode);
  body += F("\",\"modeCode\":");
  body += static_cast<int>(st.mode);
  body += F(",\"runSec\":");
  body += static_cast<unsigned long>(st.pumpOnMs / 1000);
  body += F(",\"maxOnRemainingSec\":");
  body += static_cast<unsigned long>(st.pumpRemainingMs / 1000);
  body += F(",\"offRemainingSec\":");
  body += static_cast<unsigned long>(st.offRemainingMs / 1000);
  body += F(",\"forceRemainingSec\":");
  body += static_cast<unsigned long>(st.forceRemainingMs / 1000);
  body += F(",\"cycles\":");
  body += static_cast<unsigned>(st.cycles);
  body += F(",\"totalPumpSec\":");
  body += static_cast<unsigned long>(st.totalPumpMs / 1000);
  body += F(",\"reason\":\"");
  body += jsonEscaped(floodReasonText(st.reason));
  body += F("\",\"uptimeSec\":");
  body += static_cast<unsigned long>(telemetry.uptimeMs / 1000);
  body += F(",\"dryCaptureMv\":");
  body += static_cast<unsigned long>(telemetry.dryCaptureMv);
  body += F(",\"wetCaptureMv\":");
  body += static_cast<unsigned long>(telemetry.wetCaptureMv);
  body += F(",\"calibrated\":");
  body += telemetry.calibrated ? F("true") : F("false");
  body += F(",\"apUp\":");
  body += apUp ? F("true") : F("false");
  body += F(",\"apClients\":");
  body += static_cast<unsigned>(clients);
  body += F(",\"ssid\":\"");
  body += jsonEscaped(ssid);
  body += F("\",\"ip\":\"");
  body += jsonEscaped(ip);
  body += F("\",\"config\":{\"wetOnMv\":");
  body += static_cast<unsigned long>(params.wetOnMv);
  body += F(",\"dryOffMv\":");
  body += static_cast<unsigned long>(params.dryOffMv);
  body += F(",\"minOnSec\":");
  body += static_cast<unsigned long>(params.minOnMs / 1000);
  body += F(",\"minOffSec\":");
  body += static_cast<unsigned long>(params.minOffMs / 1000);
  body += F(",\"maxOnSec\":");
  body += static_cast<unsigned long>(params.maxOnMs / 1000);
  body += F(",\"settleSec\":");
  body += static_cast<unsigned long>(params.settleMs / 1000);
  body += F(",\"maxCycles\":");
  body += static_cast<unsigned>(params.maxCycles);
  body += F(",\"apPassword\":\"");
  body += jsonEscaped(params.apPassword);
  body += F("\"}}");
  sendJson(200, body);
}

void handleConfig() {
  FloodParams params;
  if (!appLock(200)) {
    sendJson(503, F("{\"ok\":false,\"error\":\"equipo ocupado, reintenta\"}"));
    return;
  }
  params = g_app.config.current();
  appUnlock();

  char previousPassword[sizeof(params.apPassword)];
  strncpy(previousPassword, params.apPassword, sizeof(previousPassword));
  previousPassword[sizeof(previousPassword) - 1] = '\0';

  params.wetOnMv = static_cast<uint32_t>(server.arg("wetOnMv").toInt());
  params.dryOffMv = static_cast<uint32_t>(server.arg("dryOffMv").toInt());
  params.minOnMs = static_cast<uint32_t>(server.arg("minOnSec").toInt()) * 1000UL;
  params.minOffMs = static_cast<uint32_t>(server.arg("minOffSec").toInt()) * 1000UL;
  params.maxOnMs = static_cast<uint32_t>(server.arg("maxOnSec").toInt()) * 1000UL;
  params.settleMs = static_cast<uint32_t>(server.arg("settleSec").toInt()) * 1000UL;
  params.maxCycles = static_cast<uint16_t>(server.arg("maxCycles").toInt());

  const String password = server.arg("apPassword");
  if (password.length() > 0) {
    strncpy(params.apPassword, password.c_str(), sizeof(params.apPassword) - 1);
    params.apPassword[sizeof(params.apPassword) - 1] = '\0';
  }

  FloodParamError err;
  if (!floodValidateParams(params, err)) {
    String body = F("{\"ok\":false,\"field\":");
    body += static_cast<int>(err.field);
    body += F(",\"error\":\"");
    body += jsonEscaped(floodParamErrorMessage(err));
    body += F("\"}");
    sendJson(400, body);
    return;
  }

  const bool passwordChanged = strcmp(previousPassword, params.apPassword) != 0;
  if (appLock(200)) {
    g_app.config.publish(params);
    g_app.persistRequest |= FLOOD_PERSIST_PARAMS;
    if (passwordChanged) g_app.pendingApRestart = true;
    appUnlock();
  }

  String body = F("{\"ok\":true,\"passwordChanged\":");
  body += passwordChanged ? F("true") : F("false");
  body += F("}");
  sendJson(200, body);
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
  server.on("/api/config", HTTP_POST, handleConfig);
  server.on("/api/calibrate", HTTP_POST, handleCalibrate);
  server.on("/api/mode", HTTP_POST, handleMode);
  server.on("/api/factory", HTTP_POST, handleFactory);
  server.onNotFound(handleNotFound);
  server.begin();

  xTaskCreatePinnedToCore(&webTask, "web", FLOOD_WEB_TASK_STACK, nullptr,
                          FLOOD_WEB_TASK_PRIORITY, nullptr, FLOOD_WEB_TASK_CORE);
  Serial.println(F("[web] servidor HTTP arrancado en el core 0"));
}
