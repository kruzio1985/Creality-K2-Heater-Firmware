#pragma once
#include <Arduino.h>

#define FW_VERSION "1.0.0"

// --- Piny -------------------------------------------------------------------
// Dwa warianty plytek, wspolny kod. Wybor: env esp32c3 / esp32s3.
// Na ESP32-S3 piny 0, 3, 45, 46 sa strappingowe - GPIO0 NIE MOZE sterowac
// grzalka (przyciagniete do GND przy resecie = tryb download).
#if defined(BOARD_S3)
#define BOARD_LABEL  "ESP32-S3"
#define PIN_HEATER   4   // PWM grzalki 50 Hz -> LR7843
#define PIN_FAN      5   // PWM dmuchawy 25 kHz -> HW-517
#define PIN_ALERT    6   // wejscie ALERT z KAmodTEM (active LOW)
#define PIN_SDA      8
#define PIN_SCL      9
#define PIN_ONEWIRE  10  // DS18B20 - wylot nagrzewnicy
#define PIN_DS_CH    12  // DS18B20 - czujnik wewnetrzny komory (druga magistrala)
#define PIN_LED      11  // WS2812B DIN przez 330 R
#else
#define BOARD_LABEL  "ESP32-C3"
#define PIN_HEATER   0   // PWM grzalki 50 Hz -> LR7843 (rownolegle ALERT MCP9801)
#define PIN_FAN      1   // PWM dmuchawy 25 kHz -> HW-517
#define PIN_ALERT    3   // wejscie ALERT z KAmodTEM (active LOW)
#define PIN_SDA      4
#define PIN_SCL      5
#define PIN_ONEWIRE  6   // DS18B20 - wylot nagrzewnicy
#define PIN_DS_CH    10  // DS18B20 - czujnik wewnetrzny komory (druga magistrala)
#define PIN_LED      7   // WS2812B DIN przez 330 R
#endif

#define LED_COUNT    4

// --- PWM --------------------------------------------------------------------
#define CH_HEATER       0
#define CH_FAN          1
#define HEATER_PWM_FREQ 1000      // 50 Hz @8 bit jest nieosiagalne na C3 (LEDC div)
#define HEATER_PWM_RES  10
#define HEATER_DUTY_MAX 1023
#define FAN_PWM_FREQ    1000     // 2-przewodowa dmuchawa: 25 kHz filtrowal wewn. kondensator (fan zawsze 100%); 1 kHz dziala
#define FAN_PWM_RES     8
#define HEATER_WINDOW_MS 2000UL   // okno czasowo-proporcjonalne
// --- Nastawy domyslne -------------------------------------------------------
#define TEMP_MIN        20.0f
#define TEMP_MAX        60.0f
#define TEMP_DEFAULT    50.0f
#define FAN_PWM_DEFAULT 180       // ~70 %; minimalny nawiew przy grzaniu to 100
#define FAN_MIN_RUNNING 100
#define FAN_COOLDOWN_MS 90000UL   // wybieg chlodzacy po wylaczeniu grzalki
#define OVERSHOOT_GUARD 1.0f      // histereza: powyzej set+1 grzalka OFF

// --- PID --------------------------------------------------------------------
#define PID_KP 6.0f
#define PID_KI 0.08f
#define PID_KD 40.0f
#define PID_MAX_DUTY  100.0f   // limit mocy grzalki [%] - np. 80 dla slabszego zasilacza
#define RAMP_C_PER_MIN 1.5f    // ograniczenie szybkosci narastania nastawy
#define POWER_SLEW_PCT_PER_S 5.0f  // narastanie mocy grzalki 0->100% w 20 s (spadek natychmiast)
#define FAN_RAMP_T0     30.0f  // komora grzalki: fanMin
#define FAN_RAMP_T1     55.0f  // komora grzalki: fanMax
#define PID_DEADBAND   0.3f    // martwa strefa - brak "pompowania" przy nastawie

