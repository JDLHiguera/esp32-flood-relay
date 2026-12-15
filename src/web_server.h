// ---------------------------------------------------------------------------
// web_server.h - Punto de acceso, portal cautivo y servidor HTTP.
//
// Todo corre en una tarea propia fijada al core 0: el lazo de control (core 1)
// nunca espera a un cliente WiFi.
// ---------------------------------------------------------------------------
#pragma once

void webStart(const char* ssid, const char* password);
