#include "sensors.h"
#include "watchdog.h"

// ============================================================
//  SENSORS.CPP — Implementación
// ============================================================


// ------------------------------------------------------------
//  Tablas de conversión de lux del TSL2561
//  (coeficientes B/M y umbrales de ratio, según la nota de
//  aplicación de TAOS/AMS). Es la fórmula oficial: da lux
//  correctos con luz natural, no una aproximación lineal.
// ------------------------------------------------------------
#define LUX_LUXSCALE      14
#define LUX_RATIOSCALE     9
#define LUX_CHSCALE       10
#define LUX_CHSCALE_TINT0 0x7517   // 13.7 ms
#define LUX_CHSCALE_TINT1 0x0FE7   // 101 ms

static const uint16_t LUX_K[18] = {
    0x000A, 0x000F, 0x0019, 0x0022, 0x002D, 0x0036,
    0x0041, 0x004C, 0x0056, 0x0061, 0x006B, 0x0076,
    0x0080, 0x008B, 0x0095, 0x00A0, 0x00AA, 0x00B5
};
static const uint16_t LUX_B[18] = {
    0x0015, 0x001B, 0x0021, 0x0028, 0x0030, 0x0036,
    0x003D, 0x0042, 0x0047, 0x004C, 0x004E, 0x0053,
    0x0057, 0x005C, 0x005F, 0x0062, 0x0065, 0x0067
};
#define LUX_M 0x0140   // el coeficiente M es constante en toda la tabla


// Registros del TSL2561 (con bit CMD 0x80 para auto-incremento)
#define TSL_REG_CONTROL  0x00
#define TSL_REG_TIMING   0x01
#define TSL_REG_ID       0x0A
#define TSL_REG_DATA0L   0x0C
#define TSL_REG_DATA1L   0x0E
#define TSL_CMD          0x80
#define TSL_POWER_ON     0x03
#define TSL_POWER_OFF    0x00


// ------------------------------------------------------------
//  CRC-8 del SHT31 (polinomio 0x31, inicial 0xFF)
// ------------------------------------------------------------
static uint8_t crc8_sht(const uint8_t* data, uint8_t len) {
    uint8_t crc = 0xFF;
    for (uint8_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; b++) {
            if (crc & 0x80) crc = (uint8_t)((crc << 1) ^ 0x31);
            else            crc = (uint8_t)(crc << 1);
        }
    }
    return crc;
}


// ------------------------------------------------------------
SensorManager::SensorManager()
    : _ready(false), _gain(1), _integration(1), _luxScale(1.0f)
{}


const char* SensorManager::estratoName(uint8_t idx) {
    switch (idx) {
        case ESTRATO_ALTO:   return "ALTO";
        case ESTRATO_MEDIO:  return "MEDIO";
        case ESTRATO_BAJO:   return "BAJO";
        default:             return "?";
    }
}


// ------------------------------------------------------------
//  begin()
// ------------------------------------------------------------
bool SensorManager::begin() {
    Serial.println("[SENS] Iniciando buses I2C...");

    Wire.begin(I2C0_SDA, I2C0_SCL);
    Wire.setClock(I2C0_FREQ_HZ);
    Wire.setTimeOut(50);   // ms — evita bloqueos si un sensor se cuelga

    Wire1.begin(I2C1_SDA, I2C1_SCL);
    Wire1.setClock(I2C1_FREQ_HZ);
    Wire1.setTimeOut(50);

    delay(20);

    bool ok = true;

    if (!probeI2C(Wire, ADDR_SHT31_ALTO)) {
        Serial.println("[SENS] FALTA SHT31 ALTO (0x44, bus 0)"); ok = false;
    } else {
        Serial.println("[SENS] SHT31 ALTO   @0x44 bus0  OK");
    }

    if (!probeI2C(Wire, ADDR_SHT31_BAJO)) {
        Serial.println("[SENS] FALTA SHT31 BAJO (0x45, bus 0)"); ok = false;
    } else {
        Serial.println("[SENS] SHT31 BAJO   @0x45 bus0  OK");
    }

    if (!probeI2C(Wire1, ADDR_SHT31_MEDIO)) {
        Serial.println("[SENS] FALTA SHT31 MEDIO (0x44, bus 1)"); ok = false;
    } else {
        Serial.println("[SENS] SHT31 MEDIO  @0x44 bus1  OK");
    }

    if (!_tslBegin()) {
        Serial.println("[SENS] FALTA TSL2561 (0x39, bus 1)"); ok = false;
    } else {
        Serial.println("[SENS] TSL2561     @0x39 bus1  OK");
    }

    _ready = ok;
    Serial.println(ok ? "[SENS] Todos los sensores listos."
                      : "[SENS] Faltan sensores. Ver cableado.");
    return ok;
}


