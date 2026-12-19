#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Preferences.h>
#include <Wire.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_NeoPixel.h>
#include <PubSubClient.h>
#include <esp_task_wdt.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <stdarg.h>
#include <HTTPClient.h>

#include "config.h"
#include "pid.h"
#include "safety.h"
#include "webui.h"

// ===========================================================================
// Stan i konfiguracja
// ===========================================================================
struct Settings {
    String   wifiSsid;
    String   wifiPass;
    bool     useStaticIp = NET_STATIC_DEFAULT;
    String   ip   = NET_IP_DEFAULT;
    String   gw   = NET_GW_DEFAULT;
    String   mask = NET_MASK_DEFAULT;
    String   mqttHost;
    uint16_t mqttPort = MQTT_PORT_DEFAULT;
    String   mqttUser;
    String   mqttPass;
    String   mqttTopic = MQTT_TOPIC_DEFAULT;
    float    setpoint  = TEMP_DEFAULT;
    uint8_t  fanPwm    = FAN_PWM_DEFAULT;
    bool     fanAuto   = true;
    String   moonHost  = MOON_HOST_DEFAULT;
    uint16_t moonPort  = MOON_PORT_DEFAULT;
    bool     moonAuto  = false;
    float    moonTemp  = MOON_AUTO_TEMP;
};

static Settings cfg;

static WebServer server(80);
static OneWire oneWire(PIN_ONEWIRE);        // magistrala 1 - wylot nagrzewnicy
static DallasTemperature ds(&oneWire);
static OneWire oneWireCh(PIN_DS_CH);        // magistrala 2 - czujnik wewnetrzny
static DallasTemperature dsCh(&oneWireCh);
static Adafruit_NeoPixel leds(LED_COUNT, PIN_LED, NEO_GRB + NEO_KHZ800);
static PidController pid;
static SafetyMonitor safety;
static WiFiClient mqttWifi;
static PubSubClient mqtt(mqttWifi);

static float tempMcp = NAN, tempDs = NAN, tempCtrl = NAN;
static bool  mcpOk = false, dsOk = false;
static bool  heatEnabled = false;
static float powerPct = 0.0f;
static float manualPwrPct = -1.0f;   // >=0: stala moc reczna (tryb testowy), <0: PID
static float slewPwr = 0.0f;         // moc po ograniczeniu narastania (POWER_SLEW_PCT_PER_S)
static uint8_t fanDuty = 0;
static bool  alarmTripped = false;
static uint8_t mcpAddr = 0;
static bool  apMode = false;
static bool  otaStarted = false;
static bool  rebootPending = false;
static uint32_t rebootAt = 0;

static uint32_t lastCtrlMs = 0;
static uint32_t lastHeatMs = 0;
static uint32_t lastLedMs = 0;
static uint32_t lastMqttTry = 0;
static uint32_t lastMqttPub = 0;
static uint32_t lastWifiTry = 0;
static uint32_t wifiDownSince = 0;
static uint32_t nextDsMs = 0;
static uint32_t winStart = 0;
static uint32_t freqHeater = 0, freqFan = 0;
static float    maxSeen = NAN;      // najwyzsza zanotowana temperatura
static float    limitTemp = NAN;    // wykryty limit grzalki (plateau przy 100 %)
static float    slopeRef = NAN;
static uint32_t slopeMs = 0;
static bool     unreachableLogged = false;

// ===========================================================================
// Profil pracy: nastawa, limit mocy, dmuchawa, wybieg, limit czasu, safety
// ===========================================================================
struct ProfileDef {
    char     name[10];
    float    temp;
    uint8_t  maxDuty;      // limit mocy grzalki [%]
    uint8_t  fanMin;       // minimalne PWM dmuchawy przy grzaniu
    uint8_t  fanMax;       // PWM dmuchawy dla profilu
    uint16_t cooldownSec;  // wybieg chlodzacy po wylaczeniu
    uint16_t maxHeatMin;   // 0 = bez limitu czasu nagrzewania
    float    safetyLimit;  // prog przegrzania [C]
    bool     heat;         // czy profil grzeje
};

static ProfileDef prof = {"RECZNY", 50.0f, 100, 100, 255, 90, 0, 60.0f, true};
static uint32_t   heatStartMs = 0;

// INA226 (grzalka, 0x40) + INA219 (dmuchawa, 0x41)
static bool  inaOk = false;      // INA226
static bool  inaFanOk = false;   // INA219
static float heaterW = 0.0f;
static float heaterA = 0.0f;
static float fanA = 0.0f;
static float fanV = 0.0f;
static float supplyV = 0.0f;

// DS18B20: do 3 czujnikow na jednej magistrali (komora + wylot nagrzewnicy)
static DeviceAddress dsAddr[3];
static uint8_t dsCount = 0;
static float   tempOut = NAN;
static bool    outOk = false;

// Moonraker (drukarka K2) - odczyt w tle, bez zmian w firmware drukarki
static volatile bool     moonOk = false;
static volatile uint32_t moonLastMs = 0;
static volatile float    moonNozzle = NAN;
static volatile float    moonBed = NAN;
static volatile float    moonProg = 0.0f;
static char              moonState[16] = "-";
static char              moonMat[12] = "";

static void mqttPublishState();
static int  scanCollect(String* out);
static void scanStart();
static void scanLogResult();
static bool scanLogPending = false;

// ===========================================================================
// Logi systemowe (ring buffer w RAM + lustro na Serial)
// ===========================================================================
enum : uint8_t { LOG_INFO = 0, LOG_WARN = 1, LOG_ERR = 2 };

struct LogEntry {
    uint32_t ms;
    uint8_t  sev;
    char     msg[76];
};

static const uint8_t LOG_MAX = 48;
static LogEntry logBuf[LOG_MAX];
static uint8_t  logHead = 0;
static uint8_t  logCount = 0;

static void logAdd(uint8_t sev, const char* fmt, ...) {
    LogEntry* e = &logBuf[logHead];
    e->ms = millis();
    e->sev = sev;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->msg, sizeof(e->msg), fmt, ap);
    va_end(ap);
    for (char* c = e->msg; *c; c++)
        if (*c == '"' || *c == '\\') *c = '\'';
    logHead = (logHead + 1) % LOG_MAX;
    if (logCount < LOG_MAX) logCount++;
    Serial.printf("[%c] %s\n", sev == LOG_INFO ? 'I' : (sev == LOG_WARN ? 'W' : 'E'), e->msg);
}

static const char* resetReasonText() {
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON:  return "power-on";
        case ESP_RST_SW:       return "software";
        case ESP_RST_PANIC:    return "panic";
        case ESP_RST_INT_WDT:  return "int-wdt";
        case ESP_RST_TASK_WDT: return "task-wdt";
        case ESP_RST_BROWNOUT: return "brownout";
        case ESP_RST_DEEPSLEEP:return "deepsleep";
        default:               return "inne";
    }
}

// ===========================================================================
// Moonraker (K2): GET /printer/objects/query z osobnego watku (nie blokuje PID)
// ===========================================================================
static String moonSection(const String& body, const char* name) {
    const String pat = String("\"") + name + "\"";
    int i = body.indexOf(pat);
    if (i < 0) return "";
    i = body.indexOf(':', i + pat.length());
    if (i < 0) return "";
    i = body.indexOf('{', i);
    if (i < 0) return "";
    const int e = body.indexOf('}', i);
    return e > i ? body.substring(i + 1, e) : "";
}

static float moonNum(const String& sec, const char* key) {
    int i = sec.indexOf(String("\"") + key + "\"");
    if (i < 0) return NAN;
    i = sec.indexOf(':', i);
    if (i < 0) return NAN;
    return sec.substring(i + 1).toFloat();
}

static String moonStr(const String& sec, const char* key) {
    int i = sec.indexOf(String("\"") + key + "\"");
    if (i < 0) return "";
    i = sec.indexOf(':', i);
    if (i < 0) return "";
    const int q1 = sec.indexOf('"', i);
    if (q1 < 0) return "";
    const int q2 = sec.indexOf('"', q1 + 1);
    return (q2 > q1) ? sec.substring(q1 + 1, q2) : "";
}

static void moonPoll() {
    if (WiFi.status() != WL_CONNECTED || cfg.moonHost.length() == 0) {
        moonOk = false;
        return;
    }
    HTTPClient http;
    http.setConnectTimeout(800);
    http.setTimeout(1200);
    const String url = "http://" + cfg.moonHost + ":" + String(cfg.moonPort) +
                       "/printer/objects/query?extruder&heater_bed&print_stats&virtual_sdcard&filament_rack";
    if (!http.begin(url)) { moonOk = false; return; }
    const int code = http.GET();
    if (code != 200) { moonOk = false; http.end(); return; }

    const String body = http.getString();
    http.end();

    const float t = moonNum(moonSection(body, "extruder"), "temperature");
    const float b = moonNum(moonSection(body, "heater_bed"), "temperature");
    if (!isnan(t)) moonNozzle = t;
    if (!isnan(b)) moonBed = b;

    const String st = moonStr(moonSection(body, "print_stats"), "state");
    if (st.length() && st.length() < sizeof(moonState))
        strncpy(moonState, st.c_str(), sizeof(moonState) - 1);

    const float pr = moonNum(moonSection(body, "virtual_sdcard"), "progress");
    if (!isnan(pr)) moonProg = pr * 100.0f;

    const String mt = moonStr(moonSection(body, "filament_rack"), "material_type");
    if (mt.length() && mt.length() < sizeof(moonMat))
        strncpy(moonMat, mt.c_str(), sizeof(moonMat) - 1);

    moonLastMs = millis();
    moonOk = true;
}

