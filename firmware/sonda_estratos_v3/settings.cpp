#include "settings.h"
#include "config.h"
#include <Preferences.h>
#include <esp_system.h>


// ============================================================
//  SETTINGS.CPP — Implementación de NVS
// ============================================================

const char* SettingsStore::NS_CFG = "cfg";
const char* SettingsStore::NS_CNT = "cnt";

// Claves del namespace "cfg"
static const char* K_SSID   = "ssid";
static const char* K_PASS   = "pass";
static const char* K_DEVID  = "devid";
static const char* K_URL    = "url";
static const char* K_KEY    = "key";
static const char* K_INTV   = "intv";
static const char* K_GAIN   = "gain";
static const char* K_INTEG  = "integ";
static const char* K_LUXSC  = "luxsc";
static const char* K_DISP   = "disp";

// Claves del namespace "cnt"
static const char* K_BOOT   = "boot";
static const char* K_PON    = "pon";
static const char* K_BROWN  = "brown";
static const char* K_SWRST  = "swrst";
static const char* K_PANIC  = "panic";
static const char* K_WDT    = "wdt";
static const char* K_UNK    = "unk";
static const char* K_UPOK   = "upok";
static const char* K_UPFAIL = "upfail";
static const char* K_RDOK   = "rdok";
static const char* K_RDFAIL = "rdfail";
static const char* K_NOWIFI = "nowifi";


// ------------------------------------------------------------
//  setDefaults() — valores de fábrica
// ------------------------------------------------------------
void SettingsStore::setDefaults(Settings &s) {
    s.wifiSsid        = DEFAULT_WIFI_SSID;
    s.wifiPass        = DEFAULT_WIFI_PASS;
    s.deviceId        = DEFAULT_DEVICE_ID;
    s.apiUrl          = DEFAULT_API_URL;
    s.apiKey          = DEFAULT_API_KEY;
    s.intervalS       = DEFAULT_INTERVAL_S;
    s.tslGain         = 1;   // 16x — buen punto de partida para luz de interior/día
    s.tslIntegration  = 1;   // 101 ms
    s.luxScale        = 1.0f;
    s.displayEnabled  = true;
}


// ------------------------------------------------------------
//  load() — carga configuración desde NVS
//  Si falta algo, completa con los defaults.
// ------------------------------------------------------------
bool SettingsStore::load(Settings &out) {
    setDefaults(out);

    Preferences p;
    // Se abre en modo escritura a proposito: si el namespace todavia
    // no existe (unidad nueva), abrirlo solo-lectura falla. Esto lo
    // crea sin escribir ningun dato.
    if (!p.begin(NS_CFG, false)) {
        Serial.println("[CFG] NVS no disponible.");
        return false;
    }

    out.wifiSsid       = p.getString(K_SSID,  out.wifiSsid);
    out.wifiPass       = p.getString(K_PASS,  out.wifiPass);
    out.deviceId       = p.getString(K_DEVID, out.deviceId);
    out.apiUrl         = p.getString(K_URL,   out.apiUrl);
    out.apiKey         = p.getString(K_KEY,   out.apiKey);
    out.intervalS      = p.getUInt(K_INTV,    out.intervalS);
    out.tslGain        = p.getUChar(K_GAIN,   out.tslGain);
    out.tslIntegration = p.getUChar(K_INTEG,  out.tslIntegration);
    out.luxScale       = p.getFloat(K_LUXSC,  out.luxScale);
    out.displayEnabled = p.getBool(K_DISP,    out.displayEnabled);
    p.end();

    // Sanidad: valores fuera de rango se corrigen en silencio
    if (out.intervalS < 10)       out.intervalS = 10;
    if (out.intervalS > 86400)    out.intervalS = 86400;
    if (out.tslGain > 1)          out.tslGain = 1;
    if (out.tslIntegration > 2)   out.tslIntegration = 2;
    if (out.luxScale <= 0.0f ||
        out.luxScale  > 1000.0f)  out.luxScale = 1.0f;
    if (out.deviceId.length() == 0) out.deviceId = DEFAULT_DEVICE_ID;

    return true;
}