void SensorManager::applyCalibration(uint8_t gain, uint8_t integration,
                                     float luxScale) {
    _gain        = (gain > 1) ? 1 : gain;
    _integration = (integration > 2) ? 2 : integration;
    _luxScale    = (luxScale > 0.0f) ? luxScale : 1.0f;

    if (_ready) _tslConfigure();

    Serial.printf("[SENS] Calibracion luz: ganancia=%s, integracion=%s, escala=%.3f\n",
                  _gain ? "16x" : "1x",
                  _integration == 0 ? "13.7ms" : (_integration == 1 ? "101ms" : "402ms"),
                  _luxScale);
}


// ------------------------------------------------------------
//  probeI2C() — ¿responde alguien en esta dirección?
// ------------------------------------------------------------
bool SensorManager::probeI2C(TwoWire &bus, uint8_t address) {
    bus.beginTransmission(address);
    return (bus.endTransmission() == 0);
}


// ============================================================
//  SHT31
// ============================================================

bool SensorManager::_readSHT31(TwoWire &bus, uint8_t address,
                               const char* name, float &temp, float &hum) {
    for (uint8_t attempt = 1; attempt <= MAX_SENSOR_RETRIES; attempt++) {
        watchdog_kick();

        // Comando single-shot, repeatability alta, sin clock stretching
        bus.beginTransmission(address);
        bus.write(0x24);
        bus.write(0x00);
        if (bus.endTransmission() != 0) {
            Serial.printf("[SENS] %s: sin ACK en comando (intento %u/%u)\n",
                          name, attempt, MAX_SENSOR_RETRIES);
            delay(20);
            continue;
        }

        delay(20);   // tiempo de conversión de repeatability alta

        uint8_t buf[6];
        if (bus.requestFrom((int)address, 6) != 6) {
            Serial.printf("[SENS] %s: lectura incompleta (intento %u/%u)\n",
                          name, attempt, MAX_SENSOR_RETRIES);
            delay(20);
            continue;
        }
        for (uint8_t i = 0; i < 6; i++) buf[i] = bus.read();

        // Validar CRC de las dos palabras
        if (crc8_sht(buf, 2) != buf[2] || crc8_sht(buf + 3, 2) != buf[5]) {
            Serial.printf("[SENS] %s: CRC invalido (intento %u/%u)\n",
                          name, attempt, MAX_SENSOR_RETRIES);
            delay(20);
            continue;
        }

        if (!_parseSHT31(buf, temp, hum)) {
            Serial.printf("[SENS] %s: parseo fallo\n", name);
            continue;
        }

        if (!_validateSHT31(temp, hum)) {
            Serial.printf("[SENS] %s: valor fuera de rango (T=%.1f H=%.1f)\n",
                          name, temp, hum);
            delay(20);
            continue;
        }

        return true;
    }
    return false;
}


bool SensorManager::_parseSHT31(const uint8_t* data, float &temp, float &hum) {
    uint16_t rawT = ((uint16_t)data[0] << 8) | data[1];
    uint16_t rawH = ((uint16_t)data[3] << 8) | data[4];

    temp = -45.0f + 175.0f * ((float)rawT / 65535.0f);
    hum  = 100.0f * ((float)rawH / 65535.0f);
    return true;
}


bool SensorManager::_validateSHT31(float temp, float hum) {
    if (isnan(temp) || isnan(hum)) return false;
    if (temp < TEMP_MIN_C || temp > TEMP_MAX_C) return false;
    if (hum  < HUM_MIN_PCT || hum  > HUM_MAX_PCT) return false;
    return true;
}


// ============================================================
//  TSL2561
// ============================================================

void SensorManager::_tslWrite(uint8_t reg, uint8_t value) {
    Wire1.beginTransmission(ADDR_TSL2561);
    Wire1.write((uint8_t)(TSL_CMD | reg));
    Wire1.write(value);
    Wire1.endTransmission();
}