static const char* moonMatName(const char* code) {
    if (!code || !code[0]) return "-";
    if (!strcmp(code, "006001")) return "brak";     // domyslna wartosc - nic nie ustawione
    static const struct { const char* id; const char* n; } T[] = {
        {"00001", "PLA"}, {"00003", "PETG"}, {"00004", "ABS"}, {"00005", "TPU"},
        {"00006", "PLA-CF"}, {"00007", "ASA"}, {"00008", "PA"}, {"00009", "PA-CF"},
        {"00010", "BVOH"}, {"00011", "PVA"}, {"00012", "HIPS"}, {"00013", "PET-CF"},
        {"00014", "PETG-CF"}, {"00015", "PA6-CF"}, {"00016", "PAHT-CF"}, {"00017", "PPS"},
        {"00018", "PPS-CF"}, {"00019", "PP"}, {"00020", "PET"}, {"00021", "PC"},
        {"00023", "PA(support)"}, {"00024", "PLA(support)"}, {"00025", "PA12-CF"},
        {"00026", "TPU-64D"}, {"00022", "PA612-CF"}, {"00027", "PETG-GF"},
        {"00031", "PP-CF"}, {"00032", "PCTG"}, {"00033", "ASA-CF"}, {"00034", "PA6-GF"},
        {"00035", "PLA-LW"},
        {"01001", "Hyper PLA"}, {"02001", "Hyper PLA-CF"}, {"03001", "Hyper ABS"},
        {"04001", "CR-PLA"}, {"05001", "CR-Silk"}, {"06001", "CR-PETG"}, {"06002", "Hyper PETG"},
        {"07001", "CR-ABS"}, {"07002", "Hyper PC"}, {"08001", "Ender-PLA"},
        {"09001", "EN-PLA+"}, {"09002", "Ender FAST PLA"}, {"10001", "HP-TPU"},
        {"11001", "CR-Nylon"}, {"12002", "Hyper PPA-CF"}, {"12003", "Hyper PAHT-CF"},
        {"13001", "CR-PLA Carbon"}, {"14001", "CR-PLA Matte"}, {"15001", "CR-PLA Fluo"},
        {"16001", "CR-TPU"}, {"17001", "CR-Wood"}, {"18001", "HP Ultra PLA"},
        {"19001", "HP-ASA"}, {"01601", "Soleyin Ultra PLA"},
    };
    for (size_t i = 0; i < sizeof(T) / sizeof(T[0]); i++)
        if (!strcmp(code, T[i].id)) return T[i].n;
    return code;
}

static void moonTask(void*) {
    for (;;) {
        moonPoll();
        vTaskDelay(pdMS_TO_TICKS(4000));
    }
}

// ===========================================================================
// NVS
// ===========================================================================
static void settingsLoad() {
    Preferences p;
    p.begin("k2chamber", true);
    cfg.wifiSsid  = p.getString("wssid", WIFI_SSID_DEFAULT);
    cfg.wifiPass  = p.getString("wpass", WIFI_PASS_DEFAULT);
    cfg.useStaticIp = p.getBool("staticip", NET_STATIC_DEFAULT != 0);
    cfg.ip        = p.getString("ip", NET_IP_DEFAULT);
    cfg.gw        = p.getString("gw", NET_GW_DEFAULT);
    cfg.mask      = p.getString("mask", NET_MASK_DEFAULT);
    cfg.mqttHost  = p.getString("mhost", MQTT_HOST_DEFAULT);
    cfg.mqttPort  = (uint16_t)p.getUShort("mport", MQTT_PORT_DEFAULT);
    cfg.mqttUser  = p.getString("muser", "");
    cfg.mqttPass  = p.getString("mpass", "");
    cfg.mqttTopic = p.getString("mtopic", MQTT_TOPIC_DEFAULT);
    cfg.setpoint  = p.getFloat("set", TEMP_DEFAULT);
    cfg.fanPwm    = (uint8_t)p.getUChar("fan", FAN_PWM_DEFAULT);
    cfg.fanAuto   = p.getBool("fanauto", true);
    cfg.moonHost  = p.getString("rmhost", MOON_HOST_DEFAULT);
    cfg.moonPort  = (uint16_t)p.getUShort("rmport", MOON_PORT_DEFAULT);
    cfg.moonAuto  = p.getBool("rauto", false);
    cfg.moonTemp  = p.getFloat("rtemp", MOON_AUTO_TEMP);
    p.end();

    if (isnan(cfg.moonTemp) || cfg.moonTemp < TEMP_MIN || cfg.moonTemp > TEMP_MAX)
        cfg.moonTemp = MOON_AUTO_TEMP;
    if (isnan(cfg.setpoint) || cfg.setpoint < TEMP_MIN || cfg.setpoint > TEMP_MAX)
        cfg.setpoint = TEMP_DEFAULT;
    if (cfg.mqttTopic.length() == 0) cfg.mqttTopic = MQTT_TOPIC_DEFAULT;
}

static void settingsSave() {
    Preferences p;
    p.begin("k2chamber", false);
    p.putFloat("set", cfg.setpoint);
    p.putUChar("fan", cfg.fanPwm);
    p.putBool("fanauto", cfg.fanAuto);
    p.putString("wssid", cfg.wifiSsid);
    p.putString("wpass", cfg.wifiPass);
    p.putBool("staticip", cfg.useStaticIp);
    p.putString("ip", cfg.ip);
    p.putString("gw", cfg.gw);
    p.putString("mask", cfg.mask);
    p.putString("mhost", cfg.mqttHost);
    p.putUShort("mport", cfg.mqttPort);
    p.putString("muser", cfg.mqttUser);
    p.putString("mpass", cfg.mqttPass);
    p.putString("mtopic", cfg.mqttTopic);
    p.putString("rmhost", cfg.moonHost);
    p.putUShort("rmport", cfg.moonPort);
    p.putBool("rauto", cfg.moonAuto);
    p.putFloat("rtemp", cfg.moonTemp);
    p.end();
}

// ===========================================================================
// KAmodTEM / MCP9801 (I2C)
// ===========================================================================
static void mcpSetup() {
    for (uint8_t a = 0x48; a <= 0x4F; a++) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) {
            mcpAddr = a;
            break;
        }
    }
    if (!mcpAddr) return;

    // 12 bit (0.0625 C), comparator mode, ALERT active-low.
    Wire.beginTransmission(mcpAddr);
    Wire.write((uint8_t)0x01);
    Wire.write((uint8_t)0x60);
    Wire.endTransmission();

    // Tset=60 C, Thyst=55 C (9 bit, LSB 0.5 C, wartosc w bitach 15..7)
    const uint16_t tset  = (uint16_t)((int16_t)(SAFETY_MAX_TEMP * 2.0f) << 7);
    const uint16_t thyst = (uint16_t)((int16_t)((SAFETY_MAX_TEMP - 5.0f) * 2.0f) << 7);
    Wire.beginTransmission(mcpAddr);
    Wire.write((uint8_t)0x02);
    Wire.write((uint8_t)(tset >> 8));
    Wire.write((uint8_t)(tset & 0xFF));
    Wire.endTransmission();
    Wire.beginTransmission(mcpAddr);
    Wire.write((uint8_t)0x03);
    Wire.write((uint8_t)(thyst >> 8));
    Wire.write((uint8_t)(thyst & 0xFF));
    Wire.endTransmission();
}

static bool mcpRead(float* out) {
    if (!mcpAddr) return false;
    Wire.beginTransmission(mcpAddr);
    Wire.write((uint8_t)0x00);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(mcpAddr, (uint8_t)2) != 2) return false;
    int16_t raw = (int16_t)((Wire.read() << 8) | Wire.read());
    *out = (raw >> 4) * 0.0625f;
    return true;
}

// ===========================================================================
// Wyjscia: grzalka (okno 2 s) i dmuchawa
// ===========================================================================
static void applyHeater(uint32_t now) {
    if (now - winStart >= HEATER_WINDOW_MS)
        winStart = now - ((now - winStart) % HEATER_WINDOW_MS);

    const uint32_t onMs = (uint32_t)(powerPct * (HEATER_WINDOW_MS / 100.0f));
    const bool on = !alarmTripped && heatEnabled && powerPct > 0.5f && (now - winStart) < onMs;
    ledcWrite(CH_HEATER, on ? HEATER_DUTY_MAX : 0);
    static bool prevHeat = false;
    if (on != prevHeat) {
        prevHeat = on;
        logAdd(LOG_INFO, "Grzalka %s (set %.0f C, moc %.0f%%)",
               on ? "ON" : "OFF", cfg.setpoint, powerPct);
    }
    if (on) lastHeatMs = now;
}

// PWM dmuchawy zalezny od temperatury komory grzalki: 30 C -> fanMin, 55 C -> fanMax
static uint8_t fanCurve(uint32_t now) {
    const uint8_t fmin = FAN_START_PWM;          // min. PWM przy ktorym dmuchawa sie kreci
    uint8_t fmax = (prof.fanMax >= fmin) ? prof.fanMax : 255;
    if (fmax < fmin) fmax = fmin;
    float k = 0.0f;
    if (!isnan(tempDs)) k = (tempDs - FAN_RAMP_T0) / (FAN_RAMP_T1 - FAN_RAMP_T0);
    if (k < 0.0f) k = 0.0f;
    if (k > 1.0f) k = 1.0f;
    return (uint8_t)(fmin + (fmax - fmin) * k + 0.5f);
}

static void applyFan(uint32_t now) {
    // Nawiew startuje razem z wlaczeniem grzalki (pre-run), nie dopiero z moca.
    const bool heatRequested = !alarmTripped && heatEnabled;
    if (heatRequested) lastHeatMs = now;

    const uint8_t fmin = prof.fanMin ? prof.fanMin : FAN_MIN_RUNNING;
    const uint8_t fmax = prof.fanMax > fmin ? prof.fanMax : (cfg.fanPwm > fmin ? cfg.fanPwm : fmin);

    if (alarmTripped) {
        fanDuty = 255;
    } else if (heatRequested) {
        // Grzanie: minimum na starcie, stopniowo wiecej wiatru w miare nagrzewania grzalki
        fanDuty = fanCurve(now);
    } else if (lastHeatMs != 0 && now - lastHeatMs < prof.cooldownSec * 1000UL) {
        fanDuty = 255;                      // wybieg chlodzacy (ten fan kreci sie dopiero od ~240/255)
    } else if (!cfg.fanAuto) {
        fanDuty = cfg.fanPwm;
    } else {
        fanDuty = 0;
    }
    ledcWrite(CH_FAN, fanDuty);
}

// ===========================================================================
// INA226 (0x40): grzalka + napiecie zasilacza (bocznik R002 = 2 mOhm)
// INA219 (0x41): dmuchawa (wbudowany bocznik 0.1 Ohm)
// ===========================================================================
static bool i2cPresent(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

static bool inaWriteReg(uint8_t addr, uint8_t reg, uint16_t val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write((uint8_t)(val >> 8));
    Wire.write((uint8_t)(val & 0xFF));
    return Wire.endTransmission() == 0;
}

static bool inaReadReg(uint8_t addr, uint8_t reg, uint16_t* out) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(addr, (uint8_t)2) != 2) return false;
    *out = (uint16_t)((Wire.read() << 8) | Wire.read());
    return true;
}

