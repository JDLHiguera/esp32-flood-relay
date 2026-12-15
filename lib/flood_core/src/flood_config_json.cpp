#include "flood_config_json.h"

#include <stdio.h>
#include <string.h>

#include "flood_config.h"
#include "flood_sensor.h"

namespace {

// ------------------------------------------------------------------ escritura

class Writer {
 public:
  Writer(char* out, size_t capacity) : out_(out), capacity_(capacity) {}

  void ch(char c) {
    if (len_ + 1 < capacity_) out_[len_] = c;
    ++len_;
  }
  void raw(const char* text) {
    while (*text != '\0') ch(*text++);
  }
  void number(uint32_t value) {
    char buffer[12];
    snprintf(buffer, sizeof(buffer), "%lu", static_cast<unsigned long>(value));
    raw(buffer);
  }
  void flag(bool value) { raw(value ? "true" : "false"); }
  void quoted(const char* text) {
    ch('"');
    for (const char* c = text; *c != '\0'; ++c) {
      if (*c == '"' || *c == '\\') ch('\\');
      ch(*c);
    }
    ch('"');
  }
  void finish() {
    if (capacity_ == 0) return;
    const size_t end = (len_ < capacity_) ? len_ : capacity_ - 1;
    out_[end] = '\0';
  }
  size_t length() const { return len_; }

 private:
  char* out_;
  size_t capacity_;
  size_t len_ = 0;
};

// ------------------------------------------------------------------- lectura

class Reader {
 public:
  Reader(const char* text, size_t length) : p_(text), end_(text + length) {}