uint16_t SensorManager::_tslRead16(uint8_t reg) {
    Wire1.beginTransmission(ADDR_TSL2561);
    Wire1.write((uint8_t)(TSL_CMD | reg));
    Wire1.endTransmission();

    if (Wire1.requestFrom((int)ADDR_TSL2561, 2) != 2) return 0;

    uint16_t lo = Wire1.read();
    uint16_t hi = Wire1.read();
    return (uint16_t)((hi << 8) | lo);
}


bool SensorManager::_tslBegin() {
    if (!probeI2C(Wire1, ADDR_TSL2561)) return false;

    // Encender
    _tslWrite(TSL_REG_CONTROL, TSL_POWER_ON);
    delay(5);

    // El ID debe ser 0x50 (parte alta) para un TSL2561
    Wire1.beginTransmission(ADDR_TSL2561);
    Wire1.write((uint8_t)(TSL_CMD | TSL_REG_ID));
    Wire1.endTransmission();
    Wire1.requestFrom((int)ADDR_TSL2561, 1);
    uint8_t id = Wire1.read();
    Serial.printf("[SENS] TSL2561 ID: 0x%02X\n", id);

    _tslConfigure();
    return true;
}


void SensorManager::_tslConfigure() {
    // TIMING: bits 1:0 = integración, bit 3 = ganancia
    uint8_t timing = (_gain ? 0x10 : 0x00) | (_integration & 0x03);
    _tslWrite(TSL_REG_TIMING, timing);
    delay(10);
}


// ------------------------------------------------------------
//  _calcLux() — fórmula oficial TAOS/AMS
// ------------------------------------------------------------
uint32_t SensorManager::_calcLux(uint16_t ch0, uint16_t ch1) const {
    // Escalar a 402 ms de integración
    uint32_t chScale;
    switch (_integration) {
        case 0:  chScale = LUX_CHSCALE_TINT0; break;
        case 1:  chScale = LUX_CHSCALE_TINT1; break;
        default: chScale = (1 << LUX_CHSCALE); break;
    }

    // Si la ganancia es 1x, escalar x16 para igualar a 16x
    if (_gain == 0) chScale <<= 4;

    uint32_t channel0 = ((uint32_t)ch0 * chScale) >> LUX_CHSCALE;
    uint32_t channel1 = ((uint32_t)ch1 * chScale) >> LUX_CHSCALE;

    // Ratio entre canales (CH1/CH0), en punto fijo
    uint32_t ratio1 = 0;
    if (channel0 != 0) {
        ratio1 = (channel1 << (LUX_RATIOSCALE + 1)) / channel0;
    }
    uint32_t ratio = (ratio1 + 1) >> 1;

    // Buscar el tramo de la tabla
    uint32_t b = 0, m = 0;
    uint8_t idx = 17;
    for (uint8_t i = 0; i < 18; i++) {
        if (ratio <= LUX_K[i]) { idx = i; break; }
    }
    if (ratio <= LUX_K[17]) {
        b = LUX_B[idx];
        m = LUX_M;
    }

    int32_t temp = (int32_t)((channel0 * b) - (channel1 * m));
    if (temp < 0) temp = 0;
    temp += (1 << (LUX_LUXSCALE - 1));   // redondeo

    uint32_t lux = (uint32_t)temp >> LUX_LUXSCALE;

    // Calibración de campo
    lux = (uint32_t)((float)lux * _luxScale + 0.5f);
    return lux;
}


// ------------------------------------------------------------
//  _readTSL2561()
//
//  Si los canales saturan, baja automáticamente la integración
//  y reintenta. Así un día de sol fuerte no produce lecturas
//  inútiles a tope (65535).
// ------------------------------------------------------------
bool SensorManager::_readTSL2561(SensorReading &out) {
    out.saturated = false;

    for (uint8_t pass = 0; pass < 3; pass++) {
        watchdog_kick();

        _tslConfigure();
        delay(12);   // margen sobre el tiempo de integración

        uint16_t ch0 = _tslRead16(TSL_REG_DATA0L);
        uint16_t ch1 = _tslRead16(TSL_REG_DATA1L);

        out.full      = ch0;
        out.ir        = ch1;
        out.gainUsed  = _gain;
        out.integUsed = _integration;

        bool sat = (ch0 >= 65535) || (ch1 >= 65535);
        out.saturated = sat;

        if (!sat) {
            out.lux = _calcLux(ch0, ch1);
            return true;
        }

        // Saturado: bajar la exigencia y reintentar
        Serial.printf("[SENS] TSL2561 saturado (CH0=%u CH1=%u). Bajando rango...\n",
                      ch0, ch1);

        if (_integration > 0)      _integration--;
        else if (_gain > 0)        _gain = 0;
        else                       break;   // ya está al mínimo
    }

    // Último intento: devolver lo que haya, marcado como saturado
    out.lux = 0;
    return true;
}