static void inaSetup() {
    inaOk = false;
    inaFanOk = false;

    if (i2cPresent(INA226_ADDR)) {
        // AVG=64, VBUSCT=1.1 ms, VSHCT=1.1 ms, tryb ciagly shunt+bus -> 0x0927
        if (inaWriteReg(INA226_ADDR, 0x00, 0x0927)) {
            inaOk = true;
            logAdd(LOG_INFO, "INA226 wykryty (0x%02X), bocznik %.3f Ohm", INA226_ADDR, INA226_SHUNT);
        }
    } else {
        logAdd(LOG_WARN, "INA226 brak (0x%02X)", INA226_ADDR);
    }

    if (i2cPresent(INA219_ADDR)) {
        // 32 V, PGA +-320 mV, 12 bit, tryb ciagly shunt+bus -> 0x399F
        if (inaWriteReg(INA219_ADDR, 0x00, 0x399F)) {
            inaFanOk = true;
            logAdd(LOG_INFO, "INA219 wykryty (0x%02X) - dmuchawa", INA219_ADDR);
        }
    } else {
        logAdd(LOG_WARN, "INA219 brak (0x%02X)", INA219_ADDR);
    }
}

static void inaRead() {
    if (inaOk) {
        uint16_t rs = 0, rb = 0;
        if (inaReadReg(INA226_ADDR, 0x01, &rs) && inaReadReg(INA226_ADDR, 0x02, &rb)) {
            const float vShunt = (float)((int16_t)rs) * 2.5e-6f;      // LSB 2,5 uV
            const float a = vShunt / INA226_SHUNT;
            heaterA = 0.7f * heaterA + 0.3f * a;
            supplyV = (float)rb * 1.25e-3f;                           // LSB 1,25 mV
            heaterW = heaterA * (supplyV > 1.0f ? supplyV : 12.0f);
        }
    }
    if (inaFanOk) {
        uint16_t rs = 0, rb = 0;
        if (inaReadReg(INA219_ADDR, 0x01, &rs)) {
            const float vShunt = (float)((int16_t)rs) * 10e-6f;       // LSB 10 uV
            const float a = vShunt / INA219_SHUNT;
            fanA = 0.7f * fanA + 0.3f * a;
        }
        if (inaReadReg(INA219_ADDR, 0x02, &rb)) {
            fanV = (float)(rb >> 3) * 4e-3f;                          // LSB 4 mV
        }
    }
}

// ===========================================================================
// Pasek LED
// ===========================================================================
static void updateLeds(uint32_t now) {
    if (now - lastLedMs < 100) return;
    lastLedMs = now;

    uint32_t color = 0;
    uint8_t  count = 0;
    const bool blink = ((now / 500) & 1) != 0;

    if (alarmTripped) {
        color = leds.Color(255, 0, 0);
        count = blink ? LED_COUNT : 0;
    } else if (isnan(tempCtrl)) {
        color = leds.Color(255, 0, 0);
        count = blink ? LED_COUNT : 0;
    } else if (tempCtrl < 30.0f) {
        color = leds.Color(0, 60, 255);                      // czuwanie
        count = 1;
    } else if (tempCtrl < 40.0f) {
        color = leds.Color(0, 220, 60);                      // 30-39
        count = 1;
    } else if (tempCtrl < 48.0f) {
        color = leds.Color(0, 220, 60);                      // 40-47
        count = 2;
    } else if (tempCtrl < 56.0f) {
        color = leds.Color(0, 220, 60);                      // 48-55
        count = 3;
    } else if (tempCtrl < SAFETY_MAX_TEMP) {
        color = leds.Color(255, 110, 0);                     // 56-59
        count = 4;
    } else {
        color = leds.Color(255, 0, 0);
        count = blink ? LED_COUNT : 0;
    }

    for (uint8_t i = 0; i < LED_COUNT; i++)
        leds.setPixelColor(i, i < count ? color : 0);
    leds.show();
}

// ===========================================================================
// Petla regulacji
// ===========================================================================
static void controlTick() {
    const uint32_t now = millis();
    const float dt = (now - lastCtrlMs) / 1000.0f;
    if (dt < 0.25f) return;
    lastCtrlMs = now;

    // DS18B20: dwie osobne magistrale - GPIO10 czujnik wewnetrzny, GPIO6 wylot
    if (now >= nextDsMs) {
        const float c = dsCh.getTempCByIndex(0);
        bool ok = (c > -50.0f && c < 100.0f);
        static float lastDs = NAN;
        static uint32_t sameSince = 0;
        if (!isnan(lastDs) && fabsf(c - lastDs) < 0.01f) {
            if (sameSince == 0) sameSince = now;
            else if (heatEnabled && now - sameSince > SENSOR_STUCK_MS) {
                ok = false;
                logAdd(LOG_ERR, "DS18B20 komora grzalki: odczyt nie zmienia sie %.0f min",
                       (now - sameSince) / 60000.0f);
            }
        } else {
            sameSince = now;
        }
        lastDs = c;
        dsOk = ok;
        if (dsOk) tempDs = c;

        const float o = ds.getTempCByIndex(0);
        outOk = (o > -50.0f && o < 120.0f);
        if (outOk) tempOut = o;

        dsCh.requestTemperatures();
        ds.requestTemperatures();
        nextDsMs = now + 1200;
    }

    // KAmodTEM / MCP9801: licznik kolejnych bledow I2C
    static uint8_t i2cErrors = 0;
    float v = 0.0f;
    mcpOk = mcpRead(&v);
    if (mcpOk) {
        tempMcp = v;
        i2cErrors = 0;
    } else if (i2cErrors < 255) {
        i2cErrors++;
        if (i2cErrors == I2C_ERR_LIMIT)
            logAdd(LOG_ERR, "KAmodTEM: %u bledow I2C z rzedu", I2C_ERR_LIMIT);
        if (i2cErrors == I2C_ERR_LIMIT * 3) mcpSetup();   // proba reinicjalizacji
    }

    if (mcpOk)            tempCtrl = tempMcp;
    else if (dsOk)        tempCtrl = tempDs;
    else                  tempCtrl = NAN;

    const bool alertLow = (digitalRead(PIN_ALERT) == LOW);
    // Rozjazd MCP vs DS tylko w stanie ustalonym (grzalka OFF > 2 min) - podczas
    // grzania komora grzalki jest z natury cieplejsza od otoczenia.
    const bool steady = !heatEnabled && now > 600000UL &&
                        (lastHeatMs == 0 || now - lastHeatMs > 600000UL);
    safety.update(tempMcp, mcpOk, tempDs, dsOk, powerPct,
                  heatEnabled && powerPct > 1.0f && !alarmTripped, alertLow, fanDuty,
                  prof.safetyLimit, steady);
    alarmTripped = safety.tripped();

    // Limit czasu nagrzewania z profilu
    if (!alarmTripped && heatEnabled && prof.maxHeatMin && heatStartMs &&
        now - heatStartMs > prof.maxHeatMin * 60000UL &&
        !isnan(tempCtrl) && tempCtrl < cfg.setpoint - 2.0f) {
        safety.forceFault(FAULT_NO_RISE);
        alarmTripped = true;
        logAdd(LOG_ERR, "Przekroczono czas nagrzewania (%u min)", prof.maxHeatMin);
    }

    // Automatyka z drukarki (Moonraker) - opcjonalna (cfg.moonAuto)
    static bool autoHeat = false;
    if (cfg.moonAuto && moonOk && (millis() - moonLastMs) < 15000UL) {
        const bool printing = (strcmp((const char*)moonState, "printing") == 0);
        if (printing && !heatEnabled && !alarmTripped && !isnan(tempCtrl) && moonBed >= 90.0f) {
            cfg.setpoint = cfg.moonTemp;
            pid.reset();
            heatEnabled = true;
            heatStartMs = now;
            autoHeat = true;
            settingsSave();
            logAdd(LOG_INFO, "AUTO: druk (stol %.0f C) - grzalka ON, nastawa %.0f C",
                   moonBed, cfg.setpoint);
        } else if (!printing && autoHeat) {
            if (heatEnabled) { heatEnabled = false; pid.reset(); }
            autoHeat = false;
            logAdd(LOG_INFO, "AUTO: druk %s - grzalka OFF", (const char*)moonState);
        }
    }
    if (!heatEnabled) autoHeat = false;

    // Komora grzalki (GPIO10): limit temperatury i kontrola przeplywu
    static uint32_t flowMs = 0;
    if (!heatEnabled || powerPct < 80.0f || isnan(tempCtrl)) flowMs = 0;
    if (dsOk && !alarmTripped) {
        if (tempDs >= OUTLET_MAX_C) {
            safety.forceFault(FAULT_OUTLET);
            alarmTripped = true;
            logAdd(LOG_ERR, "Komora grzalki %.1f C - przekroczony limit", tempDs);
        } else if (heatEnabled && powerPct >= 80.0f) {
            if ((tempDs - tempCtrl) < OUTLET_FLOW_MIN_DT) {
                if (flowMs == 0) flowMs = now;
                else if (now - flowMs > OUTLET_FLOW_MS) {
                    safety.forceFault(FAULT_FAN);
                    alarmTripped = true;
                    logAdd(LOG_ERR, "Brak przeplywu powietrza: komora grzalki %.1f C, czujnik %.1f C",
                           tempDs, tempCtrl);
                }
            } else {
                flowMs = 0;
            }
        }
    }

    // Ograniczenie mocy przy rozgrzanej komorze grzalki (ochrona obudowy ASA)
    static bool derate = false;
    if (dsOk && tempDs > OUTLET_DERATE_C) {
        static uint32_t derateLog = 0;
        derate = true;
        if (now - derateLog > 60000UL) {
            derateLog = now;
            logAdd(LOG_WARN, "Komora grzalki %.1f C - moc grzalki ograniczona do 50%%", tempDs);
        }
    } else {
        derate = false;
    }

    if (inaOk || inaFanOk) {
        inaRead();

        if (!alarmTripped) {
            // Debounce: licznik kolejnych probek (250 ms) spelniajacych warunek alarmu
            static uint8_t lowVCnt = 0, lowACnt = 0;
            const bool heaterFull = inaOk && heatEnabled && powerPct >= 90.0f;
            if (heaterFull && heaterA < HEATER_MIN_A) lowACnt++;
            else lowACnt = 0;
            if (inaOk && heatEnabled && supplyV > 1.0f && supplyV < SUPPLY_MIN_V) lowVCnt++;
            else lowVCnt = 0;

            if (inaOk && heaterA > HEATER_MAX_A) {
                safety.forceFault(FAULT_HEATER);
                alarmTripped = true;
                logAdd(LOG_ERR, "Prad grzalki %.1f A - zwarcie/uszkodzony MOSFET", heaterA);
            } else if (lowACnt >= 8) {
                lowACnt = 0;
                safety.forceFault(FAULT_HEATER);
                alarmTripped = true;
                logAdd(LOG_ERR, "Brak pradu grzalki przy 100%% mocy (przerwa)");
            } else if (inaFanOk && heatEnabled && fanDuty >= 80 && fanA < FAN_MIN_A) {
                safety.forceFault(FAULT_FAN);
                alarmTripped = true;
                logAdd(LOG_ERR, "Dmuchawa nie pobiera pradu (%.3f A)", fanA);
            } else if (lowVCnt >= 5) {
                // Napiecie pod obciazeniem ponizej progu: ostrzezenie w logu (nie blokada)
                lowVCnt = 0;
                static uint32_t lowVWarn = 0;
                if (now - lowVWarn > 60000UL) {
                    lowVWarn = now;
                    logAdd(LOG_WARN, "Niskie napiecie pod obciazeniem: %.1f V", supplyV);
                }
            }
        }
    }

    static bool prevAlarm = false;
    if (alarmTripped != prevAlarm) {
        prevAlarm = alarmTripped;
        if (alarmTripped) {
            logAdd(LOG_ERR, "ALARM: %s", safety.text());
            Preferences p;
            p.begin("k2chamber", false);
            p.putUChar("lastfault", (uint8_t)safety.fault());
            p.end();
        } else {
            logAdd(LOG_INFO, "Alarm skasowany");
        }
    }
    static bool prevMcp = false, prevDs = false;
    if (mcpOk != prevMcp) { prevMcp = mcpOk; logAdd(mcpOk ? LOG_INFO : LOG_ERR, "KAmodTEM %s", mcpOk ? "OK" : "brak"); }
    if (dsOk != prevDs)   { prevDs = dsOk;   logAdd(dsOk ? LOG_INFO : LOG_ERR, "DS18B20 %s", dsOk ? "OK" : "brak"); }

    // Najwyzsza temperatura i wykrywanie realnego limitu grzalki (plateau 100 %)
    if (!isnan(tempCtrl) && (isnan(maxSeen) || tempCtrl > maxSeen)) maxSeen = tempCtrl;

    if (heatEnabled && !alarmTripped && powerPct >= 99.0f && !isnan(tempCtrl)) {
        if (isnan(slopeRef)) {
            slopeRef = tempCtrl;
            slopeMs = now;
        } else if (now - slopeMs > 300000UL) {
            if ((tempCtrl - slopeRef) < 0.4f && tempCtrl < cfg.setpoint - 2.0f) {
                if (isnan(limitTemp) || maxSeen > limitTemp) limitTemp = maxSeen;
                if (!unreachableLogged) {
                    unreachableLogged = true;
                    logAdd(LOG_WARN, "Limit grzalki ~%.1f C - nastawa %.0f C nieosiagalna",
                           maxSeen, cfg.setpoint);
                }
            }
            slopeRef = tempCtrl;
            slopeMs = now;
        }
    } else {
        slopeRef = tempCtrl;
        slopeMs = now;
        unreachableLogged = false;
    }

    // Pre-run dmuchawy: grzalka rusza dopiero po potwierdzonym nawiewie
    static uint32_t fanReadySince = 0;
    if (fanDuty < FAN_MIN_CONFIRM) fanReadySince = 0;
    else if (fanReadySince == 0)   fanReadySince = now;
    const bool prerunDone = fanReadySince && (now - fanReadySince >= FAN_PRERUN_MS);

    if (alarmTripped || !heatEnabled || isnan(tempCtrl)) {
        pid.reset();
        powerPct = 0.0f;
        slewPwr = 0.0f;
    } else if (!prerunDone) {
        powerPct = 0.0f;                      // czekamy na nawiew
        slewPwr = 0.0f;
    } else if (manualPwrPct >= 0.0f) {
        // Tryb testowy: stala moc reczna (bez PID), limity jak w PID
        powerPct = manualPwrPct;
        slewPwr = powerPct;
        if (powerPct > PID_MAX_DUTY) powerPct = PID_MAX_DUTY;
        if (powerPct > prof.maxDuty) powerPct = prof.maxDuty;
        if (derate) powerPct *= 0.5f;
    } else if (tempCtrl > cfg.setpoint + OVERSHOOT_GUARD) {
        pid.reset();
        powerPct = 0.0f;
        slewPwr = 0.0f;
    } else {
        // PID bezposrednio na nastawie; moc narasta lagodnie (POWER_SLEW_PCT_PER_S),
        // a spada natychmiast gdy PID tego chce
        pid.setSetpoint(cfg.setpoint);
        float target = powerPct;
        if (fabsf(tempCtrl - cfg.setpoint) > PID_DEADBAND)
            target = pid.update(tempCtrl, dt);
        if (target > PID_MAX_DUTY) target = PID_MAX_DUTY;
        if (target > prof.maxDuty) target = prof.maxDuty;
        if (target > slewPwr) slewPwr = min(target, slewPwr + POWER_SLEW_PCT_PER_S * dt);
        else                  slewPwr = target;
        powerPct = slewPwr;
        if (derate) powerPct *= 0.5f;
    }

    applyHeater(now);
    applyFan(now);
}

