// ---------------------------------------------------------------------------
// app_state.h - Estado compartido entre el lazo de control (core 1) y el
// servidor web (core 0), siempre bajo un mutex.
//
// El lazo es el unico que lee el ADC y escribe el rele; la web solo publica
// parametros y encola ordenes. Nadie espera a nadie: si no hay clientes WiFi,
// el rele se gobierna igual.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "flood_channels.h"

// Que hay que persistir en NVS (lo pide el lazo, lo escribe la tarea web).
constexpr uint8_t FLOOD_PERSIST_PARAMS = 1;
constexpr uint8_t FLOOD_PERSIST_CALIBRATION = 2;

struct AppShared {
  FloodConfigChannel config;
  FloodTelemetryChannel telemetry;
  FloodCommandQueue commands;

  // Ultimas capturas de calibracion (0 si nunca se ha calibrado).
  uint32_t dryCaptureMv = 0;
  uint32_t wetCaptureMv = 0;
  bool calibrated = false;

  uint8_t persistRequest = 0;  // peticiones pendientes de escribir en NVS

  // Datos del punto de acceso, para el log y la pagina.
  char ssid[32] = {0};
  char ip[16] = {0};
  bool apUp = false;
  uint8_t apClients = 0;
  bool pendingApRestart = false;  // la contrasena cambio: reiniciar el AP

  SemaphoreHandle_t mutex = nullptr;
};

extern AppShared g_app;

void appInit();
bool appLock(uint32_t timeoutMs = 50);
void appUnlock();
