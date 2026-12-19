# K2-Komora-Heater

Sterownik grzałki komory dla **Creality K2** — druk **ABS / ASA** w komorze 45–55 °C.
ESP32-C3 Mini + grzałka PTC 12 V + dmuchawa 5015 + KAmodTEM (MCP9801) + 2× DS18B20 +
INA226 / INA219 + pasek WS2812B. Panel WWW (PL / EN), REST API, MQTT / Home Assistant,
makra Klippera, odczyt Moonrakera. Bez chmury, bez konta.

![Panel sterowania WWW](docs/panel-www.png)

## Funkcje

- **Regulacja PID** (Kp 6,0 / Ki 0,08 / Kd 40), wyjście czasowo-proporcjonalne: okno 2 s,
  rampa nastawy 1,5 °C/min, martwa strefa 0,3 °C, anty-windup, limit mocy.
- **Profile filamentu** (per materiał, zapisywane w NVS): nastawa, limit mocy %, dmuchawa
  min/max, czas wybiegu, limit czasu nagrzewania, limit bezpieczeństwa:

| profil | nastawa | grzałka |
|---|---|---|
| PLA | 28 °C | OFF |
| PETG | 33 °C | OFF |
| ABS | 50 °C | ON |
| ASA | 52 °C | ON |

  Plus do 6 profili własnych definiowanych w WWW / API.
- **Dmuchawa**: PWM 1 kHz (przy 25 kHz 2-przewodowa dmuchawa filtruje PWM i zawsze chodzi 100 %),
  start od 240/255 (`FAN_START_PWM`), obroty wg temperatury komory grzałki (30 °C → 240,
  55 °C → 255), pre-run przed grzałką, wybieg 90 s (255), 100 % przy alarmie.