// ===========================================================================
// JSON / API
// ===========================================================================
static float jnum(float v) { return isnan(v) ? 0.0f : v; }

static String statusJson() {
    char buf[1150];
    const uint32_t up = millis() / 1000UL;
    snprintf(buf, sizeof(buf),
             "{\"temp\":%.1f,\"tempMcp\":%.1f,\"tempDs\":%.1f,\"ok\":%d,"
             "\"mcpOk\":%d,\"dsOk\":%d,\"set\":%.1f,\"heater\":%d,\"enabled\":%d,"
             "\"fan\":%u,\"fanPwm\":%u,\"fanAuto\":%d,\"pwr\":%.1f,"
             "\"alarm\":%d,\"fault\":\"%s\",\"faultId\":%u,"
             "\"rssi\":%d,\"up\":%lu,\"ip\":\"%s\",\"mode\":\"%s\","
             "\"mqtt\":%d,\"fw\":\"%s\",\"board\":\"%s\",\"max\":%.1f,\"limit\":%.1f,"
             "\"profile\":\"%s\",\"maxDuty\":%u,\"safetyLimit\":%.0f,"
             "\"inaOk\":%d,\"inaFanOk\":%d,\"watt\":%.1f,\"ampH\":%.2f,\"ampF\":%.3f,\"volt\":%.1f,\"voltF\":%.1f,"
             "\"tempOut\":%.1f,\"outOk\":%d,\"dsCount\":%u,\"outletIdx\":%d,"
             "\"manualPwr\":%.0f,\"moon\":%d,\"mNoz\":%.1f,\"mBed\":%.1f,\"mProg\":%d,\"mState\":\"%s\",\"mMat\":\"%s\"}",
             jnum(tempCtrl), jnum(tempMcp), jnum(tempDs),
             (mcpOk || dsOk) ? 1 : 0, mcpOk ? 1 : 0, dsOk ? 1 : 0,
             cfg.setpoint, (alarmTripped || !heatEnabled) ? 0 : (powerPct > 0.5f ? 1 : 0),
             heatEnabled ? 1 : 0, fanDuty, cfg.fanPwm, cfg.fanAuto ? 1 : 0,
             powerPct, alarmTripped ? 1 : 0, safety.text(), (unsigned)safety.fault(),
             WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0, (unsigned long)up,
             (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : WiFi.softAPIP().toString()).c_str(),
             apMode ? "AP+STA" : "STA", mqtt.connected() ? 1 : 0, FW_VERSION, BOARD_LABEL,
             jnum(maxSeen), jnum(limitTemp), prof.name, (unsigned)prof.maxDuty,
             prof.safetyLimit, inaOk ? 1 : 0, inaFanOk ? 1 : 0, heaterW, heaterA, fanA, supplyV, fanV,
             jnum(tempOut), outOk ? 1 : 0, (unsigned)(dsCount + dsCh.getDeviceCount()),
             0,
             manualPwrPct < 0.0f ? -1.0f : manualPwrPct,
             (moonOk && (millis() - moonLastMs) < 15000UL) ? 1 : 0,
             jnum(moonNozzle), jnum(moonBed), (int)(moonProg + 0.5f), moonState,
             moonMatName((const char*)moonMat));
    return String(buf);
}

static void handleStatus() { server.send(200, "application/json", statusJson()); }

static void handleSet() {
    if (!server.hasArg("temp")) return server.send(400, "application/json", "{\"ok\":0}");
    float t = server.arg("temp").toFloat();
    if (t < TEMP_MIN) t = TEMP_MIN;
    if (t > TEMP_MAX) t = TEMP_MAX;
    cfg.setpoint = t;
    manualPwrPct = -1.0f;
    pid.reset();
    settingsSave();
    server.send(200, "application/json", "{\"ok\":1,\"set\":" + String(t, 1) + "}");
    mqttPublishState();
}

static void handleHeater() {
    const bool on = server.arg("on").toInt() != 0;
    if (on && alarmTripped) {
        server.send(409, "application/json", "{\"ok\":0,\"alarm\":1}");
        return;
    }
    if (on && isnan(tempCtrl)) {
        server.send(409, "application/json", "{\"ok\":0,\"sensor\":1}");
        return;
    }
    heatEnabled = on;
    if (!on) {
        pid.reset();
        manualPwrPct = -1.0f;
    } else {
        heatStartMs = millis();
        // Tryb testowy: /api/heater?on=1&pwr=100 -> stala moc reczna (pomin PID i rampe)
        if (server.hasArg("pwr")) {
            manualPwrPct = constrain(server.arg("pwr").toFloat(), 0.0f, 100.0f);
        } else {
            manualPwrPct = -1.0f;
        }
    }
    server.send(200, "application/json", on ? "{\"ok\":1,\"on\":1}" : "{\"ok\":1,\"on\":0}");
    mqttPublishState();
}