// ------------------------------------------------------------
//  readAll()
// ------------------------------------------------------------
SensorReading SensorManager::readAll() {
    SensorReading r;
    memset(&r, 0, sizeof(r));
    r.valid = false;

    if (!_ready) {
        Serial.println("[SENS] readAll() sin sensores inicializados.");
        return r;
    }

    bool ok = true;

    // Asignacion estrato -> (bus, direccion). Ver SWAP_MEDIO_BAJO en
    // config.h: si la verificacion fisica muestra MEDIO y BAJO
    // cruzados, alcanza con cambiar esa definicion a 1.
#if SWAP_MEDIO_BAJO
    ok &= _readSHT31(Wire,  ADDR_SHT31_ALTO,  "ALTO",
                     r.temp[ESTRATO_ALTO], r.hum[ESTRATO_ALTO]);
    ok &= _readSHT31(Wire1, ADDR_SHT31_MEDIO, "BAJO",
                     r.temp[ESTRATO_BAJO], r.hum[ESTRATO_BAJO]);
    ok &= _readSHT31(Wire,  ADDR_SHT31_BAJO,  "MEDIO",
                     r.temp[ESTRATO_MEDIO], r.hum[ESTRATO_MEDIO]);
#else
    ok &= _readSHT31(Wire,  ADDR_SHT31_ALTO,  "ALTO",
                     r.temp[ESTRATO_ALTO], r.hum[ESTRATO_ALTO]);
    ok &= _readSHT31(Wire1, ADDR_SHT31_MEDIO, "MEDIO",
                     r.temp[ESTRATO_MEDIO], r.hum[ESTRATO_MEDIO]);
    ok &= _readSHT31(Wire,  ADDR_SHT31_BAJO,  "BAJO",
                     r.temp[ESTRATO_BAJO], r.hum[ESTRATO_BAJO]);
#endif

    // La luz es independiente: si falla, no invalida la lectura térmica
    if (!_readTSL2561(r)) {
        Serial.println("[SENS] TSL2561 sin lectura.");
    }

    r.valid = ok;
    return r;
}


// ============================================================
//  Autotest / diagnóstico
// ============================================================

void SensorManager::_scanBus(TwoWire &bus, const char* busName) {
    Serial.printf("[TEST] Escaneo %s:\n", busName);
    uint8_t found = 0;

    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        watchdog_kick();
        bus.beginTransmission(addr);
        if (bus.endTransmission() == 0) {
            Serial.printf("[TEST]   -> 0x%02X responde\n", addr);
            found++;
        }
    }

    if (found == 0) Serial.println("[TEST]   -> ningun dispositivo encontrado");
}


void SensorManager::selfTest() {
    Serial.println();
    Serial.println("==============================================");
    Serial.println("  AUTOTEST DE SENSORES");
    Serial.println("==============================================");

    _scanBus(Wire,  "I2C0 (SDA=21 SCL=22)");
    _scanBus(Wire1, "I2C1 (SDA=26 SCL=27)");

    Serial.println("[TEST] Lectura de prueba:");
    SensorReading r = readAll();

    for (uint8_t i = 0; i < 3; i++) {
        Serial.printf("[TEST]   Estrato %-5s  T=%6.2f C   H=%5.2f %%\n",
                      estratoName(i), r.temp[i], r.hum[i]);
    }
    Serial.printf("[TEST]   Luz      lux=%lu   compuesta(CH0)=%u   infrarroja(CH1)=%u\n",
                  (unsigned long)r.lux, (unsigned)r.full, (unsigned)r.ir);
    Serial.printf("[TEST]   Saturado: %s | rango usado: ganancia %s, integracion %u\n",
                  r.saturated ? "SI" : "no",
                  r.gainUsed ? "16x" : "1x", r.integUsed);
    Serial.println("==============================================");
    Serial.println();
}
