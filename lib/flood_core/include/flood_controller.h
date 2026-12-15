// ---------------------------------------------------------------------------
// flood_controller.h - Maquina de estados PURA del detector de inundacion.
//
// No incluye <Arduino.h>, no llama a millis() y no toca ningun pin: recibe el
// tiempo (ms) y la lectura de la sonda (mV) y decide si la bomba va encendida.
// Eso la hace compilable y testeable en el host (entorno 'native').
//
// Es la UNICA autoridad sobre el rele: el servidor web solo cambia parametros
// y publica ordenes (forzado, calibracion); nunca escribe el pin.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

// Parametros de decision. Se construyen desde los parametros de usuario
// (floodSettingsFromParams) y se reducen en los tests.
struct FloodSettings {
  uint32_t wetOnMv;   // <= este valor la sonda esta mojada
  uint32_t dryOffMv;  // >= este valor la sonda esta seca
  uint32_t minOnMs;   // tiempo minimo de bomba encendida
  uint32_t minOffMs;  // tiempo minimo entre parada y siguiente arranque
  uint32_t maxOnMs;   // corte de seguridad por marcha en seco
  uint32_t settleMs;  // espera tras parar antes de volver a evaluar
  uint16_t maxCycles = 0;        // 0 = sin limite de arranques
  uint16_t invalidReadings = 5;  // lecturas fuera de rango para declarar INVALIDA
  uint32_t forceTimeoutMs = 600000;  // caducidad del modo forzado
};

enum class FloodState : uint8_t {
  Idle,       // seca, bomba apagada, se puede arrancar si llega agua
  Pumping,    // bomba encendida
  Settling,   // acaba de parar: el agua se asienta, no se evalua la sonda
  FaultLock,  // fallo de sonda (lecturas imposibles): exige seca sostenida
  CycleLock,  // limite de ciclos alcanzado: exige lectura seca para rearmar
  Invalid     // lectura fuera de rango: bomba apagada, aviso visible
};

enum class FloodReason : uint8_t {
  BootIdle,
  StartedWet,
  StoppedDry,
  MinOnHold,
  MaxOnProtection,  // corte de MAX_ON en modo forzado (no se re-arranca solo)
  MaxOnCycleEnd,    // fin de un ciclo de bombeo: descanso y reintento
  SettleDone,
  Rearmed,
  CycleLimit,
  ReadingInvalid,
  ReadingRestored,
  ForcedOn,
  ForcedOff,
  ForceExpired
};

// Modo de operacion. El forzado caduca solo tras settings.forceTimeoutMs.
enum class FloodMode : uint8_t { Auto, ForceOn, ForceOff };

// Lo que dice la sonda AHORA (latch de histeresis sobre la ultima lectura
// valida). Es independiente de lo que este haciendo la bomba.
enum class FloodDetection : uint8_t { Dry = 0, Wet = 1, Invalid = 2 };

// Por que la bomba esta apagada, si es que hay algo que la retiene.
enum class FloodBlock : uint8_t { None = 0, MinOff = 1, Cycles = 2, Sensor = 3 };

struct FloodStatus {
  FloodState state = FloodState::Idle;
  FloodReason reason = FloodReason::BootIdle;
  FloodMode mode = FloodMode::Auto;
  bool pumpOn = false;        // salida: rele excitado
  bool wet = false;           // estado de histeresis (true = mojado)
  bool readingValid = true;   // ultima lectura dentro de rango
  FloodDetection detection = FloodDetection::Dry;  // SECO/MOJADO/INVALIDA (del latch)
  FloodBlock blockedBy = FloodBlock::None;         // por que esta apagada
  uint32_t pumpOnMs = 0;      // tiempo de la marcha actual (0 si apagada)
  uint32_t pumpRemainingMs = 0;  // margen hasta MAX_ON (0 si apagada)
  uint32_t offRemainingMs = 0;   // margen hasta poder rearrancar (MIN_OFF)
  uint32_t forceRemainingMs = 0; // margen hasta que el forzado caduque
  uint16_t cycles = 0;        // arranques desde el encendido
  uint32_t totalPumpMs = 0;   // tiempo acumulado de bomba encendida
};

class FloodController {
 public:
  explicit FloodController(const FloodSettings& settings);

  // Se llama periodicamente. nowMs es un reloj monotono que puede desbordar
  // (se resta sin signo, el desbordamiento de millis() no rompe nada).
  void update(uint32_t nowMs, uint32_t moistureMv);

  const FloodStatus& status() const { return status_; }

  // Recalibracion/recarga en caliente: aplica umbrales y tiempos nuevos sin
  // reiniciar (el estado y los cronometros se conservan).
  void setSettings(const FloodSettings& settings);

  // AUTO / FORZAR ENCENDIDO / FORZAR APAGADO. El forzado arranca su cuenta
  // atras en nowMs y vuelve solo a AUTO al caducar.
  void setMode(FloodMode mode, uint32_t nowMs);

 private:
  static uint32_t since(uint32_t now, uint32_t stamp) { return now - stamp; }

  bool minOffElapsed(uint32_t nowMs) const;
  bool cyclesAllowed() const;
  bool validReading(uint32_t mv) const;
  void startPump(uint32_t nowMs);
  void stopPump(uint32_t nowMs);
  void enterLock(FloodState lock, FloodReason reason, uint32_t nowMs);
  void refreshStatus(uint32_t nowMs);

  FloodSettings cfg_;
  FloodState state_ = FloodState::Idle;
  FloodReason reason_ = FloodReason::BootIdle;
  FloodStatus status_;
  FloodMode mode_ = FloodMode::Auto;

  bool wet_ = false;
  bool pumpOn_ = false;
  bool readingValid_ = true;

  uint32_t pumpSince_ = 0;    // instante del ultimo arranque
  uint32_t stopSince_ = 0;    // instante de la ultima parada
  bool haveStopped_ = false;  // hay parada previa (para MIN_OFF)
  uint32_t drySince_ = 0;     // inicio de la lectura seca sostenida (bloqueos)
  bool haveDrySince_ = false;
  uint32_t modeSince_ = 0;    // instante del ultimo cambio de modo
  bool forceCut_ = false;     // el forzado ya se corto por MAX_ON: no re-arranca solo

  uint16_t invalidCount_ = 0;
  uint16_t cycles_ = 0;
  uint32_t pumpAccumMs_ = 0;  // tiempo de bomba de las marchas ya cerradas
};