  void skipWhitespace() {
    while (p_ < end_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\n' || *p_ == '\r')) ++p_;
  }

  bool atEnd() {
    skipWhitespace();
    return p_ >= end_;
  }

  bool peek(char expected) {
    skipWhitespace();
    return p_ < end_ && *p_ == expected;
  }

  bool eat(char expected) {
    if (!peek(expected)) return false;
    ++p_;
    return true;
  }

  bool readString(char* out, size_t capacity) {
    skipWhitespace();
    if (p_ >= end_ || *p_ != '"') return false;
    ++p_;
    size_t used = 0;
    while (p_ < end_ && *p_ != '"') {
      char c = *p_++;
      if (c == '\\') {
        if (p_ >= end_) return false;
        const char next = *p_++;
        switch (next) {
          case '"': c = '"'; break;
          case '\\': c = '\\'; break;
          case '/': c = '/'; break;
          case 'n': c = '\n'; break;
          case 't': c = '\t'; break;
          default: return false;  // escape no soportado
        }
      }
      if (capacity > 0 && used + 1 >= capacity) return false;  // demasiado largo
      if (out != nullptr) out[used] = c;
      ++used;
    }
    if (p_ >= end_) return false;
    ++p_;  // cierra comilla
    if (out != nullptr && capacity > 0) out[used < capacity ? used : capacity - 1] = '\0';
    return true;
  }

  bool readUnsigned(uint32_t& out) {
    skipWhitespace();
    if (p_ >= end_ || *p_ < '0' || *p_ > '9') return false;
    uint32_t value = 0;
    while (p_ < end_ && *p_ >= '0' && *p_ <= '9') {
      const uint32_t digit = static_cast<uint32_t>(*p_ - '0');
      if (value > (0xFFFFFFFFu - digit) / 10) return false;  // desbordamiento
      value = value * 10 + digit;
      ++p_;
    }
    out = value;
    return true;
  }

  bool readBool(bool& out) {
    skipWhitespace();
    if (static_cast<size_t>(end_ - p_) >= 4 && strncmp(p_, "true", 4) == 0) {
      p_ += 4;
      out = true;
      return true;
    }
    if (static_cast<size_t>(end_ - p_) >= 5 && strncmp(p_, "false", 5) == 0) {
      p_ += 5;
      out = false;
      return true;
    }
    return false;
  }

  // Salta arrays, objetos y escalares que no nos interesan (para dar un error
  // claro cuando aparece un campo desconocido que lleva un objeto dentro).
  bool skipValue(uint8_t depth) {
    skipWhitespace();
    if (p_ >= end_) return false;
    if (depth > 4) return false;
    const char c = *p_;
    if (c == '"') {
      return readString(nullptr, 0);
    }
    if (c == '{' || c == '[') {
      const char close = (c == '{') ? '}' : ']';
      ++p_;
      if (eat(close)) return true;
      for (;;) {
        if (c == '{') {
          if (!peek('"')) return false;
          if (!readString(nullptr, 0)) return false;
          if (!eat(':')) return false;
        }
        if (!skipValue(static_cast<uint8_t>(depth + 1))) return false;
        if (eat(',')) continue;
        return eat(close);
      }
    }
    // numero, true, false, null
    while (p_ < end_ && *p_ != ',' && *p_ != '}' && *p_ != ']' &&
           *p_ != ' ' && *p_ != '\n' && *p_ != '\r' && *p_ != '\t') {
      ++p_;
    }
    return true;
  }

  bool expectKey(const char* name) {
    // Consume comillas y compara: si no coincide deja el cursor tras el nombre.
    skipWhitespace();
    char key[FLOOD_CONFIG_FIELD_NAME];
    if (!readString(key, sizeof(key))) return false;
    if (strcmp(key, name) != 0) return false;
    return eat(':');
  }

  bool consumeKey(char* key, size_t capacity) {
    skipWhitespace();
    if (!readString(key, capacity)) return false;
    return eat(':');
  }

 private:
  const char* p_;
  const char* end_;
};

void setError(FloodConfigError& err, FloodConfigErrorCode code, const char* field) {
  err.code = code;
  strncpy(err.field, field, sizeof(err.field) - 1);
  err.field[sizeof(err.field) - 1] = '\0';
}

void mapParamError(const FloodParamError& paramError, FloodConfigError& err) {
  switch (paramError.field) {
    case FloodParamField::WetOnMv:
      setError(err, FloodConfigErrorCode::OutOfRange, "params.wetOnMv");
      break;
    case FloodParamField::DryOffMv:
      setError(err, FloodConfigErrorCode::OutOfRange, "params.dryOffMv");
      break;
    case FloodParamField::Hysteresis:
      setError(err, FloodConfigErrorCode::BadRelation, "params.dryOffMv");
      break;
    case FloodParamField::MinOn:
      setError(err, FloodConfigErrorCode::OutOfRange, "params.minOnSec");
      break;
    case FloodParamField::MinOff:
      setError(err, FloodConfigErrorCode::OutOfRange, "params.minOffSec");
      break;
    case FloodParamField::MaxOn:
      setError(err, FloodConfigErrorCode::OutOfRange, "params.maxOnSec");
      break;
    case FloodParamField::MaxOnVsMinOn:
      setError(err, FloodConfigErrorCode::BadRelation, "params.maxOnSec");
      break;
    case FloodParamField::MaxCycles:
      setError(err, FloodConfigErrorCode::OutOfRange, "params.maxCycles");
      break;
    case FloodParamField::ApPassword:
      setError(err, FloodConfigErrorCode::OutOfRange, "params.apPassword");
      break;
    case FloodParamField::Relay1Pin:
      setError(err, FloodConfigErrorCode::OutOfRange, "params.relay1Pin");
      break;
    case FloodParamField::Relay2Pin:
      setError(err, FloodConfigErrorCode::OutOfRange, "params.relay2Pin");
      break;
    case FloodParamField::RelayPinSensor:
    case FloodParamField::RelayPinLed:
    case FloodParamField::RelayPinClash:
      setError(err, FloodConfigErrorCode::BadRelation, "params.relayPin");
      break;
    case FloodParamField::None:
      setError(err, FloodConfigErrorCode::None, "");
      break;
  }
}

// Parsea el objeto "params" sobre un FloodParams ya inicializado.
bool parseParams(Reader& reader, FloodParams& params, bool& hasPassword, bool& legacySettle,
                 FloodConfigError& err) {
  if (!reader.eat('{')) {
    setError(err, FloodConfigErrorCode::WrongType, "params");
    return false;
  }
  bool seen[7] = {false, false, false, false, false, false, false};
  if (reader.eat('}')) {
    setError(err, FloodConfigErrorCode::MissingField, "params");
    return false;
  }
  while (true) {
    char key[FLOOD_CONFIG_FIELD_NAME];
    if (!reader.consumeKey(key, sizeof(key))) {
      setError(err, FloodConfigErrorCode::Malformed, "params");
      return false;
    }
    uint32_t value = 0;
    if (strcmp(key, "wetOnMv") == 0 || strcmp(key, "dryOffMv") == 0 ||
        strcmp(key, "minOnSec") == 0 || strcmp(key, "minOffSec") == 0 ||
        strcmp(key, "maxOnSec") == 0 || strcmp(key, "maxCycles") == 0) {
      if (!reader.readUnsigned(value)) {
        char path[FLOOD_CONFIG_FIELD_NAME + 8];
        snprintf(path, sizeof(path), "params.%s", key);
        setError(err, FloodConfigErrorCode::WrongType, path);
        return false;
      }
      int index = -1;
      if (strcmp(key, "wetOnMv") == 0) {
        params.wetOnMv = value;
        index = 0;
      } else if (strcmp(key, "dryOffMv") == 0) {
        params.dryOffMv = value;
        index = 1;
      } else if (strcmp(key, "minOnSec") == 0) {
        params.minOnMs = value * 1000UL;
        index = 2;
      } else if (strcmp(key, "minOffSec") == 0) {
        params.minOffMs = value * 1000UL;
        index = 3;
      } else if (strcmp(key, "maxOnSec") == 0) {
        params.maxOnMs = value * 1000UL;
        index = 4;
      } else {
        params.maxCycles = static_cast<uint16_t>(value > 0xFFFF ? 0xFFFF : value);
        index = 5;
      }
      seen[index] = true;
    } else if (strcmp(key, "apPassword") == 0) {
      char password[sizeof(params.apPassword)];
      if (!reader.readString(password, sizeof(password))) {
        setError(err, FloodConfigErrorCode::WrongType, "params.apPassword");
        return false;
      }
      strncpy(params.apPassword, password, sizeof(params.apPassword) - 1);
      params.apPassword[sizeof(params.apPassword) - 1] = '\0';
      hasPassword = true;
    } else if (strncmp(key, "relay", 5) == 0) {
      uint8_t slot = 0;
      const char* rest = key + 5;
      uint8_t digit = static_cast<uint8_t>(*rest - '0');
      if (digit < 1 || digit > FLOOD_RELAY_SLOTS) {
        char path[FLOOD_CONFIG_FIELD_NAME + 8];
        snprintf(path, sizeof(path), "params.%s", key);
        setError(err, FloodConfigErrorCode::UnknownField, path);
        return false;
      }
      slot = static_cast<uint8_t>(digit - 1);
      ++rest;
      char path[FLOOD_CONFIG_FIELD_NAME + 8];
      snprintf(path, sizeof(path), "params.%s", key);
      if (strcmp(rest, "Enabled") == 0) {
        bool flag = false;
        if (!reader.readBool(flag)) {
          setError(err, FloodConfigErrorCode::WrongType, path);
          return false;
        }
        params.relayEnabled[slot] = flag;
      } else if (strcmp(rest, "ActiveLow") == 0) {
        bool flag = false;
        if (!reader.readBool(flag)) {
          setError(err, FloodConfigErrorCode::WrongType, path);
          return false;
        }
        params.relayActiveLow[slot] = flag;
      } else if (strcmp(rest, "Pin") == 0) {
        if (!reader.readUnsigned(value)) {
          setError(err, FloodConfigErrorCode::WrongType, path);
          return false;
        }
        if (value > 255) {
          setError(err, FloodConfigErrorCode::OutOfRange, path);
          return false;
        }
        params.relayPin[slot] = static_cast<uint8_t>(value);
      } else {
        setError(err, FloodConfigErrorCode::UnknownField, path);
        return false;
      }
    } else if (strcmp(key, "settleSec") == 0) {
      // Campo de la version 1: se acepta, se valida como numero y se IGNORA.
      uint32_t ignored = 0;
      if (!reader.readUnsigned(ignored)) {
        setError(err, FloodConfigErrorCode::WrongType, "params.settleSec");
        return false;
      }
      legacySettle = true;
    } else if (strcmp(key, "apSsid") == 0) {
      char ignored[33];
      if (!reader.readString(ignored, sizeof(ignored))) {
        setError(err, FloodConfigErrorCode::WrongType, "params.apSsid");
        return false;
      }
    } else {
      char path[FLOOD_CONFIG_FIELD_NAME + 8];
      snprintf(path, sizeof(path), "params.%s", key);
      setError(err, FloodConfigErrorCode::UnknownField, path);
      return false;
    }

    if (reader.eat(',')) continue;
    if (reader.eat('}')) break;
    setError(err, FloodConfigErrorCode::Malformed, "params");
    return false;
  }

  // Campos obligatorios dentro de params.
  static const char* kRequired[] = {"params.wetOnMv", "params.dryOffMv", "params.minOnSec",
                                    "params.minOffSec", "params.maxOnSec", "params.maxCycles"};
  for (size_t i = 0; i < sizeof(kRequired) / sizeof(kRequired[0]); ++i) {
    if (!seen[i]) {
      setError(err, FloodConfigErrorCode::MissingField, kRequired[i]);
      return false;
    }
  }
  return true;
}

bool parseCalibration(Reader& reader, uint32_t& dryMv, uint32_t& wetMv, FloodConfigError& err) {
  if (!reader.eat('{')) {
    setError(err, FloodConfigErrorCode::WrongType, "calibration");
    return false;
  }
  bool haveDry = false;
  bool haveWet = false;
  if (reader.eat('}')) {
    setError(err, FloodConfigErrorCode::MissingField, "calibration");
    return false;
  }
  while (true) {
    char key[FLOOD_CONFIG_FIELD_NAME];
    if (!reader.consumeKey(key, sizeof(key))) {
      setError(err, FloodConfigErrorCode::Malformed, "calibration");
      return false;
    }
    uint32_t value = 0;
    if (strcmp(key, "dryMv") == 0) {
      if (!reader.readUnsigned(value)) {
        setError(err, FloodConfigErrorCode::WrongType, "calibration.dryMv");
        return false;
      }
      dryMv = value;
      haveDry = true;
    } else if (strcmp(key, "wetMv") == 0) {
      if (!reader.readUnsigned(value)) {
        setError(err, FloodConfigErrorCode::WrongType, "calibration.wetMv");
        return false;
      }
      wetMv = value;
      haveWet = true;
    } else {
      char path[FLOOD_CONFIG_FIELD_NAME + 13];
      snprintf(path, sizeof(path), "calibration.%s", key);
      setError(err, FloodConfigErrorCode::UnknownField, path);
      return false;
    }
    if (reader.eat(',')) continue;
    if (reader.eat('}')) break;
    setError(err, FloodConfigErrorCode::Malformed, "calibration");
    return false;
  }
  if (!haveDry || !haveWet) {
    setError(err, FloodConfigErrorCode::MissingField, haveDry ? "calibration.wetMv"
                                                              : "calibration.dryMv");
    return false;
  }
  return true;
}

}  // namespace

void floodConfigDocBuild(FloodConfigDoc& doc, const FloodParams& params, uint32_t dryCaptureMv,
                         uint32_t wetCaptureMv, bool calibrated) {
  doc.params = params;
  doc.dryCaptureMv = dryCaptureMv;
  doc.wetCaptureMv = wetCaptureMv;
  doc.calibrated = calibrated;
  doc.hasPassword = true;
  doc.hasCalibration = true;
}

size_t floodConfigToJson(const FloodConfigDoc& doc, bool includePassword, char* out,
                         size_t capacity) {
  Writer writer(out, capacity);
  writer.raw("{\"schemaVersion\":");
  writer.number(FLOOD_CONFIG_SCHEMA_VERSION);
  writer.raw(",\"device\":");
  writer.quoted(doc.device);
  writer.raw(",\"firmware\":");
  writer.quoted(doc.firmware);
  writer.raw(",\"params\":{\"wetOnMv\":");
  writer.number(doc.params.wetOnMv);
  writer.raw(",\"dryOffMv\":");
  writer.number(doc.params.dryOffMv);
  writer.raw(",\"minOnSec\":");
  writer.number(doc.params.minOnMs / 1000UL);
  writer.raw(",\"minOffSec\":");
  writer.number(doc.params.minOffMs / 1000UL);
  writer.raw(",\"maxOnSec\":");
  writer.number(doc.params.maxOnMs / 1000UL);
  writer.raw(",\"maxCycles\":");
  writer.number(doc.params.maxCycles);
  for (uint8_t slot = 0; slot < FLOOD_RELAY_SLOTS; ++slot) {
    char key[24];
    snprintf(key, sizeof(key), ",\"relay%uEnabled\":", static_cast<unsigned>(slot + 1));
    writer.raw(key);
    writer.flag(doc.params.relayEnabled[slot]);
    snprintf(key, sizeof(key), ",\"relay%uPin\":", static_cast<unsigned>(slot + 1));
    writer.raw(key);
    writer.number(doc.params.relayPin[slot]);
    snprintf(key, sizeof(key), ",\"relay%uActiveLow\":", static_cast<unsigned>(slot + 1));
    writer.raw(key);
    writer.flag(doc.params.relayActiveLow[slot]);
  }
  writer.raw(",\"apSsid\":");
  writer.quoted(doc.device);
  if (includePassword && doc.hasPassword) {
    writer.raw(",\"apPassword\":");
    writer.quoted(doc.params.apPassword);
  }
  writer.raw("}");
  if (doc.hasCalibration) {
    writer.raw(",\"calibration\":{\"dryMv\":");
    writer.number(doc.dryCaptureMv);
    writer.raw(",\"wetMv\":");
    writer.number(doc.wetCaptureMv);
    writer.raw("}");
  }
  writer.raw("}");
  writer.finish();
  return writer.length();
}

bool floodConfigFromJson(const char* json, size_t length, FloodConfigDoc& doc,
                         FloodConfigError& err) {
  err = FloodConfigError();
  if (json == nullptr || length == 0) {
    setError(err, FloodConfigErrorCode::Malformed, "");
    return false;
  }

  // Se trabaja sobre una copia local: si algo falla, 'doc' no se toca.
  FloodConfigDoc candidate = doc;
  candidate.params = doc.params;
  candidate.hasPassword = false;
  candidate.hasCalibration = false;

  Reader reader(json, length);
  if (!reader.eat('{')) {
    setError(err, FloodConfigErrorCode::Malformed, "");
    return false;
  }

  bool haveSchema = false;
  bool haveParams = false;
  bool closed = false;

  if (reader.eat('}')) {
    setError(err, FloodConfigErrorCode::MissingField, "params");
    return false;
  }

  while (true) {
    char key[FLOOD_CONFIG_FIELD_NAME];
    if (!reader.consumeKey(key, sizeof(key))) {
      setError(err, FloodConfigErrorCode::Malformed, "");
      return false;
    }

    if (strcmp(key, "schemaVersion") == 0) {
      uint32_t version = 0;
      if (!reader.readUnsigned(version)) {
        setError(err, FloodConfigErrorCode::WrongType, "schemaVersion");
        return false;
      }
      if (version != FLOOD_CONFIG_SCHEMA_VERSION &&
          version != FLOOD_CONFIG_V2_SCHEMA_VERSION &&
          version != FLOOD_CONFIG_LEGACY_SCHEMA_VERSION) {
        setError(err, FloodConfigErrorCode::UnsupportedSchemaVersion, "schemaVersion");
        return false;
      }
      candidate.schemaVersion = version;
      haveSchema = true;
    } else if (strcmp(key, "device") == 0) {
      if (!reader.readString(candidate.device, sizeof(candidate.device))) {
        setError(err, FloodConfigErrorCode::WrongType, "device");
        return false;
      }
    } else if (strcmp(key, "firmware") == 0) {
      if (!reader.readString(candidate.firmware, sizeof(candidate.firmware))) {
        setError(err, FloodConfigErrorCode::WrongType, "firmware");
        return false;
      }
    } else if (strcmp(key, "params") == 0) {
      if (!parseParams(reader, candidate.params, candidate.hasPassword,
                       candidate.legacySettleIgnored, err)) return false;
      haveParams = true;
    } else if (strcmp(key, "calibration") == 0) {
      uint32_t dryMv = 0;
      uint32_t wetMv = 0;
      if (!parseCalibration(reader, dryMv, wetMv, err)) return false;
      FloodThresholds thresholds;
      if (!floodThresholdsFromCaptures(dryMv, wetMv, thresholds)) {
        setError(err, FloodConfigErrorCode::BadCalibration, "calibration");
        return false;
      }
      candidate.dryCaptureMv = dryMv;
      candidate.wetCaptureMv = wetMv;
      candidate.calibrated = true;
      candidate.hasCalibration = true;
    } else {
      char path[FLOOD_CONFIG_FIELD_NAME];
      snprintf(path, sizeof(path), "%s", key);
      setError(err, FloodConfigErrorCode::UnknownField, path);
      return false;
    }

    if (reader.eat(',')) continue;
    if (reader.eat('}')) {
      closed = true;
      break;
    }
    setError(err, FloodConfigErrorCode::Malformed, "");
    return false;
  }

  if (!closed) {
    setError(err, FloodConfigErrorCode::Malformed, "");
    return false;
  }
  if (!reader.atEnd()) {
    setError(err, FloodConfigErrorCode::Malformed, "");
    return false;
  }
  if (!haveSchema) {
    setError(err, FloodConfigErrorCode::MissingField, "schemaVersion");
    return false;
  }
  if (!haveParams) {
    setError(err, FloodConfigErrorCode::MissingField, "params");
    return false;
  }

  // Relaciones y rangos, con los mensajes del modulo de parametros.
  FloodParamError paramError;
  if (candidate.params.maxCycles > FLOOD_P_MAX_CYCLES_MAX) {
    setError(err, FloodConfigErrorCode::OutOfRange, "params.maxCycles");
    return false;
  }
  if (candidate.hasPassword && !floodPasswordValid(candidate.params.apPassword)) {
    setError(err, FloodConfigErrorCode::OutOfRange, "params.apPassword");
    return false;
  }
  if (!floodValidateParams(candidate.params, paramError)) {
    mapParamError(paramError, err);
    return false;
  }

  doc = candidate;
  err = FloodConfigError();
  return true;
}

void floodConfigErrorText(const FloodConfigError& err, char* out, size_t capacity) {
  if (out == nullptr || capacity == 0) return;
  const char* field = err.field;
  switch (err.code) {
    case FloodConfigErrorCode::None:
      snprintf(out, capacity, "Sin errores");
      break;
    case FloodConfigErrorCode::Malformed:
      snprintf(out, capacity, "El JSON no esta bien formado (revisa llaves y comas).");
      break;
    case FloodConfigErrorCode::UnknownField:
      snprintf(out, capacity, "Campo desconocido: \"%s\". Revisa que sea un archivo de este equipo.", field);
      break;
    case FloodConfigErrorCode::MissingField:
      snprintf(out, capacity, "Falta el campo obligatorio \"%s\".", field);
      break;
    case FloodConfigErrorCode::WrongType:
      snprintf(out, capacity, "El campo \"%s\" tiene un tipo incorrecto (se esperaba un numero o un texto).", field);
      break;
    case FloodConfigErrorCode::OutOfRange:
      snprintf(out, capacity, "El campo \"%s\" esta fuera del rango permitido.", field);
      break;
    case FloodConfigErrorCode::BadRelation:
      if (strcmp(field, "params.relayPin") == 0) {
        snprintf(out, capacity,
                 "Los pines de los reles no son validos: no pueden ser el de la sonda (D34) ni el del LED (D2), y los dos reles no pueden compartir pin.");
      } else if (strcmp(field, "params.dryOffMv") == 0) {
        snprintf(out, capacity,
                 "El umbral de parada debe superar en mas de 100 mV al de arranque (se esperaba seco > mojado + 100).");
      } else {
        snprintf(out, capacity,
                 "El tiempo maximo encendido debe ser mayor que el minimo encendido.");
      }
      break;
    case FloodConfigErrorCode::UnsupportedSchemaVersion:
      snprintf(out, capacity, "Version de archivo no soportada en \"%s\" (se admiten la 1, la 2 y la 3).", field);
      break;
    case FloodConfigErrorCode::BadCalibration:
      snprintf(out, capacity,
               "La calibracion no es valida: el valor de SECO debe superar al de MOJADO por al menos 400 mV.");
      break;
    case FloodConfigErrorCode::TooLong:
      snprintf(out, capacity, "El campo \"%s\" es demasiado largo.", field);
      break;
    case FloodConfigErrorCode::TooDeep:
      snprintf(out, capacity, "El JSON tiene demasiados niveles de anidamiento.");
      break;
  }
}

const char* floodConfigFieldLabel(FloodConfigField field) {
  switch (field) {
    case FloodConfigField::WetOnMv:
      return "umbral de arranque";
    case FloodConfigField::DryOffMv:
      return "umbral de parada";
    case FloodConfigField::MinOnSec:
      return "minimo encendida";
    case FloodConfigField::MinOffSec:
      return "minimo apagada";
    case FloodConfigField::MaxOnSec:
      return "maximo encendida";
    case FloodConfigField::MaxCycles:
      return "limite de ciclos";
    case FloodConfigField::ApPassword:
      return "contrasena del WiFi";
    case FloodConfigField::Calibration:
      return "calibracion";
    case FloodConfigField::Relay1:
      return "rele 1";
    case FloodConfigField::Relay2:
      return "rele 2";
  }
  return "?";
}

const char* floodConfigFieldUnit(FloodConfigField field) {
  switch (field) {
    case FloodConfigField::WetOnMv:
    case FloodConfigField::DryOffMv:
      return "mV";
    case FloodConfigField::MinOnSec:
    case FloodConfigField::MinOffSec:
    case FloodConfigField::MaxOnSec:
      return "s";
    case FloodConfigField::MaxCycles:
      return "ciclos";
    case FloodConfigField::ApPassword:
      return "";
    case FloodConfigField::Calibration:
      return "";
    case FloodConfigField::Relay1:
    case FloodConfigField::Relay2:
      return "";
  }
  return "";
}

size_t floodConfigDiff(const FloodConfigDoc& current, const FloodConfigDoc& next,
                       FloodConfigChange* out, size_t capacity) {
  size_t count = 0;
  const auto add = [&](FloodConfigField field, uint32_t from, uint32_t to) {
    if (from == to) return;
    if (out != nullptr && count < capacity) {
      out[count].field = field;
      out[count].fromValue = from;
      out[count].toValue = to;
    }
    ++count;
  };

  add(FloodConfigField::WetOnMv, current.params.wetOnMv, next.params.wetOnMv);
  add(FloodConfigField::DryOffMv, current.params.dryOffMv, next.params.dryOffMv);
  add(FloodConfigField::MinOnSec, current.params.minOnMs / 1000UL, next.params.minOnMs / 1000UL);
  add(FloodConfigField::MinOffSec, current.params.minOffMs / 1000UL, next.params.minOffMs / 1000UL);
  add(FloodConfigField::MaxOnSec, current.params.maxOnMs / 1000UL, next.params.maxOnMs / 1000UL);
  add(FloodConfigField::MaxCycles, current.params.maxCycles, next.params.maxCycles);

  if (next.hasPassword && strcmp(current.params.apPassword, next.params.apPassword) != 0) {
    add(FloodConfigField::ApPassword, 1, 0);
  }
  if (next.hasCalibration &&
      (current.dryCaptureMv != next.dryCaptureMv || current.wetCaptureMv != next.wetCaptureMv)) {
    add(FloodConfigField::Calibration, current.dryCaptureMv, next.dryCaptureMv);
  }

  // Reles: se resume un solo cambio por rele aunque toque habilitado, pin y
  // polaridad. El valor empaquetado solo sirve para detectar "cambio"; la
  // pagina lo muestra como "cambia la configuracion del pin".
  for (uint8_t slot = 0; slot < FLOOD_RELAY_SLOTS; ++slot) {
    const auto packed = [](const FloodParams& p, uint8_t s) {
      return static_cast<uint32_t>(p.relayPin[s]) +
             (p.relayEnabled[s] ? 100u : 0u) + (p.relayActiveLow[s] ? 1000u : 0u);
    };
    add(slot == 0 ? FloodConfigField::Relay1 : FloodConfigField::Relay2,
        packed(current.params, slot), packed(next.params, slot));
  }
  return count;
}