static void handleFan() {
    if (server.hasArg("pwm")) {
        int p = server.arg("pwm").toInt();
        if (p < 0) p = 0;
        if (p > 255) p = 255;
        cfg.fanPwm = (uint8_t)p;
    }
    if (server.hasArg("auto")) cfg.fanAuto = server.arg("auto").toInt() != 0;
    settingsSave();
    server.send(200, "application/json", "{\"ok\":1}");
    mqttPublishState();
}

static void handleReset() {
    if (!isnan(tempCtrl) && tempCtrl >= SAFETY_MAX_TEMP) {
        server.send(409, "application/json", "{\"ok\":0,\"alarm\":1}");
        return;
    }
    if (mcpAddr && digitalRead(PIN_ALERT) == LOW) {
        server.send(409, "application/json", "{\"ok\":0,\"alarm\":1}");
        return;
    }
    safety.clear();
    alarmTripped = false;
    pid.reset();
    heatEnabled = false;
    manualPwrPct = -1.0f;
    server.send(200, "application/json", "{\"ok\":1,\"alarm\":0}");
}

static void handleConfigGet() {
    char buf[520];
    snprintf(buf, sizeof(buf),
             "{\"ssid\":\"%s\",\"staticip\":%d,\"ip\":\"%s\",\"gw\":\"%s\",\"mask\":\"%s\","
             "\"mhost\":\"%s\",\"mport\":%u,\"muser\":\"%s\",\"mtopic\":\"%s\","
             "\"rmhost\":\"%s\",\"rmport\":%u,\"rauto\":%d,\"rtemp\":%.0f}",
             cfg.wifiSsid.c_str(), cfg.useStaticIp ? 1 : 0, cfg.ip.c_str(), cfg.gw.c_str(),
             cfg.mask.c_str(), cfg.mqttHost.c_str(), cfg.mqttPort,
             cfg.mqttUser.c_str(), cfg.mqttTopic.c_str(),
             cfg.moonHost.c_str(), cfg.moonPort, cfg.moonAuto ? 1 : 0, cfg.moonTemp);
    server.send(200, "application/json", buf);
}

static void handleConfigPost() {
    if (server.hasArg("ssid")) cfg.wifiSsid = server.arg("ssid");
    if (server.hasArg("pass") && server.arg("pass").length()) cfg.wifiPass = server.arg("pass");
    if (server.hasArg("staticip")) cfg.useStaticIp = server.arg("staticip").toInt() != 0;
    if (server.hasArg("ip") && server.arg("ip").length()) cfg.ip = server.arg("ip");
    if (server.hasArg("gw") && server.arg("gw").length()) cfg.gw = server.arg("gw");
    if (server.hasArg("mask") && server.arg("mask").length()) cfg.mask = server.arg("mask");
    if (server.hasArg("mhost")) cfg.mqttHost = server.arg("mhost");
    if (server.hasArg("mport")) cfg.mqttPort = (uint16_t)server.arg("mport").toInt();
    if (server.hasArg("muser")) cfg.mqttUser = server.arg("muser");
    if (server.hasArg("mpass") && server.arg("mpass").length()) cfg.mqttPass = server.arg("mpass");
    if (server.hasArg("mtopic") && server.arg("mtopic").length()) cfg.mqttTopic = server.arg("mtopic");
    if (server.hasArg("rmhost")) cfg.moonHost = server.arg("rmhost");
    if (server.hasArg("rmport")) cfg.moonPort = (uint16_t)server.arg("rmport").toInt();
    if (server.hasArg("rauto")) cfg.moonAuto = server.arg("rauto").toInt() != 0;
    if (server.hasArg("rtemp")) {
        const float t = server.arg("rtemp").toFloat();
        if (t >= TEMP_MIN && t <= TEMP_MAX) cfg.moonTemp = t;
    }
    settingsSave();
    server.send(200, "application/json", "{\"ok\":1,\"reboot\":1}");
    rebootPending = true;
    rebootAt = millis() + 800;
}

static void handlePage() { server.send_P(200, "text/html", PAGE_HTML); }
static void handleNotFound() { server.send(404, "text/plain", "404"); }