- **PID**: okno czasowo-proporcjonalne 2 s, narastanie mocy 5 %/s (`POWER_SLEW_PCT_PER_S`),
  spadek natychmiast, martwa strefa 0,3 °C. **Tryb testowy**: `POST /api/heater?on=1&pwr=NN`
  (stała moc 0–100 %, bez PID; karta „Moc ręczna" w WWW).
- **Zabezpieczenia**: ≥ 60 °C (blokada do resetu), rozjazd czujników > 5 °C, brak wzrostu
  temperatury w 10 min, ALERT sprzętowy z MCP9801, brak nawiewu, zbyt szybki wzrost (> 3 °C/min),
  wzrost po wyłączeniu grzałki, błąd prądu grzałki (INA226 < 0,3 A / > 13 A), niskie napięcie
  zasilania (< 10,5 V — ostrzeżenie w logu), za gorąca komora grzałki (≥ 70 °C, redukcja > 66 °C),
  brak przepływu.
- **Watchdog 20 s**, start po resecie zawsze z grzałką OFF, **rollback OTA** po 3 nieudanych startach.
- **Pomiar prądu i napięcia**: INA226 (0x40, bocznik 2 mΩ — grzałka + zasilacz) i INA219
  (0x41 — dmuchawa).
- **Moonraker**: odczyt stanu druku, temperatur dyszy / stołu, postępu i materiału
  (`filament_rack` — kody Creality mapowane na nazwy), opcjonalne auto ON/OFF grzałki.
- **OTA**: ArduinoOTA port 3232 (hasło w `src/config.h`).
- **Log zdarzeń** (48 wpisów) + diagnostyka w WWW.
- **Pasek LED WS2812B**: niebieska < 30 °C, 1/2/3 zielone 30–39 / 40–47 / 48–55 °C,
  4 pomarańczowe 56–59 °C, 4 migające czerwone — alarm.

## Panel WWW (PL / EN)

Menu boczne, 6 zakładek, działa na PC i telefonie, motyw jasny/ciemny, przełącznik języka
**EN/PL** na dole menu. Odświeżanie co 2 s.

| zakładka | zawartość |
|---|---|
| **Pulpit** | duży odczyt temperatury komory + opis czujnika, nastawa, moc grzałki %, paski, temperatury czujników (KAmodTEM, DS18B20 ×2), dmuchawa, max; bezpieczeństwo (lista kontroli), ostatnie zdarzenia, karta „Drukarka K2 (Moonraker)" |
| **Sterowanie** | profile filamentu (wybór + parametry), profile własne (zapis / usuwanie), nastawa temperatury 20–60 °C, dmuchawa PWM 0–255 + tryb auto |
| **Logi** | log zdarzeń: czas, poziom (INFO / WARN / BŁĄD), opis; odśwież / wyczyść / pobierz JSON |
| **Pomiary** | napięcie zasilacza, prąd i moc grzałki (INA226 0x40), prąd i napięcie dmuchawy (INA219 0x41) |
| **Sieć** | WiFi (SSID, hasło, stały IP/brama/maska), MQTT / Home Assistant, Moonraker (host, port, auto ON/OFF, nastawa auto) |
| **Diagnostyka** | firmware, płytka, uptime, starty od OTA, powód resetu, partycja, RAM, PWM Hz, adresy I²C, prądy, temperatury, ostatni alarm; restart, reset alarmu, reset konfiguracji, skan WiFi |

## Sprzęt

| element | uwagi |
|---|---|
| ESP32-C3 Mini (CH340) | 4 MB flash; piny: GPIO0 grzałka PWM, GPIO1 dmuchawa PWM, GPIO3 ALERT, GPIO4/5 I²C, GPIO6 OneWire zewn., GPIO10 OneWire komora grzałki, GPIO7 LED |
| Przetwornica Mini560 | 12 V → 5 V dla ESP |
| Moduł MOSFET grzałki | LR7843, + / − / LOAD, GND / PWM |
| Moduł MOSFET dmuchawy | HW-517 (kieszeń boczna obok dmuchawy) |
| Grzałka PTC | 12 V, 3 elementy, ~58–80 W realnie, samoregulacja ~68 °C |
| Dmuchawa | 5015, 12 V, 2 przewody + dioda 1N5822 |
| KAmodTEM | MCP9801, I²C 0x48, AL → GPIO3, zasilanie **3,3 V** |
| DS18B20 × 2 | GPIO10 — wnętrze komory grzałki; GPIO6 — zewnętrzny (otoczenie); 2 moduły OneWire z rezystorem 4,7 kΩ |
| INA226 | 0x40, bocznik R002 = 2 mΩ |
| INA219 | 0x41 (A0 → VS), wbudowany bocznik 0,1 Ω |
| Bezpiecznik | 20 mm szklany 15 A zwłoczny w wkręcanej oprawce (dobudówka) |
| Bezpiecznik termiczny | w szeregu przed grzałką, w obudowie głównej |
| KSD9700 80 °C | w szeregu w linii bramki MOSFET grzałki (sygnał PWM, nie tor 10 A) |
| Zasilacz | 12 V, min. 20 A |

### Obudowy

- **Obudowa główna** (ASA/ABS): komora nagrzewnicy (dmuchawa + grzałka + bezpiecznik termiczny)
  i komora elektroniki (ESP32-C3 Mini, 2 moduły OneWire, Mini560, moduł MOSFET grzałki, złącza);
  z boku wolna kieszeń na moduł MOSFET dmuchawy (po prawej stronie dmuchawy).
- **Dobudówka** (PETG, na górze obudowy głównej): wydzielona komora KAmodTEM z wymianą powietrza
  z komorą drukarki, INA226, INA219, bezpiecznik 20 mm, WAGO na +12 V.
- Pliki STL obudów: **3Dmodelworld** (link do uzupełnienia).

## Dokumentacja do pobrania

- [Instrukcja budowy i montażu — PL (PDF)](docs/instrukcja-montazu-PL.pdf)
- [Build & Installation Guide — EN (PDF)](docs/installation-guide-EN.pdf)

## Szybki start

```powershell
pio run -e esp32c3mini -t upload                    # pierwsze wgranie: płyta z CH340 (COM)
pio run -e esp32c3 -t upload                        # wariant USB-CDC (Super Mini)
pio run -e esp32c3mini-ota -t upload --upload-port <IP>   # kolejne aktualizacje OTA
```

1. Pierwszy start bez zapisanej sieci tworzy AP **K2-Komora** (hasło `k2heater`).
2. Wejdź na `http://192.168.4.1` → **Sieć** → wpisz SSID / hasło WiFi (2,4 GHz), opcjonalnie
   stały IP, MQTT, host Moonrakera → **Zapisz i uruchom ponownie**.
3. Ustaw stały adres IP na routerze (rezerwacja DHCP) — wygodniej dla Klippera.

## API HTTP

| metoda | ścieżka | opis |
|---|---|---|
| GET | `/api/status` | pełny stan (temperatury, nastawa, moc, dmuchawa, alarm, INA, Moonraker) |
| POST/GET | `/api/set?temp=50` | nastawa 20–60 °C |
| POST/GET | `/api/heater?on=1` | grzałka ON/OFF (0/1) |
| POST/GET | `/api/fan?pwm=180&auto=1` | PWM dmuchawy 0–255, tryb auto |
| POST | `/api/reset` | kasowanie alarmu (odrzucane przy ≥ 60 °C / ALERT) |
| GET | `/api/presets` | lista profili (fabryczne + własne) |
| POST/GET | `/api/preset?name=ASA` | aktywuje profil (`PLA/PETG/ABS/ASA/OFF`) |
| GET/POST | `/api/profile` | podgląd / zapis profilu własnego (`name,temp,maxduty,fanmin,fanmax,cooldown,maxheat,safety,heat`) |
| POST | `/api/profile/del?name=X` | usuwa profil własny |
| GET/POST | `/api/config` | WiFi, IP, MQTT, Moonraker (POST restartuje) |
| GET | `/api/diag` | heap, starty, powód resetu, partycja, PWM, adresy I²C |
| GET | `/api/log`, POST `/api/log/clear` | log zdarzeń |
| GET | `/api/scan` | asynchroniczny skan WiFi 2,4 GHz |
| POST | `/api/restart`, `/api/nvreset` | restart / reset konfiguracji (tryb AP) |

Przykład:

```powershell
curl -X POST "http://<IP>/api/set?temp=50"
curl -X POST "http://<IP>/api/heater?on=1"
curl "http://<IP>/api/status"
```

## Klipper (K2)

Wariant zalecany — moduł HTTP bez zależności (`gcode_shell_command` niepotrzebny):

```bash
scp klipper/k2_chamber.py root@<IP-K2>:~/klipper/klippy/extras/
# w printer.cfg:  [include k2_chamber.cfg]   (albo wklej [k2_chamber] z url: http://<IP-ESP>)
```

Komendy: `CHAMBER_ON [TEMP=50]`, `CHAMBER_OFF`, `CHAMBER_SET TEMP=55`,
`CHAMBER_PRESET NAME=ASA`, `CHAMBER_WAIT TEMP=50`, `CHAMBER_STATUS`, `M141 S50`, `M191 S50`
(makra `CHAMBER_ABS`, `CHAMBER_ASA`, `CHAMBER_PETG`, `CHAMBER_PLA` w `klipper/k2_chamber.cfg`).
Wariant przez `gcode_shell_command` / curl: `klipper/k2_chamber_shell.cfg`.

W Creality Print: w G-code początkowym/końcowym filamentu `CHAMBER_ON TEMP=50` / `CHAMBER_OFF`
albo auto: Sieć → Moonraker → „Auto: grzałka ON przy starcie druku i stole ≥ 90 °C".

## MQTT / Home Assistant

Po wpisaniu brokera (prefix `k2chamber`) urządzenie publikuje discovery: `climate.k2chamber`,
`sensor.k2chamber_temp`, `sensor.k2chamber_power` / `_watt` / `_volt`, `number.k2chamber_fan`.
Tematy: `k2chamber/state`, `/temp`, `/set`, `/heater`, `/fan`, `/power`, `/watt`, `/volt`, `/status`;
komendy: `/heater/set` (`ON`/`OFF`), `/set/set`, `/fan/set`, `/preset/set`.

## Bezpieczeństwo

- Start po resecie zawsze z grzałką OFF; stan ON nie jest zapisywany.
- ≥ 60 °C → grzałka OFF, dmuchawa 100 %, blokada do resetu.
- KSD9700 80 °C w linii bramki odcina MOSFET sprzętowo (także przy zawieszonym ESP).
- Bezpiecznik termiczny w szeregu przed grzałką i bezpiecznik 15 A — jedyne zabezpieczenia
  działające przy całkowitej awarii ESP; programowy limit 60 °C ich nie zastępuje.
- Grzałka pracuje z kluczem dolnym — na jej plusie jest +12 V także przy wyłączonym PWM.
- Zmień domyślne hasła (`AP_PASS`, `OTA_PASSWORD` w `src/config.h`).

## Ograniczenia

- Grzałka PTC 12 V realnie 58–80 W (R 1,8–2,5 Ω) → komora zwykle osiąga 45–50 °C
  (z dogrzewaniem od stołu 52–55 °C); nastawa 60 °C jest nieosiągalna — firmware wykrywa
  i pokazuje realny limit grzałki.
- ESP32-C3: tylko 2,4 GHz; GPIO 2 / 8 / 9 to piny strappingowe — nie używać.

## Struktura

```
platformio.ini            env: esp32c3, esp32c3mini, esp32c3-ota, esp32s3, esp32s3-ota
src/config.h              piny, progi, PID, safety, INA, domyślne (czyste) ustawienia
src/pid.h                 PID z anty-windup
src/safety.h              monitor zabezpieczeń (12 kodów błędów)
src/webui.h               panel SPA PL / EN (menu boczne, 6 zakładek)
src/main.cpp              logika, czujniki, PWM, LED, WWW, MQTT, Moonraker, OTA, profile
klipper/k2_chamber.py     moduł Klippera (HTTP)
klipper/k2_chamber.cfg    [k2_chamber] + makra
klipper/k2_chamber_shell.cfg  wariant gcode_shell_command
docs/                     PDF PL / EN, źródła HTML, schematy, zrzut panelu
```

## Licencja / License

**Użycie prywatne — dozwolone.** Możesz używać, kopiować, modyfikować i udostępniać projekt
(firmware, dokumentację, schematy) do celów prywatnych, hobbystycznych i edukacyjnych —
z podaniem autora (kruzio1985) i linku do tego repozytorium oraz z zachowaniem informacji
o licencji.

**Użycie komercyjne — ZABRONIONE.** Sprzedaż, produkcja i sprzedaż urządzeń, użycie w firmie,
świadczenie usługi lub czerpanie zysku wymaga uprzedniej pisemnej zgody autora.
Modyfikacje (utwory zależne) mogą być rozpowszechniane tylko na tych samych zasadach.

Pełny tekst: [LICENSE](LICENSE).

*Private, personal, hobby and educational use is allowed (attribution + keep this notice).
**Commercial use is prohibited** without the author's prior written permission.
The project is provided „AS IS" — the device switches a 12 V PTC heater at 10–11 A;
use at your own risk.*

---

## English summary

K2 chamber heater controller (Creality K2, ABS/ASA): ESP32-C3 Mini, 12 V PTC heater via LR7843
low-side MOSFET, 5015 blower via HW-517 (1 kHz PWM, 240–255 speed curve by heater-chamber
temperature, pre-run, 90 s cooldown), PID with 2 s time-proportional window and 5 %/s slew,
manual test power API, KAmodTEM (MCP9801) control sensor, 2× DS18B20 (heater chamber + outside),
INA226 (heater/supply) + INA219 (fan), WS2812B status LED, OTA with rollback, MQTT/Home Assistant,
Klipper module (`CHAMBER_ON/OFF/SET/PRESET/WAIT/STATUS`, M141/M191), optional Moonraker polling.
Web UI with Polish/English switch. See `docs/installation-guide-EN.pdf` for the full build guide.
