#pragma once
#include <Arduino.h>
#include "config.h"

enum SafetyFault : uint8_t {
    FAULT_NONE = 0,
    FAULT_OVERTEMP,
    FAULT_DIVERGENCE,
    FAULT_NO_RISE,
    FAULT_SENSOR,
    FAULT_ALERT_PIN,
    FAULT_FAN,
    FAULT_RISE_FAST,
    FAULT_POSTHEAT,
    FAULT_HEATER,
    FAULT_UNDERVOLT,
    FAULT_OUTLET,
};

// Blokady bezpieczenstwa. Pierwszy fault jest zatrzaskiwany do resetu.
class SafetyMonitor {
public:
    void begin() {
        fault_ = FAULT_NONE;
        tripped_ = false;
        refTemp_ = NAN;
        refMs_ = 0;
        fastRef_ = NAN;
        fastMs_ = 0;
        postRef_ = NAN;
        postMs_ = 0;
        wasHeating_ = false;
    }

    void clear() { begin(); }
    void forceFault(SafetyFault f) { if (!tripped_) trip(f); }
    bool tripped() const { return tripped_; }
    SafetyFault fault() const { return fault_; }

    const char* text() const {
        switch (fault_) {
            case FAULT_OVERTEMP:   return "Przegrzanie >= 60 C";
            case FAULT_DIVERGENCE: return "Rozjazd czujnikow > 5 C";
            case FAULT_NO_RISE:    return "Brak wzrostu temp. w 10 min";
            case FAULT_SENSOR:     return "Blad czujnika temperatury";
            case FAULT_ALERT_PIN:  return "ALERT sprzetowy (MCP9801)";
            case FAULT_FAN:        return "Brak nawiewu przy grzaniu";
            case FAULT_RISE_FAST:  return "Zbyt szybki wzrost temperatury";
            case FAULT_POSTHEAT:   return "Temperatura rosnie po wylaczeniu grzalki";
            case FAULT_HEATER:     return "Blad obwodu grzalki (prad)";
            case FAULT_UNDERVOLT:  return "Zapadniecie napiecia zasilania";
            case FAULT_OUTLET:     return "Za gorący wylot nagrzewnicy / brak przeplywu";
            default:               return "OK";
        }
    }

    // t1/t2 - odczyty czujnikow, ok1/ok2 - poprawnosc odczytu,
    // powerPct - wypelnienie PID, heating - grzalka realnie grzeje,
    // alertLow - ALERT z MCP9801, fanDuty - aktualne PWM dmuchawy.
    void update(float t1, bool ok1, float t2, bool ok2,
                float powerPct, bool heating, bool alertLow, uint8_t fanDuty,
                float limitC, bool steady) {
        if (tripped_) return;

        if (alertLow) return trip(FAULT_ALERT_PIN);
        if (!ok1 && !ok2) return trip(FAULT_SENSOR);
        if (ok1 && (t1 < SENSOR_MIN_VALID || t1 > SENSOR_MAX_VALID)) return trip(FAULT_SENSOR);
        if (ok2 && (t2 < SENSOR_MIN_VALID || t2 > SENSOR_MAX_VALID)) return trip(FAULT_SENSOR);

        const float t = ok1 ? t1 : t2;
        const uint32_t now = millis();

        if (t >= limitC) { limitUsed_ = limitC; return trip(FAULT_OVERTEMP); }
        if (steady && ok1 && ok2 && fabsf(t1 - t2) > SAFETY_DIVERGENCE) return trip(FAULT_DIVERGENCE);

        // Grzanie bez nawiewu jest niedopuszczalne (termika PTC).
        if (heating && fanDuty < FAN_MIN_CONFIRM) return trip(FAULT_FAN);

        // Brak wzrostu przy 100 % mocy przez 10 min -> blad grzalki/czujnika.
        if (heating && powerPct >= 95.0f) {
            if (isnan(refTemp_) || (t - refTemp_) >= SAFETY_NO_RISE_MIN) {
                refTemp_ = t;
                refMs_ = now;
            } else if (now - refMs_ > SAFETY_NO_RISE_MS) {
                return trip(FAULT_NO_RISE);
            }
        } else {
            refTemp_ = t;
            refMs_ = now;
        }

        // Zbyt szybki wzrost (uszkodzony czujnik / utrata kontroli): > 3 C/min.
        if (heating) {
            if (isnan(fastRef_)) {
                fastRef_ = t;
                fastMs_ = now;
            } else if (now - fastMs_ > 60000UL) {
                const float rate = (t - fastRef_) * 60000.0f / (float)(now - fastMs_);
                if (rate > SAFETY_RISE_FAST) return trip(FAULT_RISE_FAST);
                fastRef_ = t;
                fastMs_ = now;
            }
        } else {
            fastRef_ = t;
            fastMs_ = now;
        }

        // Wzrost temperatury po wylaczeniu grzalki (zespawany MOSFET / plonaca grzalka).
        if (wasHeating_ && !heating) {
            postRef_ = t;
            postMs_ = now;
        }
        wasHeating_ = heating;
        if (!heating && !isnan(postRef_)) {
            if (t - postRef_ > SAFETY_POSTHEAT_RISE && (now - postMs_) < SAFETY_POSTHEAT_MS)
                return trip(FAULT_POSTHEAT);
            if ((now - postMs_) >= SAFETY_POSTHEAT_MS) postRef_ = NAN;
        }
    }

private:
    void trip(SafetyFault f) {
        fault_ = f;
        tripped_ = true;
    }

    SafetyFault fault_ = FAULT_NONE;
    bool tripped_ = false;
    float limitUsed_ = SAFETY_MAX_TEMP;
    float refTemp_ = NAN;
    uint32_t refMs_ = 0;
    float fastRef_ = NAN;
    uint32_t fastMs_ = 0;
    float postRef_ = NAN;
    uint32_t postMs_ = 0;
    bool wasHeating_ = false;
};