static void handleDiag() {
    Preferences p;
    p.begin("k2chamber", true);
    const uint8_t boots = p.getUChar("boots", 0);
    const uint8_t lastFault = p.getUChar("lastfault", 0);
    p.end();
    const esp_partition_t* part = esp_ota_get_running_partition();
    char buf[560];
    snprintf(buf, sizeof(buf),
             "{\"fw\":\"%s\",\"board\":\"%s\",\"up\":%lu,\"heap\":%u,\"minHeap\":%u,"
             "\"boots\":%u,\"reset\":\"%s\",\"part\":\"%s\","
             "\"pwmHeater\":%u,\"pwmFan\":%u,\"mcpAddr\":%u,\"fanDuty\":%u,"
             "\"lastFault\":%u,\"rssi\":%d,\"ip\":\"%s\",\"mqtt\":%d,\"logs\":%u}",
             FW_VERSION, BOARD_LABEL, (unsigned long)(millis() / 1000UL),
             (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(), boots,
             resetReasonText(), part ? part->label : "?", (unsigned)freqHeater,
             (unsigned)freqFan, (unsigned)mcpAddr, (unsigned)fanDuty,
             (unsigned)lastFault,
             WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0,
             (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString()
                                            : WiFi.softAPIP().toString()).c_str(),
             mqtt.connected() ? 1 : 0, (unsigned)logCount);
    server.send(200, "application/json", buf);
}

static void handleLog() {
    String out = "{\"count\":" + String(logCount) + ",\"items\":[";
    const uint8_t start = (logHead + LOG_MAX - logCount) % LOG_MAX;
    for (uint8_t i = 0; i < logCount; i++) {
        const LogEntry& e = logBuf[(start + i) % LOG_MAX];
        char item[112];
        snprintf(item, sizeof(item), "%s{\"t\":%lu,\"s\":%u,\"m\":\"%s\"}",
                 i ? "," : "", (unsigned long)(e.ms / 1000UL), (unsigned)e.sev, e.msg);
        out += item;
    }
    out += "]}";
    server.send(200, "application/json", out);
}

static void handleLogClear() {
    logHead = 0;
    logCount = 0;
    logAdd(LOG_INFO, "Log wyczyszczony");
    server.send(200, "application/json", "{\"ok\":1}");
}

static void handleRestart() {
    server.send(200, "application/json", "{\"ok\":1}");
    rebootPending = true;
    rebootAt = millis() + 400;
}

static void handleScan() {
    String j;
    const int n = scanCollect(&j);
    if (n < 0) {
        scanStart();
        server.send(200, "application/json", "{\"running\":1}");
        return;
    }
    WiFi.scanDelete();
    logAdd(LOG_INFO, "Skan WiFi: %d sieci", n);
    server.send(200, "application/json", j);
}

static void handleNvReset() {
    Preferences p;
    p.begin("k2chamber", false);
    p.clear();
    p.end();
    server.send(200, "application/json", "{\"ok\":1}");
    rebootPending = true;
    rebootAt = millis() + 400;
}

// ===========================================================================
// Profile filamentu: wbudowane + wlasne (NVS)
// ===========================================================================
#define PROFILE_MAX_CUSTOM 6

static const ProfileDef BUILTIN[] = {
    {"PLA",  28.0f, 100,   0,   0,  60,  0, 45.0f, false},
    {"PETG", 33.0f, 100, 100, 140, 120,  0, 50.0f, false},
    {"ABS",  50.0f, 100, 100, 180,  90, 45, 60.0f, true},
    {"ASA",  52.0f, 100, 100, 200,  90, 45, 60.0f, true},
};

static void profileToStr(const ProfileDef& p, char* out, size_t n) {
    snprintf(out, n, "%s|%.1f|%u|%u|%u|%u|%u|%.1f|%d",
             p.name, p.temp, p.maxDuty, p.fanMin, p.fanMax,
             p.cooldownSec, p.maxHeatMin, p.safetyLimit, p.heat ? 1 : 0);
}

static bool profileFromStr(const char* s, ProfileDef* p) {
    char tmp[96];
    strncpy(tmp, s, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = 0;

    char* tok[9];
    int c = 0;
    char* save = nullptr;
    for (char* q = strtok_r(tmp, "|", &save); q && c < 9; q = strtok_r(nullptr, "|", &save))
        tok[c++] = q;
    if (c < 9) return false;

    strncpy(p->name, tok[0], sizeof(p->name) - 1);
    p->name[sizeof(p->name) - 1] = 0;
    p->temp        = atof(tok[1]);
    p->maxDuty     = (uint8_t)constrain(atoi(tok[2]), 5, 100);
    p->fanMin      = (uint8_t)constrain(atoi(tok[3]), 0, 255);
    p->fanMax      = (uint8_t)constrain(atoi(tok[4]), 0, 255);
    p->cooldownSec = (uint16_t)constrain(atoi(tok[5]), 0, 3600);
    p->maxHeatMin  = (uint16_t)constrain(atoi(tok[6]), 0, 600);
    p->safetyLimit = constrain(atof(tok[7]), 30.0f, 70.0f);
    p->heat        = atoi(tok[8]) != 0;
    return true;
}

static void profileSaveActive() {
    char s[96];
    profileToStr(prof, s, sizeof(s));
    Preferences p;
    p.begin("k2chamber", false);
    p.putString("prof", s);
    p.end();
}

static void profileLoadActive() {
    Preferences p;
    p.begin("k2chamber", true);
    String s = p.getString("prof", "");
    p.end();
    ProfileDef tmp;
    if (s.length() && profileFromStr(s.c_str(), &tmp)) prof = tmp;
}

static int customCount() {
    Preferences p;
    p.begin("k2chamber", true);
    int n = 0;
    for (int i = 0; i < PROFILE_MAX_CUSTOM; i++) {
        char k[6];
        snprintf(k, sizeof(k), "cp%d", i);
        if (p.isKey(k)) n++;
    }
    p.end();
    return n;
}

static bool customLoad(int idx, ProfileDef* out) {
    Preferences p;
    p.begin("k2chamber", true);
    char k[6];
    snprintf(k, sizeof(k), "cp%d", idx);
    String s = p.getString(k, "");
    p.end();
    return s.length() && profileFromStr(s.c_str(), out);
}

static bool customSave(const ProfileDef& np) {
    Preferences p;
    p.begin("k2chamber", false);
    char s[96];
    profileToStr(np, s, sizeof(s));
    // nadpisz o tej samej nazwie
    for (int i = 0; i < PROFILE_MAX_CUSTOM; i++) {
        char k[6];
        snprintf(k, sizeof(k), "cp%d", i);
        String old = p.getString(k, "");
        if (old.length()) {
            ProfileDef t;
            if (profileFromStr(old.c_str(), &t) && !strcmp(t.name, np.name)) {
                p.putString(k, s);
                p.end();
                return true;
            }
        }
    }
    for (int i = 0; i < PROFILE_MAX_CUSTOM; i++) {
        char k[6];
        snprintf(k, sizeof(k), "cp%d", i);
        if (!p.isKey(k)) {
            p.putString(k, s);
            p.end();
            return true;
        }
    }
    p.end();
    return false;   // brak miejsca
}

static bool profileFind(String name, ProfileDef* out) {
    name.trim();
    name.toUpperCase();
    for (size_t i = 0; i < sizeof(BUILTIN) / sizeof(BUILTIN[0]); i++) {
        if (name == BUILTIN[i].name) { *out = BUILTIN[i]; return true; }
    }
    for (int i = 0; i < PROFILE_MAX_CUSTOM; i++) {
        ProfileDef t;
        if (customLoad(i, &t) && name == String(t.name)) { *out = t; return true; }
    }
    return false;
}

// err: nullptr = OK, "preset" = nieznana nazwa, "alarm", "sensor"
static bool presetApply(String name, const char** err) {
    name.trim();
    name.toUpperCase();
    *err = nullptr;

    if (name == "OFF" || name == "STOP") {
        heatEnabled = false;
        pid.reset();
        strncpy(prof.name, "STOP", sizeof(prof.name) - 1);
        logAdd(LOG_INFO, "Profil STOP - grzalka OFF");
        return true;
    }

    ProfileDef np;
    if (!profileFind(name, &np)) { *err = "preset"; return false; }

    prof = np;
    cfg.setpoint = prof.temp;
    cfg.fanPwm = prof.fanMax ? prof.fanMax : prof.fanMin;
    cfg.fanAuto = true;
    manualPwrPct = -1.0f;
    pid.reset();
    settingsSave();
    profileSaveActive();

    if (!prof.heat) {
        heatEnabled = false;
        logAdd(LOG_INFO, "Profil %s: grzalka OFF, nastawa %.0f C", prof.name, cfg.setpoint);
        return true;
    }
    if (alarmTripped) { *err = "alarm"; return false; }
    if (isnan(tempCtrl)) { *err = "sensor"; return false; }
    heatEnabled = true;
    heatStartMs = millis();
    logAdd(LOG_INFO, "Profil %s: %.0f C, moc<=%u%%, dmuchawa %u-%u",
           prof.name, cfg.setpoint, prof.maxDuty, prof.fanMin, prof.fanMax);
    return true;
}

static void appendProfileJson(String* out, const ProfileDef& p, bool custom) {
    char item[192];
    snprintf(item, sizeof(item),
             "{\"name\":\"%s\",\"temp\":%.0f,\"maxDuty\":%u,\"fanMin\":%u,\"fanMax\":%u,"
             "\"cooldown\":%u,\"maxHeatMin\":%u,\"safety\":%.0f,\"heat\":%d,\"custom\":%d}",
             p.name, p.temp, p.maxDuty, p.fanMin, p.fanMax, p.cooldownSec,
             p.maxHeatMin, p.safetyLimit, p.heat ? 1 : 0, custom ? 1 : 0);
    *out += item;
}

static void handlePresets() {
    String out = "[";
    bool first = true;
    for (size_t i = 0; i < sizeof(BUILTIN) / sizeof(BUILTIN[0]); i++) {
        if (!first) out += ",";
        first = false;
        appendProfileJson(&out, BUILTIN[i], false);
    }
    for (int i = 0; i < PROFILE_MAX_CUSTOM; i++) {
        ProfileDef t;
        if (!customLoad(i, &t)) continue;
        out += ",";
        appendProfileJson(&out, t, true);
    }
    server.send(200, "application/json", out + "]");
}

static void handlePreset() {
    const String name = server.hasArg("name") ? server.arg("name") : "";
    const char* err = nullptr;
    if (presetApply(name, &err)) {
        char buf[128];
        snprintf(buf, sizeof(buf),
                 "{\"ok\":1,\"profile\":\"%s\",\"set\":%.0f,\"fan\":%u,\"heater\":%d}",
                 prof.name, cfg.setpoint, cfg.fanPwm, heatEnabled ? 1 : 0);
        server.send(200, "application/json", buf);
    } else if (err && String(err) == "alarm") {
        server.send(409, "application/json", "{\"ok\":0,\"alarm\":1}");
    } else if (err && String(err) == "sensor") {
        server.send(409, "application/json", "{\"ok\":0,\"sensor\":1}");
    } else {
        server.send(400, "application/json", "{\"ok\":0,\"err\":\"preset\"}");
    }
    mqttPublishState();
}

// Zapis wlasnego profilu: /api/profile?name=X&temp=..&maxduty=..&fanmin=..
//                            &fanmax=..&cooldown=..&maxheat=..&safety=..&heat=0|1
static void handleProfileSave() {
    if (!server.hasArg("name")) {
        server.send(400, "application/json", "{\"ok\":0,\"err\":\"name\"}");
        return;
    }
    ProfileDef np = prof;
    String n = server.arg("name");
    n.trim();
    n.toUpperCase();
    if (n.length() == 0 || n.length() > 9) {
        server.send(400, "application/json", "{\"ok\":0,\"err\":\"name\"}");
        return;
    }
    strncpy(np.name, n.c_str(), sizeof(np.name) - 1);
    np.name[sizeof(np.name) - 1] = 0;
    if (server.hasArg("temp"))     np.temp        = constrain(server.arg("temp").toFloat(), TEMP_MIN, TEMP_MAX);
    if (server.hasArg("maxduty"))  np.maxDuty     = (uint8_t)constrain(server.arg("maxduty").toInt(), 5, 100);
    if (server.hasArg("fanmin"))   np.fanMin      = (uint8_t)constrain(server.arg("fanmin").toInt(), 0, 255);
    if (server.hasArg("fanmax"))   np.fanMax      = (uint8_t)constrain(server.arg("fanmax").toInt(), 0, 255);
    if (server.hasArg("cooldown")) np.cooldownSec = (uint16_t)constrain(server.arg("cooldown").toInt(), 0, 3600);
    if (server.hasArg("maxheat"))  np.maxHeatMin  = (uint16_t)constrain(server.arg("maxheat").toInt(), 0, 600);
    if (server.hasArg("safety"))   np.safetyLimit = constrain(server.arg("safety").toFloat(), 30.0f, 70.0f);
    if (server.hasArg("heat"))     np.heat        = server.arg("heat").toInt() != 0;
    if (np.safetyLimit < np.temp + 2.0f) np.safetyLimit = min(np.temp + 2.0f, 70.0f);

    if (customSave(np)) {
        logAdd(LOG_INFO, "Profil zapisany: %s (%.0f C)", np.name, np.temp);
        server.send(200, "application/json", "{\"ok\":1}");
    } else {
        server.send(507, "application/json", "{\"ok\":0,\"err\":\"pelny\"}");
    }
}

static void handleProfileDel() {
    const String name = server.hasArg("name") ? server.arg("name") : "";
    Preferences p;
    p.begin("k2chamber", false);
    bool found = false;
    for (int i = 0; i < PROFILE_MAX_CUSTOM; i++) {
        char k[6];
        snprintf(k, sizeof(k), "cp%d", i);
        String old = p.getString(k, "");
        if (!old.length()) continue;
        ProfileDef t;
        if (profileFromStr(old.c_str(), &t) && name.equalsIgnoreCase(t.name)) {
            p.remove(k);
            found = true;
        }
    }
    p.end();
    if (found) logAdd(LOG_INFO, "Profil usuniety: %s", name.c_str());
    server.send(found ? 200 : 404, "application/json",
                found ? "{\"ok\":1}" : "{\"ok\":0}");
}

static void handleProfileGet() {
    String out;
    appendProfileJson(&out, prof, false);
    server.send(200, "application/json", out);
}

// ===========================================================================
// MQTT / Home Assistant
// ===========================================================================
static void mqttPublishDiscovery() {
    if (!mqtt.connected()) return;
    const String base = String("homeassistant/");
    const String dev = String("\"dev\":{\"ids\":[\"k2chamber\"],\"name\":\"Grzałka komory K2\","
                             "\"mf\":\"DIY\",\"mdl\":\"ESP32-C3\"}");
    char buf[768];

    snprintf(buf, sizeof(buf),
             "{\"name\":\"Komora K2\",\"uniq_id\":\"k2chamber_climate\","
             "\"mode_cmd_t\":\"%s/heater/set\",\"mode_stat_t\":\"%s/heater\","
             "\"temp_cmd_t\":\"%s/set/set\",\"temp_stat_t\":\"%s/set\","
             "\"curr_temp_t\":\"%s/temp\",\"temp_unit\":\"C\",\"min_temp\":20,\"max_temp\":60,"
             "\"temp_step\":1,\"modes\":[\"off\",\"heat\"],\"avail_t\":\"%s/status\",%s}",
             cfg.mqttTopic.c_str(), cfg.mqttTopic.c_str(), cfg.mqttTopic.c_str(),
             cfg.mqttTopic.c_str(), cfg.mqttTopic.c_str(), cfg.mqttTopic.c_str(), dev.c_str());
    mqtt.publish((base + "climate/k2chamber/config").c_str(), buf, true);

    snprintf(buf, sizeof(buf),
             "{\"name\":\"Moc grzałki\",\"uniq_id\":\"k2chamber_power\",\"stat_t\":\"%s/power\","
             "\"unit_of_meas\":\"%%\",\"dev_cla\":\"power_factor\",\"stat_cla\":\"measurement\","
             "\"avail_t\":\"%s/status\",%s}",
             cfg.mqttTopic.c_str(), cfg.mqttTopic.c_str(), dev.c_str());
    mqtt.publish((base + "sensor/k2chamber_power/config").c_str(), buf, true);

    snprintf(buf, sizeof(buf),
             "{\"name\":\"Dmuchawa\",\"uniq_id\":\"k2chamber_fan\",\"cmd_t\":\"%s/fan/set\","
             "\"stat_t\":\"%s/fan\",\"min\":0,\"max\":255,\"step\":5,\"mode\":\"slider\","
             "\"avail_t\":\"%s/status\",%s}",
             cfg.mqttTopic.c_str(), cfg.mqttTopic.c_str(), cfg.mqttTopic.c_str(), dev.c_str());
    mqtt.publish((base + "number/k2chamber_fan/config").c_str(), buf, true);

    snprintf(buf, sizeof(buf),
             "{\"name\":\"Temperatura komory\",\"uniq_id\":\"k2chamber_temp\",\"stat_t\":\"%s/temp\","
             "\"unit_of_meas\":\"°C\",\"dev_cla\":\"temperature\",\"stat_cla\":\"measurement\","
             "\"avail_t\":\"%s/status\",%s}",
             cfg.mqttTopic.c_str(), cfg.mqttTopic.c_str(), dev.c_str());
    mqtt.publish((base + "sensor/k2chamber_temp/config").c_str(), buf, true);

    if (inaOk) {
        snprintf(buf, sizeof(buf),
                 "{\"name\":\"Moc grzałki\",\"uniq_id\":\"k2chamber_watt\",\"stat_t\":\"%s/watt\","
                 "\"unit_of_meas\":\"W\",\"dev_cla\":\"power\",\"stat_cla\":\"measurement\","
                 "\"avail_t\":\"%s/status\",%s}",
                 cfg.mqttTopic.c_str(), cfg.mqttTopic.c_str(), dev.c_str());
        mqtt.publish((base + "sensor/k2chamber_watt/config").c_str(), buf, true);

        snprintf(buf, sizeof(buf),
                 "{\"name\":\"Napięcie zasilania\",\"uniq_id\":\"k2chamber_volt\","
                 "\"stat_t\":\"%s/volt\",\"unit_of_meas\":\"V\",\"dev_cla\":\"voltage\","
                 "\"stat_cla\":\"measurement\",\"avail_t\":\"%s/status\",%s}",
                 cfg.mqttTopic.c_str(), cfg.mqttTopic.c_str(), dev.c_str());
        mqtt.publish((base + "sensor/k2chamber_volt/config").c_str(), buf, true);
    }
}

static void mqttPublishState() {
    if (!mqtt.connected()) return;
    char buf[220];
    const String t = cfg.mqttTopic;

    snprintf(buf, sizeof(buf),
             "{\"temp\":%.1f,\"set\":%.1f,\"heater\":%d,\"fan\":%u,\"power\":%.1f,\"alarm\":%d}",
             jnum(tempCtrl), cfg.setpoint, heatEnabled ? 1 : 0, fanDuty, powerPct,
             alarmTripped ? 1 : 0);
    mqtt.publish((t + "/state").c_str(), buf, true);

    snprintf(buf, sizeof(buf), "%.1f", jnum(tempCtrl));
    mqtt.publish((t + "/temp").c_str(), buf, true);
    snprintf(buf, sizeof(buf), "%.1f", cfg.setpoint);
    mqtt.publish((t + "/set").c_str(), buf, true);
    mqtt.publish((t + "/heater").c_str(), heatEnabled ? "ON" : "OFF", true);
    snprintf(buf, sizeof(buf), "%u", fanDuty);
    mqtt.publish((t + "/fan").c_str(), buf, true);
    snprintf(buf, sizeof(buf), "%d", (int)(powerPct + 0.5f));
    mqtt.publish((t + "/power").c_str(), buf, true);
    if (inaOk) {
        snprintf(buf, sizeof(buf), "%.0f", heaterW);
        mqtt.publish((t + "/watt").c_str(), buf, true);
        snprintf(buf, sizeof(buf), "%.1f", supplyV);
        mqtt.publish((t + "/volt").c_str(), buf, true);
    }
}

static void mqttCallback(char* topic, byte* payload, unsigned int len) {
    String t(topic);
    String p;
    for (unsigned i = 0; i < len; i++) p += (char)payload[i];
    p.trim();

    if (t.endsWith("/heater/set")) {
        const bool on = p.equalsIgnoreCase("ON") || p == "1";
        if (on && (alarmTripped || isnan(tempCtrl))) return;
        heatEnabled = on;
        if (!on) pid.reset();
        else heatStartMs = millis();
    } else if (t.endsWith("/set/set")) {
        float v = p.toFloat();
        if (v < TEMP_MIN) v = TEMP_MIN;
        if (v > TEMP_MAX) v = TEMP_MAX;
        cfg.setpoint = v;
        pid.reset();
        settingsSave();
    } else if (t.endsWith("/fan/set")) {
        int v = p.toInt();
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        cfg.fanPwm = (uint8_t)v;
        settingsSave();
    } else if (t.endsWith("/preset/set")) {
        const char* err = nullptr;
        presetApply(p, &err);
    }
}

static void mqttEnsure(uint32_t now) {
    static bool mqttErrLogged = false;
    if (cfg.mqttHost.length() == 0) return;
    if (mqtt.connected()) {
        mqtt.loop();
        return;
    }
    if (now - lastMqttTry < 10000) return;
    lastMqttTry = now;

    const String id = String(OTA_HOSTNAME) + "-" + String((uint32_t)ESP.getEfuseMac(), HEX);
    const String lwt = cfg.mqttTopic + "/status";
    bool ok;
    if (cfg.mqttUser.length())
        ok = mqtt.connect(id.c_str(), cfg.mqttUser.c_str(), cfg.mqttPass.c_str(),
                          lwt.c_str(), 0, true, "offline");
    else
        ok = mqtt.connect(id.c_str(), lwt.c_str(), 0, true, "offline");

    if (ok) {
        mqttErrLogged = false;
        logAdd(LOG_INFO, "MQTT OK: %s:%u", cfg.mqttHost.c_str(), cfg.mqttPort);
        mqtt.publish(lwt.c_str(), "online", true);
        mqtt.subscribe((cfg.mqttTopic + "/heater/set").c_str());
        mqtt.subscribe((cfg.mqttTopic + "/set/set").c_str());
        mqtt.subscribe((cfg.mqttTopic + "/fan/set").c_str());
        mqtt.subscribe((cfg.mqttTopic + "/preset/set").c_str());
        mqttPublishDiscovery();
        mqttPublishState();
    } else {
        static bool mqttErrLogged2 = false;
        (void)mqttErrLogged2;
        if (!mqttErrLogged) {
            mqttErrLogged = true;
            logAdd(LOG_WARN, "MQTT: brak polaczenia (%d) %s:%u",
                   mqtt.state(), cfg.mqttHost.c_str(), cfg.mqttPort);
        }
    }
}

// ===========================================================================
// Siec / OTA
// ===========================================================================
static void startAp() {
    if (apMode) return;
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(AP_SSID, AP_PASS);
    apMode = true;
    logAdd(LOG_INFO, "Tryb AP: %s / %s", AP_SSID, AP_PASS);
}

static void networkTick() {
    const uint32_t now = millis();
    static bool prevWifi = false;
    const bool wifiUp = WiFi.status() == WL_CONNECTED;
    if (wifiUp != prevWifi) {
        prevWifi = wifiUp;
        if (wifiUp) logAdd(LOG_INFO, "WiFi OK: %s", WiFi.localIP().toString().c_str());
        else        logAdd(LOG_WARN, "WiFi utracone");
    }
    if (WiFi.status() == WL_CONNECTED) {
        wifiDownSince = 0;
        if (!otaStarted) {
            ArduinoOTA.setHostname(OTA_HOSTNAME);
            ArduinoOTA.setPassword(OTA_PASSWORD);
            ArduinoOTA.onStart([]() {
                heatEnabled = false;
                pid.reset();
                powerPct = 0.0f;
                ledcWrite(CH_HEATER, 0);
                ledcWrite(CH_FAN, 0);
                logAdd(LOG_WARN, "OTA: aktualizacja w toku");
            });
            ArduinoOTA.onEnd([]() {
                logAdd(LOG_INFO, "OTA: zakonczone, restart");
            });
            ArduinoOTA.onError([](ota_error_t err) {
                logAdd(LOG_ERR, "OTA: blad %u", (unsigned)err);
            });
            ArduinoOTA.begin();
            MDNS.begin(OTA_HOSTNAME);
            otaStarted = true;
        }
        ArduinoOTA.handle();
        return;
    }

    if (wifiDownSince == 0) wifiDownSince = now;
    if (cfg.wifiSsid.length() && now - lastWifiTry > 15000) {
        lastWifiTry = now;
        WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());
    }
    if (cfg.wifiSsid.length() == 0 || now - wifiDownSince > 25000) startAp();
    // Skan w trybie AP gasi softAP na C3 - skanujemy wylacznie na zadanie (/api/scan)
    if (scanLogPending && WiFi.scanComplete() >= 0) scanLogResult();
    // Ponowne wystawienie AP, jesli sterownik WiFi je zgubil
    static uint32_t lastApCheck = 0;
    if (apMode && now - lastApCheck > 10000) {
        lastApCheck = now;
        if (WiFi.softAPgetStationNum() == 0 && !WiFi.isConnected() &&
            WiFi.getMode() == WIFI_MODE_NULL) {
            apMode = false;
            startAp();
        }
    }
}

// ===========================================================================
// Ochrona przed boot-loopem: 3 nieudane starty -> powrot na druga partycje OTA
// (dziala niezaleznie od flag bootloadera; dodatkowo mark_app_valid)
// ===========================================================================
static void firmwareGuard() {
    Preferences p;
    p.begin("k2chamber", false);
    uint8_t boots = p.getUChar("boots", 0) + 1;
    p.putUChar("boots", boots);
    p.end();

    const esp_partition_t* run = esp_ota_get_running_partition();
    logAdd(boots > 1 ? LOG_WARN : LOG_INFO, "Start #%u, %s, partycja %s",
           boots, resetReasonText(), run ? run->label : "?");

    if (boots <= 3) return;

    const esp_partition_t* other = esp_ota_get_next_update_partition(NULL);
    uint8_t magic = 0;
    const bool otherValid = other && run && other != run &&
                            esp_partition_read(other, 0, &magic, 1) == ESP_OK &&
                            magic == 0xE9;
    logAdd(LOG_ERR, "3 nieudane starty - %s", otherValid ? "rollback OTA" : "brak zapasowej partycji");

    p.begin("k2chamber", false);
    p.putUChar("boots", 0);
    p.end();

    if (otherValid && esp_ota_set_boot_partition(other) == ESP_OK) {
        delay(200);
        ESP.restart();
    }
}

// ===========================================================================
// Skan WiFi (asynchroniczny - nie blokuje petli i nie zrywa AP)
// ===========================================================================
static void scanStart() {
    if (WiFi.scanComplete() < 0) WiFi.scanNetworks(true, true);
}

static int scanCollect(String* out) {
    const int n = WiFi.scanComplete();
    if (n < 0) return -1;
    int shown = 0;
    *out = "[";
    for (int i = 0; i < n && shown < 20; i++) {
        String ssid = WiFi.SSID(i);
        for (size_t k = 0; k < ssid.length(); k++)
            if (ssid[k] == '"' || ssid[k] == '\\') ssid.setCharAt(k, '\'');
        char item[128];
        snprintf(item, sizeof(item), "%s{\"ssid\":\"%s\",\"rssi\":%d,\"ch\":%d}",
                 shown ? "," : "", ssid.c_str(), (int)WiFi.RSSI(i), WiFi.channel(i));
        *out += item;
        shown++;
    }
    *out += "]";
    return shown;
}

static void scanLogResult() {
    const int n = WiFi.scanComplete();
    if (n < 0) return;
    char line[180] = "";
    for (int i = 0; i < n && i < 6; i++) {
        char p[46];
        snprintf(p, sizeof(p), "%s%s %d", i ? "; " : "", WiFi.SSID(i).c_str(), (int)WiFi.RSSI(i));
        strncat(line, p, sizeof(line) - strlen(line) - 1);
    }
    WiFi.scanDelete();
    scanLogPending = false;
    logAdd(LOG_INFO, "Skan WiFi: %s", n ? line : "brak sieci");
}

// ===========================================================================
// setup / loop
// ===========================================================================
void setup() {
    Serial.begin(115200);
    Serial.printf("\n[%s] K2-Komora-Heater FW %s\n", BOARD_LABEL, FW_VERSION);

    // Sprzet: grzalka OFF zanim cokolwiek innego ruszy.
    pinMode(PIN_HEATER, OUTPUT);
    digitalWrite(PIN_HEATER, LOW);
    freqHeater = ledcSetup(CH_HEATER, HEATER_PWM_FREQ, HEATER_PWM_RES);
    if (freqHeater == 0) freqHeater = ledcSetup(CH_HEATER, HEATER_PWM_FREQ, 8);
    ledcAttachPin(PIN_HEATER, CH_HEATER);
    ledcWrite(CH_HEATER, 0);

    pinMode(PIN_ALERT, INPUT_PULLUP);
    pinMode(PIN_FAN, OUTPUT);
    digitalWrite(PIN_FAN, LOW);
    freqFan = ledcSetup(CH_FAN, FAN_PWM_FREQ, FAN_PWM_RES);
    ledcAttachPin(PIN_FAN, CH_FAN);
    ledcWrite(CH_FAN, 0);
    Serial.printf("PWM: grzalka %u Hz, dmuchawa %u Hz\n",
                  (unsigned)freqHeater, (unsigned)freqFan);
    firmwareGuard();

    Serial.begin(115200);
    Serial.printf("\n[%s] K2-Komora-Heater FW %s\n", BOARD_LABEL, FW_VERSION);

    leds.begin();
    leds.clear();
    leds.show();

    settingsLoad();
    profileLoadActive();
    pid.begin(PID_KP, PID_KI, PID_KD);
    pid.setSetpoint(cfg.setpoint);
    safety.begin();

    Wire.begin(PIN_SDA, PIN_SCL);
    mcpSetup();
    inaSetup();
    Serial.printf("MCP9801: %s (0x%02X), INA3221: %s, DS18B20: inicjalizacja\n",
                  mcpAddr ? "OK" : "brak", mcpAddr, inaOk ? "OK" : "brak");

    dsCh.begin();
    dsCh.setResolution(11);
    dsCh.setWaitForConversion(false);

    ds.begin();
    ds.setResolution(11);
    ds.setWaitForConversion(false);
    dsCount = ds.getDeviceCount();
    if (dsCount > 3) dsCount = 3;
    for (uint8_t i = 0; i < dsCount; i++) {
        if (!ds.getAddress(dsAddr[i], i)) { dsCount = i; break; }
        char rom[24] = "";
        for (uint8_t b = 0; b < 8; b++)
            snprintf(rom + b * 3, 4, "%02X ", dsAddr[i][b]);
        logAdd(LOG_INFO, "DS18B20 zewn. #%u: %s", (unsigned)i, rom);
    }
    logAdd(LOG_INFO, "DS18B20: zewn. %u szt. (GPIO%d), komora grzalki %u szt. (GPIO%d)",
           (unsigned)dsCount, PIN_ONEWIRE,
           (unsigned)dsCh.getDeviceCount(), PIN_DS_CH);
    dsCh.requestTemperatures();
    ds.requestTemperatures();
    nextDsMs = millis() + 900;

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    // Jednorazowy skan przed laczeniem - pokazuje realne SSID 2,4 GHz w logu
    {
        const int n = WiFi.scanNetworks(false, true);
        char line[200] = "";
        for (int i = 0; i < n && i < 8; i++) {
            char p[60];
            snprintf(p, sizeof(p), "%s%s(%d,%d)", i ? " | " : "",
                     WiFi.SSID(i).c_str(), (int)WiFi.RSSI(i), WiFi.channel(i));
            strncat(line, p, sizeof(line) - strlen(line) - 1);
        }
        WiFi.scanDelete();
        logAdd(LOG_INFO, "2,4 GHz: %s", n ? line : "brak sieci");
    }
    if (cfg.useStaticIp) {
        IPAddress ip, gw, mask;
        if (ip.fromString(cfg.ip) && gw.fromString(cfg.gw) && mask.fromString(cfg.mask)) {
            WiFi.config(ip, gw, mask);
            Serial.printf("Siec: statyczny IP %s / %s / %s\n",
                          cfg.ip.c_str(), cfg.gw.c_str(), cfg.mask.c_str());
        }
    }
    if (cfg.wifiSsid.length()) {
        WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());
        Serial.printf("WiFi: lacze z '%s'\n", cfg.wifiSsid.c_str());
    } else {
        startAp();
    }

    mqtt.setServer(cfg.mqttHost.c_str(), cfg.mqttPort);
    mqtt.setBufferSize(900);
    mqtt.setKeepAlive(30);
    mqtt.setSocketTimeout(3);
    mqtt.setCallback(mqttCallback);

    server.on("/", HTTP_GET, handlePage);
    server.on("/api/status", HTTP_GET, handleStatus);
    server.on("/api/set", HTTP_POST, handleSet);
    server.on("/api/heater", HTTP_POST, handleHeater);
    server.on("/api/fan", HTTP_POST, handleFan);
    server.on("/api/reset", HTTP_POST, handleReset);
    // GET dla prostych klientów (Klipper/curl bez -X POST)
    server.on("/api/set", HTTP_GET, handleSet);
    server.on("/api/heater", HTTP_GET, handleHeater);
    server.on("/api/fan", HTTP_GET, handleFan);
    server.on("/api/config", HTTP_GET, handleConfigGet);
    server.on("/api/config", HTTP_POST, handleConfigPost);
    server.on("/api/diag", HTTP_GET, handleDiag);
    server.on("/api/log", HTTP_GET, handleLog);
    server.on("/api/log/clear", HTTP_POST, handleLogClear);
    server.on("/api/restart", HTTP_POST, handleRestart);
    server.on("/api/nvreset", HTTP_POST, handleNvReset);
    server.on("/api/scan", HTTP_GET, handleScan);
    server.on("/api/presets", HTTP_GET, handlePresets);
    server.on("/api/preset", HTTP_GET, handlePreset);
    server.on("/api/preset", HTTP_POST, handlePreset);
    server.on("/api/profile", HTTP_GET, handleProfileGet);
    server.on("/api/profile", HTTP_POST, handleProfileSave);
    server.on("/api/profile/del", HTTP_POST, handleProfileDel);
    server.onNotFound(handleNotFound);
    server.begin();

    xTaskCreate(moonTask, "moon", 6144, NULL, 1, NULL);

    esp_task_wdt_init(20, true);
    esp_task_wdt_add(NULL);

    lastCtrlMs = millis();
    lastLedMs = 0;
    winStart = millis();
}

