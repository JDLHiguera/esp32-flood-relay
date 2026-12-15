// ---------------------------------------------------------------------------
// flood_config_json.h - Documento de configuracion del equipo: exportar e
// importar en JSON, con validacion estricta.
//
// Modulo PURO (sin Arduino): el mismo documento lo usan el archivo exportado,
// la API (GET/PUT /api/config) y la pagina web. Una sola serializacion.
//
//   {
//     "schemaVersion": 3,
//     "device": "FloodRelay-E874",
//     "firmware": "1.1.1",
//     "params": {
//       "wetOnMv": 777, "dryOffMv": 1623,
//       "minOnSec": 1, "minOffSec": 300, "maxOnSec": 5,
//       "maxCycles": 0,
//       "relay1Enabled": true, "relay1Pin": 26, "relay1ActiveLow": true,
//       "relay2Enabled": false, "relay2Pin": 25, "relay2ActiveLow": true,
//       "apSsid": "FloodRelay-E874",
//       "apPassword": "AguaFuera2026"
//     },
//     "calibration": { "dryMv": 2259, "wetMv": 142 }
//   }
// ---------------------------------------------------------------------------
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "flood_params.h"

constexpr uint32_t FLOOD_CONFIG_SCHEMA_VERSION = 3;
// v1: "settleSec" configurable (se acepta y se IGNORA: el asentamiento es fijo).
// v2: sin "settleSec" y sin los campos de rele.
// Las dos se siguen aceptando para que una copia de seguridad antigua no rompa;
// lo que el archivo no trae (reles) se deja como esta en el equipo.
constexpr uint32_t FLOOD_CONFIG_LEGACY_SCHEMA_VERSION = 1;
constexpr uint32_t FLOOD_CONFIG_V2_SCHEMA_VERSION = 2;
constexpr size_t FLOOD_CONFIG_FIELD_NAME = 24;
constexpr size_t FLOOD_CONFIG_ERROR_TEXT = 160;

// Documento completo: lo que se exporta, lo que se importa y lo que se aplica.
struct FloodConfigDoc {
  uint32_t schemaVersion = FLOOD_CONFIG_SCHEMA_VERSION;
  FloodParams params;
  uint32_t dryCaptureMv = 0;
  uint32_t wetCaptureMv = 0;
  bool calibrated = false;
  bool hasPassword = true;     // si el documento incluye apPassword
  bool hasCalibration = true;  // si el documento incluye capturas
  bool legacySettleIgnored = false;  // el archivo era v1 y traia settleSec
  char device[33] = {0};       // SSID del equipo (informativo)
  char firmware[16] = {0};
};

// Rellena el documento con el estado actual del equipo.
void floodConfigDocBuild(FloodConfigDoc& doc, const FloodParams& params, uint32_t dryCaptureMv,
                         uint32_t wetCaptureMv, bool calibrated);

// Serializa. Devuelve el numero de bytes que NECESITA (estilo snprintf): si es
// mayor que capacity-1, la salida quedo truncada y no debe usarse.
size_t floodConfigToJson(const FloodConfigDoc& doc, bool includePassword, char* out,
                         size_t capacity);

enum class FloodConfigErrorCode : uint8_t {
  None,
  Malformed,
  UnknownField,
  MissingField,
  WrongType,
  OutOfRange,
  BadRelation,
  UnsupportedSchemaVersion,
  BadCalibration,
  TooLong,
  TooDeep
};

struct FloodConfigError {
  FloodConfigErrorCode code = FloodConfigErrorCode::None;
  char field[FLOOD_CONFIG_FIELD_NAME] = {0};
};

// Mensaje en castellano listo para mostrar al usuario.
void floodConfigErrorText(const FloodConfigError& err, char* out, size_t capacity);

// Parsea y valida TODO el documento. Si devuelve false, 'doc' queda intacto
// (la validacion es todo o nada: un import invalido no aplica nada).
bool floodConfigFromJson(const char* json, size_t length, FloodConfigDoc& doc,
                         FloodConfigError& err);

// Un campo que cambia al aplicar un documento (para el resumen previo).
// El valor numerico deja la contraseña y la calibracion en 6 y 7 porque la
// pagina web los usa tal cual; los reles van detras.
enum class FloodConfigField : uint8_t {
  WetOnMv = 0,
  DryOffMv,
  MinOnSec,
  MinOffSec,
  MaxOnSec,
  MaxCycles,
  ApPassword,
  Calibration,
  Relay1,
  Relay2
};

struct FloodConfigChange {
  FloodConfigField field;
  uint32_t fromValue;
  uint32_t toValue;
};

// Etiqueta en castellano y unidad del campo ("min encendida", "s", ...).
const char* floodConfigFieldLabel(FloodConfigField field);
const char* floodConfigFieldUnit(FloodConfigField field);

// Diferencias entre dos documentos (como mucho 'capacity' entradas).
size_t floodConfigDiff(const FloodConfigDoc& current, const FloodConfigDoc& next,
                       FloodConfigChange* out, size_t capacity);