// ------------------------------------------------------------
//  save() — persiste la configuración
// ------------------------------------------------------------
bool SettingsStore::save(const Settings &s) {
    Preferences p;
    if (!p.begin(NS_CFG, false)) {
        Serial.println("[CFG] NVS no disponible para escritura.");
        return false;
    }

    p.putString(K_SSID,  s.wifiSsid);
    p.putString(K_PASS,  s.wifiPass);
    p.putString(K_DEVID, s.deviceId);
    p.putString(K_URL,   s.apiUrl);
    p.putString(K_KEY,   s.apiKey);
    p.putUInt(K_INTV,    s.intervalS);
    p.putUChar(K_GAIN,   s.tslGain);
    p.putUChar(K_INTEG,  s.tslIntegration);
    p.putFloat(K_LUXSC,  s.luxScale);
    p.putBool(K_DISP,    s.displayEnabled);
    p.end();

    Serial.println("[CFG] Configuracion guardada en NVS.");
    return true;
}


bool SettingsStore::isConfigured(const Settings &s) const {
    return s.wifiSsid.length() > 0;
}


// ------------------------------------------------------------
//  Contadores
// ------------------------------------------------------------
void SettingsStore::loadCounters(Counters &c) {
    memset(&c, 0, sizeof(c));

    Preferences p;
    if (!p.begin(NS_CNT, false)) return;

    c.bootTotal    = p.getUInt(K_BOOT,   0);
    c.powerOn      = p.getUInt(K_PON,    0);
    c.brownout     = p.getUInt(K_BROWN,  0);
    c.swReset      = p.getUInt(K_SWRST,  0);
    c.crashPanic   = p.getUInt(K_PANIC,  0);
    c.wdtReset     = p.getUInt(K_WDT,    0);
    c.unknownReset = p.getUInt(K_UNK,    0);
    c.uploadOk     = p.getUInt(K_UPOK,   0);
    c.uploadFail   = p.getUInt(K_UPFAIL, 0);
    c.readOk       = p.getUInt(K_RDOK,   0);
    c.readFail     = p.getUInt(K_RDFAIL, 0);
    c.noWifiBoots  = p.getUInt(K_NOWIFI, 0);
    p.end();
}


void SettingsStore::saveCounters(const Counters &c) {
    Preferences p;
    if (!p.begin(NS_CNT, false)) return;

    p.putUInt(K_BOOT,   c.bootTotal);
    p.putUInt(K_PON,    c.powerOn);
    p.putUInt(K_BROWN,  c.brownout);
    p.putUInt(K_SWRST,  c.swReset);
    p.putUInt(K_PANIC,  c.crashPanic);
    p.putUInt(K_WDT,    c.wdtReset);
    p.putUInt(K_UNK,    c.unknownReset);
    p.putUInt(K_UPOK,   c.uploadOk);
    p.putUInt(K_UPFAIL, c.uploadFail);
    p.putUInt(K_RDOK,   c.readOk);
    p.putUInt(K_RDFAIL, c.readFail);
    p.putUInt(K_NOWIFI, c.noWifiBoots);
    p.end();
}


// ------------------------------------------------------------
//  recordBoot() — clasifica este arranque
//
//  Es la función que responde la pregunta del usuario:
//  "¿cuántas veces se cortó la luz?"  ->  counters.powerOn
//  "¿cuántas veces se colgó?"         ->  crashPanic + wdtReset
// ------------------------------------------------------------
void SettingsStore::recordBoot(uint8_t reason, Counters &c) {
    loadCounters(c);
    c.bootTotal++;

    switch (reason) {
        case ESP_RST_POWERON:   c.powerOn++;      break;
        case ESP_RST_BROWNOUT:  c.brownout++;     break;
        case ESP_RST_SW:        c.swReset++;      break;
        case ESP_RST_PANIC:     c.crashPanic++;   break;
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:       c.wdtReset++;     break;
        default:                c.unknownReset++; break;
    }

    saveCounters(c);
}


// ------------------------------------------------------------
//  factoryReset()
// ------------------------------------------------------------
void SettingsStore::factoryReset() {
    Preferences p;
    if (p.begin(NS_CFG, false)) { p.clear(); p.end(); }
    if (p.begin(NS_CNT, false)) { p.clear(); p.end(); }
    Serial.println("[CFG] Restaurado a valores de fabrica.");
}