// --- Dmuchawa ---------------------------------------------------------------
#define FAN_PRERUN_MS   3000UL   // nawiew musi dzialac tyle przed grzaniem
#define FAN_MIN_CONFIRM 10       // min. PWM potwierdzajacy nawiew
#define FAN_START_PWM   240      // min. PWM przy ktorym 2-przewodowa dmuchawa faktycznie sie kreci (test: 240/255)

// --- Safety -----------------------------------------------------------------
#define SAFETY_MAX_TEMP      60.0f
#define SAFETY_DIVERGENCE     5.0f
#define SAFETY_NO_RISE_MS     600000UL   // 10 min
#define SAFETY_NO_RISE_MIN    2.0f
#define SAFETY_RISE_FAST       3.0f      // C/min - zbyt szybki wzrost
#define SAFETY_POSTHEAT_RISE   1.5f      // wzrost po wylaczeniu grzalki
#define SAFETY_POSTHEAT_MS     600000UL
#define SENSOR_STUCK_MS        300000UL  // DS18B20 bez zmiany przy grzaniu
#define I2C_ERR_LIMIT          10        // kolejne bledy I2C = czujnik utracony
#define SENSOR_MIN_VALID     -10.0f
#define SENSOR_MAX_VALID     125.0f
#define OUTLET_MAX_C          70.0f      // max temp. powietrza na wylocie nagrzewnicy
#define OUTLET_DERATE_C       66.0f      // powyzej - ograniczenie mocy grzalki
#define OUTLET_ASSIGN_DT       3.0f      // roznica C do rozpoznania czujnika wylotu
#define OUTLET_FLOW_MIN_DT     2.0f      // oczekiwany przyrost na wylocie przy 80 % mocy
#define OUTLET_FLOW_MS       90000UL     // czas na potwierdzenie przeplywu

// --- INA226 (0x40): grzalka + napiecie zasilacza, bocznik R002 = 2 mOhm ------
#define INA226_ADDR       0x40
#define INA226_SHUNT      0.002f  // R002 na plytce modulu (odczyt zgadza sie z cegami: 6,88 vs 6,7 A)
// --- INA219 (0x41, A0=VS): dmuchawa, wbudowany bocznik 0.1 Ohm (do +-3,2 A) -
#define INA219_ADDR       0x41
#define INA219_SHUNT      0.100f
#define HEATER_MIN_A      0.3f    // ponizej = przerwa w obwodzie grzalki
#define HEATER_MAX_A     13.0f    // powyzej = zwarcie / uszkodzony MOSFET
#define FAN_MIN_A         0.02f   // ponizej = dmuchawa nie pobiera pradu
#define SUPPLY_MIN_V     10.5f    // zapadniecie zasilacza

// --- Siec / OTA -------------------------------------------------------------
#define AP_SSID      "K2-Komora"
#define AP_PASS      "k2heater"
#define OTA_HOSTNAME "k2-komora"
#define OTA_PASSWORD "k2chamber"      // zmien, jesli siec nie jest zaufana

// Domyslne dane sieci (nadpisywane z NVS / strony WWW).
// Puste SSID = pierwszy start w trybie AP (K2-Komora / k2heater), konfiguracja przez WWW.
#define WIFI_SSID_DEFAULT  ""
#define WIFI_PASS_DEFAULT  ""
#define NET_STATIC_DEFAULT 0
#define NET_IP_DEFAULT     ""
#define NET_GW_DEFAULT     ""
#define NET_MASK_DEFAULT   "255.255.255.0"

// --- Moonraker (drukarka K2, tylko odczyt) - puste = wylaczone ------------
#define MOON_HOST_DEFAULT ""
#define MOON_PORT_DEFAULT 7125
#define MOON_AUTO_TEMP    50.0f

// --- MQTT / Home Assistant (puste = wylaczone) ------------------------------
#define MQTT_HOST_DEFAULT  ""
#define MQTT_PORT_DEFAULT  1883
#define MQTT_TOPIC_DEFAULT "k2chamber"