void loop() {
    esp_task_wdt_reset();

    server.handleClient();
    networkTick();
    controlTick();
    updateLeds(millis());

    const uint32_t now = millis();
    mqttEnsure(now);
    if (mqtt.connected() && now - lastMqttPub > 5000) {
        lastMqttPub = now;
        mqttPublishState();
    }

    if (rebootPending && now >= rebootAt) {
        ledcWrite(CH_HEATER, 0);
        ledcWrite(CH_FAN, 0);
        ESP.restart();
    }

    // Samoocena po 60 s: firmware uznany za stabilny -> zerowanie licznika bootow
    static bool healthy = false;
    if (!healthy && now > 60000UL) {
        healthy = true;
        Preferences p;
        p.begin("k2chamber", false);
        p.putUChar("boots", 0);
        p.end();
        esp_ota_mark_app_valid_cancel_rollback();
        logAdd(LOG_INFO, "Firmware stabilny 60 s - rollback odwolany");
    }

    static uint32_t lastSer = 0;
    if (now - lastSer >= 10000) {
        lastSer = now;
        Serial.printf("T=%.1f set=%.1f pwr=%.0f fan=%u heat=%d alarm=%d ip=%s rssi=%d\n",
                      jnum(tempCtrl), cfg.setpoint, powerPct, fanDuty,
                      heatEnabled ? 1 : 0, alarmTripped ? 1 : 0,
                      (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString()
                                                     : WiFi.softAPIP().toString()).c_str(),
                      WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0);
    }

    delay(2);
}
