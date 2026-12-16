# K2-Chamber - moduł Klippera sterujący grzałką komory przez HTTP (ESP32-C3).
#
# Instalacja:
#   1. skopiuj ten plik do ~/klipper/klippy/extras/k2_chamber.py
#   2. dodaj do printer.cfg:
#          [k2_chamber]
#          url: http://192.168.1.150
#   3. FIRMWARE_RESTART
#
# Komendy: CHAMBER_ON [TEMP=], CHAMBER_OFF, CHAMBER_SET TEMP=, CHAMBER_STATUS,
#          M141 S<temp>, M191 S<temp>
#
# Uwaga: polecenia wysyłają żądanie w tle (osobny wątek), więc nie blokują
# ruchu osi. CHAMBER_STATUS czyta stan synchronicznie (timeout 2 s).

import json
import logging
import threading
import time
import urllib.parse
import urllib.request

TEMP_MIN = 20.0
TEMP_MAX = 60.0


class K2Chamber:
    def __init__(self, config):
        self.printer = config.get_printer()
        self.url = config.get('url', 'http://192.168.1.150').rstrip('/')
        self.timeout = config.getfloat('timeout', 2.0, above=0.0)
        self.default_temp = config.getfloat(
            'default_temp', 50.0, minval=TEMP_MIN, maxval=TEMP_MAX)
        self.gcode = self.printer.lookup_object('gcode')
        self.reactor = self.printer.get_reactor()
        self._cache = None
        self._cache_time = 0.0

        self.gcode.register_command(
            'CHAMBER_ON', self.cmd_CHAMBER_ON,
            desc="Włącza grzałkę komory (CHAMBER_ON [TEMP=50])")
        self.gcode.register_command(
            'CHAMBER_OFF', self.cmd_CHAMBER_OFF,
            desc="Wyłącza grzałkę komory (dmuchawa pracuje jeszcze 90 s)")
        self.gcode.register_command(
            'CHAMBER_SET', self.cmd_CHAMBER_SET,
            desc="Ustawia temperaturę komory (CHAMBER_SET TEMP=50)")
        self.gcode.register_command(
            'CHAMBER_STATUS', self.cmd_CHAMBER_STATUS,
            desc="Pokazuje stan sterownika komory")
        self.gcode.register_command(
            'CHAMBER_PRESET', self.cmd_CHAMBER_PRESET,
            desc="Profil filamentu: CHAMBER_PRESET NAME=ABS|ASA|PETG|PLA|OFF")
        self.gcode.register_command(
            'CHAMBER_WAIT', self.cmd_CHAMBER_WAIT,
            desc="Czeka na osiągnięcie temperatury komory (CHAMBER_WAIT TEMP=50)")
        self.gcode.register_command('M141', self.cmd_M141,
                                    desc="M141 S<temp> - ustaw temperaturę komory")
        self.gcode.register_command('M191', self.cmd_M191,
                                    desc="M191 S<temp> - ustaw i włącz grzanie komory")

    # -- transport ---------------------------------------------------------
    def _request(self, path):
        try:
            with urllib.request.urlopen(self.url + path, timeout=self.timeout) as resp:
                return resp.read().decode('utf-8', 'replace')
        except Exception as exc:  # noqa: BLE001 - logujemy i jedziemy dalej
            logging.warning("k2_chamber: %s -> %s", path, exc)
            return None

    def _send_async(self, paths):
        def worker():
            for path in paths:
                self._request(path)
        threading.Thread(target=worker, daemon=True).start()

    def _turn_on(self, temp):
        self._send_async([
            '/api/set?temp=%.1f' % temp,
            '/api/heater?on=1',
        ])

    def _turn_off(self):
        self._send_async(['/api/heater?on=0'])

    def _status(self):
        now = time.monotonic()
        if self._cache is not None and now - self._cache_time < 3.0:
            return self._cache
        raw = self._request('/api/status')
        if not raw:
            return None
        try:
            self._cache = json.loads(raw)
            self._cache_time = now
        except ValueError:
            return None
        return self._cache

    # -- komendy -----------------------------------------------------------
    def cmd_CHAMBER_ON(self, gcmd):
        temp = gcmd.get_float('TEMP', self.default_temp, minval=TEMP_MIN, maxval=TEMP_MAX)
        self._turn_on(temp)
        gcmd.respond_info("Komora: grzanie do %.0f C" % temp)

    def cmd_CHAMBER_OFF(self, gcmd):
        self._turn_off()
        gcmd.respond_info("Komora: grzałka OFF")

    def cmd_CHAMBER_SET(self, gcmd):
        temp = gcmd.get_float('TEMP', self.default_temp, minval=TEMP_MIN, maxval=TEMP_MAX)
        self._send_async(['/api/set?temp=%.1f' % temp])
        gcmd.respond_info("Komora: nastawa %.0f C" % temp)

    def cmd_CHAMBER_STATUS(self, gcmd):
        st = self._status()
        if not st:
            gcmd.respond_info("Komora: brak łączności z %s" % self.url)
            return
        gcmd.respond_info(
            "Komora: temp %.1f C (nastawa %.0f C), grzałka %s, moc %.0f%%, "
            "dmuchawa %s, %s" % (
                st.get('temp', 0.0), st.get('set', 0.0),
                'ON' if st.get('enabled') else 'OFF', st.get('pwr', 0.0),
                st.get('fan', 0), 'ALARM: ' + str(st.get('fault')) if st.get('alarm') else 'OK'))

    def cmd_CHAMBER_PRESET(self, gcmd):
        name = gcmd.get('NAME', 'ABS').strip().upper()
        raw = self._request('/api/preset?name=' + urllib.parse.quote(name))
        if raw and '"ok":1' in raw:
            gcmd.respond_info("Komora: profil %s aktywny" % name)
        else:
            gcmd.respond_info("Komora: profil %s odrzucony (%s)"
                              % (name, (raw or 'brak łączności').strip()))

    def cmd_CHAMBER_WAIT(self, gcmd):
        target = gcmd.get_float('TEMP', self.default_temp, minval=TEMP_MIN, maxval=TEMP_MAX)
        tol = gcmd.get_float('TOL', 1.0, minval=0.1)
        timeout = gcmd.get_float('TIMEOUT', 1800.0, above=0.0)
        self._turn_on(target)
        deadline = self.reactor.monotonic() + timeout
        while self.reactor.monotonic() < deadline:
            st = self._status()
            if st and st.get('alarm'):
                gcmd.respond_info("Komora: ALARM - %s" % st.get('fault'))
                return
            if st and float(st.get('temp', 0.0)) >= target - tol:
                gcmd.respond_info("Komora: osiągnięto %.1f C (nastawa %.0f C)"
                                  % (st.get('temp', 0.0), target))
                return
            self.reactor.pause(self.reactor.monotonic() + 5.0)
        gcmd.respond_info("Komora: timeout oczekiwania na %.0f C" % target)

    def cmd_M141(self, gcmd):
        temp = gcmd.get_float('S', self.default_temp)
        if temp <= 0:
            self._turn_off()
            return
        temp = min(max(temp, TEMP_MIN), TEMP_MAX)
        self._turn_on(temp)

    def cmd_M191(self, gcmd):
        temp = gcmd.get_float('S', self.default_temp)
        if temp <= 0:
            self._turn_off()
            return
        temp = min(max(temp, TEMP_MIN), TEMP_MAX)
        self._turn_on(temp)
        gcmd.respond_info("Komora: M191 %.0f C (bez czekania na osiągnięcie)" % temp)


def load_config(config):
    return K2Chamber(config)
