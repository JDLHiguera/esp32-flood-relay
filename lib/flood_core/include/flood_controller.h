// ---------------------------------------------------------------------------
// flood_controller.h - Maquina de estados PURA del detector de inundacion.
//
// No incluye <Arduino.h>, no llama a millis() y no toca ningun pin: recibe el
// tiempo (ms) y la lectura de la sonda (mV) y decide si la bomba va encendida.
// Eso la hace compilable y testeable en el host (entorno 'native').
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

// Parametros de decision. Se construyen desde flood_config.h en el firmware y
// desde valores reducidos en los tests.
struct FloodSettings {
  uint32_t wetOnMv;   // <= este valor la sonda esta mojada
  uint32_t dryOffMv;  // >= este valor la sonda esta seca
  uint32_t minOnMs;   // tiempo minimo de bomba encendida
  uint32_t minOffMs;  // tiempo minimo entre parada y siguiente arranque
  uint32_t maxOnMs;   // corte de seguridad por marcha en seco
  uint32_t settleMs;  // espera tras parar antes de volver a evaluar
};

enum class FloodState : uint8_t {
  Idle,      // seca, bomba apagada, se puede arrancar si llega agua
  Pumping,   // bomba encendida
  Settling,  // acaba de parar: el agua se asienta, no se evalua la sonda
  FaultLock  // corte por MAX_ON: exige lectura seca sostenida para rearmar
};

enum class FloodReason : uint8_t {
  BootIdle,          // arranque: bomba apagada
  StartedWet,        // arranque por umbral de mojado
  StoppedDry,        // parada por umbral de seco (tras cumplir MIN_ON)
  MinOnHold,         // se quiso parar pero aun no se cumplio MIN_ON
  MaxOnProtection,   // corte de seguridad por MAX_ON
  SettleDone,        // termino la espera de asentamiento
  Rearmed            // rearme tras MAX_ON al leer seco sostenido
};

struct FloodStatus {
  FloodState state;
  FloodReason reason;       // ultimo evento/transicion
  bool pumpOn;              // salida: rele excitado
  bool wet;                 // estado de histeresis (true = mojado)
  uint32_t pumpOnMs;        // tiempo de la marcha actual (0 si apagada)
  uint32_t pumpRemainingMs; // margen hasta MAX_ON (0 si apagada)
  uint32_t offRemainingMs;  // margen hasta poder rearrancar (MIN_OFF)
};

class FloodController {
 public:
  explicit FloodController(const FloodSettings& settings);

  // Se llama periodicamente. nowMs es un reloj monotono que puede desbordar
  // (se resta sin signo, el desbordamiento de millis() no rompe nada).
  void update(uint32_t nowMs, uint32_t moistureMv);

  const FloodStatus& status() const { return status_; }

  // Recalibracion en caliente: aplica umbrales nuevos sin reiniciar.
  void setSettings(const FloodSettings& settings);

 private:
  static uint32_t since(uint32_t now, uint32_t stamp) { return now - stamp; }

  bool minOffElapsed(uint32_t nowMs) const;
  void startPump(uint32_t nowMs);
  void stopPump(uint32_t nowMs);
  void refreshStatus(uint32_t nowMs);

  FloodSettings cfg_;
  FloodState state_ = FloodState::Idle;
  FloodReason reason_ = FloodReason::BootIdle;
  FloodStatus status_ = {FloodState::Idle, FloodReason::BootIdle, false,
                         false, 0, 0, 0};
  bool wet_ = false;
  uint32_t pumpSince_ = 0;   // instante del ultimo arranque
  uint32_t stopSince_ = 0;   // instante de la ultima parada
  bool haveStopped_ = false; // hay parada previa (para MIN_OFF)
  uint32_t drySince_ = 0;    // inicio de la lectura seca sostenida (FaultLock)
  bool haveDrySince_ = false;
};
