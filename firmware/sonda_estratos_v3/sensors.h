#pragma once

#include <Arduino.h>
#include <Wire.h>
#include "config.h"

// ============================================================
//  SENSORS.H — Sensores de los tres estratos + luz
//
//  Comunicación I2C directa, sin librerías de terceros:
//  menos dependencias, más control sobre reintentos y validación.
//
//  Bus I2C0 (GPIO 21/22):
//      SHT31 Alto  @ 0x44
//      SHT31 Bajo  @ 0x45
//  Bus I2C1 (GPIO 26/27):
//      SHT31 Medio @ 0x44
//      TSL2561     @ 0x39
//
//  TSL2561 — las tres medidas pedidas:
//      · lux         : luminosidad calculada (CH0, CH1 + tabla)
//      · full        : canal compuesto / broadband (CH0)  -> visible + IR
//      · ir          : canal infrarrojo (CH1)
// ============================================================


// Índices de los estratos
enum EstratoIdx {
    ESTRATO_ALTO = 0,
    ESTRATO_MEDIO = 1,
    ESTRATO_BAJO = 2
};


struct SensorReading {
    // Temperatura (°C) y humedad relativa (%) por estrato
    float    temp[3];
    float    hum[3];

    // Luz — tres medidas
    uint32_t lux;          // luminosidad calculada
    uint16_t full;         // CH0: compuesta (visible + infrarrojo)
    uint16_t ir;           // CH1: infrarrojo

    // Estado de la medición de luz
    bool     saturated;    // algún canal a tope (65535)
    uint8_t  gainUsed;     // ganancia efectivamente usada
    uint8_t  integUsed;    // tiempo de integración efectivamente usado

    // Validez global de la lectura
    bool     valid;

    // Cuántos reintentos hizo falta por sensor
    uint8_t  retriesUsed;
};


class SensorManager {
public:
    SensorManager();

    // Inicializa los dos buses y verifica que los cuatro sensores
    // respondan. Retorna true si todo quedó listo.
    bool begin();

    // Aplica la calibración guardada en Settings (ganancia,
    // tiempo de integración y factor de lux).
    void applyCalibration(uint8_t gain, uint8_t integration, float luxScale);

    // Toma la lectura completa de los 4 sensores.
    SensorReading readAll();

    // Comprobación puntual de un sensor por dirección (para autotest)
    bool probeI2C(TwoWire &bus, uint8_t address);

    // Autotest completo: escanea ambos buses e informa por serie.
    // No rompe el estado normal: sirve para verificar una unidad.
    void selfTest();

    bool isReady() const { return _ready; }

    // Nombres legibles para el reporte
    static const char* estratoName(uint8_t idx);

private:
    bool _ready;
    uint8_t _gain;        // 0 = 1x, 1 = 16x
    uint8_t _integration; // 0 = 13.7ms, 1 = 101ms, 2 = 402ms
    float   _luxScale;

    // ---- SHT31 ----
    bool _readSHT31(TwoWire &bus, uint8_t address, const char* name,
                    float &temp, float &hum);
    bool _parseSHT31(const uint8_t* data, float &temp, float &hum);
    bool _validateSHT31(float temp, float hum);

    // ---- TSL2561 ----
    bool     _tslBegin();
    void     _tslWrite(uint8_t reg, uint8_t value);
    uint16_t _tslRead16(uint8_t reg);
    void     _tslConfigure();
    uint32_t _calcLux(uint16_t ch0, uint16_t ch1) const;
    bool     _readTSL2561(SensorReading &out);

    // Escanea un bus I2C y lista las direcciones encontradas
    void _scanBus(TwoWire &bus, const char* busName);
};
