#pragma once
#include <Arduino.h>

// Strona SPA: menu boczne + zakladki (Pulpit / Sterowanie / Logi / Siec /
// Diagnostyka). Dane przez /api/status (2 s), /api/diag, /api/log. Responsywna.
static const char PAGE_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html><html lang="pl"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>Komora K2</title>
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'%3E%3Crect width='24' height='24' rx='6' fill='%230f1218'/%3E%3Cpath d='M12 5c3 4 4 6 4 8a4 4 0 0 1-8 0c0-2 1-4 4-8z' fill='%23ff6b4a'/%3E%3C/svg%3E">
<style>
:root{--bg:#0f1218;--side:#151923;--card:#1b202c;--card2:#1f2533;--line:#2a3040;--txt:#e6e9f0;--dim:#8b93a7;--acc:#4f9cf9;--acc2:#7a5af8;--ok:#3ddc84;--bad:#ff6b6b;--warn:#f5b84d;--heat:#ff6b4a;--sh:0 10px 30px rgba(0,0,0,.25)}
[data-theme=light]{--bg:#f2f5fa;--side:#eef1f6;--card:#fff;--card2:#f6f8fc;--line:#dbe0ea;--txt:#1b2230;--dim:#667089;--acc:#2f6fd6;--acc2:#6b46e5;--ok:#1d9d5c;--bad:#d94444;--warn:#c78a1d;--heat:#e0522f;--sh:0 8px 24px rgba(30,50,90,.08)}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--txt);font-family:'Segoe UI',system-ui,-apple-system,Roboto,sans-serif;line-height:1.45;transition:background .25s,color .25s;-webkit-tap-highlight-color:transparent}
#side{position:fixed;left:0;top:0;bottom:0;width:216px;background:var(--side);border-right:1px solid var(--line);padding:18px 12px;display:flex;flex-direction:column;gap:4px;z-index:10}
#side .logo{font-size:17px;font-weight:700;margin:0 8px 18px;letter-spacing:.2px;line-height:1.2}
#side .logo b{color:var(--acc)}
#side .logo small{display:block;font-size:11px;font-weight:500;color:var(--dim);letter-spacing:.3px}
.nav{display:flex;align-items:center;gap:10px;width:100%;background:none;border:0;color:var(--dim);padding:11px 12px;border-radius:10px;font-size:14px;font-weight:600;cursor:pointer;text-align:left;transition:background .15s,color .15s}
.nav .ico{width:20px;text-align:center;font-size:15px;flex:none}
.nav:hover{background:var(--card);color:var(--txt)}
.nav.on{background:linear-gradient(135deg,#2f6fd6,#4f9cf9);color:#fff;box-shadow:0 4px 14px rgba(47,111,214,.35)}
#side .foot{margin-top:auto;display:flex;gap:6px}
#side .foot button{flex:1;background:var(--card);color:var(--dim);border:1px solid var(--line);border-radius:9px;padding:9px 0;font-size:12px;font-weight:600;cursor:pointer}
#side .foot button:hover{color:var(--txt)}
#main{margin-left:216px;padding:18px 22px 34px;max-width:1120px}
.top{display:flex;align-items:center;justify-content:space-between;flex-wrap:wrap;gap:10px;margin-bottom:16px}
.top h1{font-size:21px;margin:0}
.top .sub{color:var(--dim);font-size:12.5px;margin-top:2px}
.pills{display:flex;gap:7px;flex-wrap:wrap}
.pill{display:inline-flex;align-items:center;gap:6px;font-size:11.5px;font-weight:600;padding:5px 10px;border-radius:20px;background:var(--card);border:1px solid var(--line);color:var(--dim);white-space:nowrap}
.pill i{width:7px;height:7px;border-radius:50%;background:var(--bad);display:block}
.pill.up{color:var(--txt)}.pill.up i{background:var(--ok);box-shadow:0 0 8px var(--ok)}
.pill.warnp i{background:var(--warn)}
.sec{display:none}.sec.on{display:block;animation:fade .25s ease}
@keyframes fade{from{opacity:0;transform:translateY(6px)}to{opacity:1;transform:none}}
.card{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:16px 18px;box-shadow:var(--sh);margin-bottom:14px}
.card h2{margin:0 0 12px;font-size:12.5px;text-transform:uppercase;letter-spacing:.8px;color:var(--dim);font-weight:700}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(290px,1fr));gap:14px;align-items:start}
.grid .card{margin:0}
.hero{position:relative;overflow:hidden;background:radial-gradient(120% 140% at 15% 0%,rgba(255,107,74,.16),transparent 55%),var(--card)}
.hero .big{display:flex;align-items:flex-end;gap:6px}
.hero .t{font-size:clamp(46px,12vw,68px);font-weight:800;line-height:.95;letter-spacing:-1px;font-variant-numeric:tabular-nums}
.hero .u{font-size:22px;color:var(--dim);font-weight:600;padding-bottom:6px}
.hero .state{position:absolute;right:18px;top:16px;font-size:12px;font-weight:700;padding:6px 12px;border-radius:20px;background:var(--card2);border:1px solid var(--line);color:var(--dim)}
.hero .state.on{color:#fff;background:linear-gradient(135deg,#e0522f,#ff8a5c);border-color:transparent}
.hero .state.alarm{color:#fff;background:linear-gradient(135deg,#c03636,#e05a5a);animation:pulse 1s infinite}
@keyframes pulse{50%{opacity:.6}}
.sub{color:var(--dim);font-size:13.5px;margin-top:8px}
.sub b{color:var(--txt)}
.bar{height:8px;border-radius:6px;background:var(--card2);margin-top:12px;overflow:hidden;border:1px solid var(--line)}
.bar i{display:block;height:100%;width:0;border-radius:6px;background:linear-gradient(90deg,var(--acc),var(--heat));transition:width .5s}
.meta{display:flex;gap:16px;flex-wrap:wrap;margin-top:14px;font-size:12.5px;color:var(--dim)}
.meta b{color:var(--txt);font-variant-numeric:tabular-nums}
.btn{appearance:none;border:0;cursor:pointer;border-radius:11px;padding:12px 18px;font-size:14.5px;font-weight:700;color:#fff;background:linear-gradient(135deg,var(--acc),var(--acc2));transition:transform .12s,filter .15s;width:100%;margin-top:10px}
.btn:active{transform:scale(.98)}.btn:hover{filter:brightness(1.08)}
.btn.heat{background:linear-gradient(135deg,#e0522f,#ff9060)}
.btn.off{background:var(--card2);color:var(--txt);border:1px solid var(--line)}
.btn.ghost{background:none;border:1px solid var(--line);color:var(--dim);font-weight:600}
.btn.ghost:hover{color:var(--txt)}
.btn.small{width:auto;padding:9px 14px;font-size:13px;margin:0}
.row{display:flex;gap:10px;align-items:center;flex-wrap:wrap}
.row>input[type=number]{flex:1;min-width:0}
input[type=number],input[type=text],input[type=password]{width:100%;padding:12px 14px;background:var(--card2);border:1px solid var(--line);border-radius:11px;color:var(--txt);font-size:16px;font-weight:600}
input:focus{outline:2px solid var(--acc);outline-offset:-1px}
label.f{display:block;font-size:11.5px;color:var(--dim);margin:10px 0 4px;font-weight:600;text-transform:uppercase;letter-spacing:.4px}
input[type=range]{-webkit-appearance:none;width:100%;height:34px;background:none}
input[type=range]::-webkit-slider-runnable-track{height:8px;border-radius:6px;background:linear-gradient(90deg,var(--acc) 0%,var(--acc) var(--p,50%),var(--card2) var(--p,50%))}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:24px;height:24px;border-radius:50%;background:#fff;border:4px solid var(--acc);margin-top:-8px;box-shadow:0 2px 8px rgba(0,0,0,.25)}
input[type=range]::-moz-range-track{height:8px;border-radius:6px;background:var(--card2)}
input[type=range]::-moz-range-thumb{width:22px;height:22px;border:4px solid var(--acc);border-radius:50%;background:#fff}
.chk{display:flex;align-items:center;gap:8px;font-size:13px;color:var(--dim);font-weight:600;cursor:pointer}
.chk input{width:auto;accent-color:var(--acc)}
ul.safety{list-style:none;margin:0;padding:0;font-size:13px}
ul.safety li{display:flex;align-items:center;gap:9px;padding:7px 0;border-bottom:1px dashed var(--line);color:var(--dim)}
ul.safety li:last-child{border-bottom:0}
ul.safety li::before{content:'';width:8px;height:8px;border-radius:50%;background:var(--ok);flex:none}
ul.safety li.bad{color:var(--bad)}ul.safety li.bad::before{background:var(--bad);box-shadow:0 0 8px var(--bad)}
table{width:100%;border-collapse:collapse;font-size:13px}
th,td{padding:7px 9px;text-align:left;border-bottom:1px solid var(--line);vertical-align:top}
th{color:var(--dim);font-weight:600;font-size:11.5px;text-transform:uppercase;letter-spacing:.3px}
tr.s1 td{color:var(--warn)}tr.s2 td{color:var(--bad)}
td.tm{white-space:nowrap;color:var(--dim);font-variant-numeric:tabular-nums;width:74px}
.tiles{display:grid;grid-template-columns:repeat(auto-fill,minmax(160px,1fr));gap:10px}
.tile{background:var(--card2);border:1px solid var(--line);border-radius:12px;padding:12px}
.tile .n{font-size:11.5px;color:var(--dim);font-weight:600;text-transform:uppercase;letter-spacing:.3px}
.tile .t{font-size:17px;font-weight:700;margin-top:4px;word-break:break-word}
.toast{position:fixed;left:50%;bottom:22px;transform:translate(-50%,80px);background:var(--card);color:var(--txt);border:1px solid var(--line);padding:11px 18px;border-radius:12px;font-size:13.5px;box-shadow:var(--sh);opacity:0;transition:.25s;z-index:50;max-width:90vw}
.toast.show{transform:translate(-50%,0);opacity:1}
.toast.err{border-color:var(--bad);color:var(--bad)}
footer{text-align:center;color:var(--dim);font-size:11.5px;padding:4px 0 18px}
@media(max-width:760px){#side{width:56px;padding:14px 6px}#side .logo .lbl,#side .nav .lbl,#side .foot button .lbl{display:none}#side .logo{margin:0 0 14px;text-align:center;font-size:15px}#main{margin-left:56px;padding:12px 12px 28px}.top h1{font-size:18px}.grid{grid-template-columns:1fr}.card{padding:14px 15px;border-radius:14px}}
</style></head><body>
<nav id="side">
 <div class="logo"><b>Komora</b><span class="lbl"> K2</span><small class="lbl">grzałka PTC · ESP32</small></div>
 <button class="nav on" data-s="dash" onclick="show('dash')"><span class="ico">🏠</span><span class="lbl">Pulpit</span></button>
 <button class="nav" data-s="ctrl" onclick="show('ctrl')"><span class="ico">🌡️</span><span class="lbl">Sterowanie</span></button>
 <button class="nav" data-s="logs" onclick="show('logs')"><span class="ico">📜</span><span class="lbl">Logi</span></button>
 <button class="nav" data-s="net" onclick="show('net')"><span class="ico">🌐</span><span class="lbl">Sieć</span></button>
 <button class="nav" data-s="meas" onclick="show('meas')"><span class="ico">⚡</span><span class="lbl">Pomiary</span></button>
 <button class="nav" data-s="diag" onclick="show('diag')"><span class="ico">🛠️</span><span class="lbl">Diagnostyka</span></button>
 <div class="foot"><button onclick="toggleTheme()"><span>🌓</span><span class="lbl"> Motyw</span></button><button id="langBtn" onclick="toggleLang()">EN</button></div>
</nav>
<div id="main">
 <div class="top">
  <div><h1 id="title">Pulpit</h1><div class="sub" id="subtitle">—</div></div>
  <div class="pills">
   <span class="pill" id="pWifi"><i></i><span>WiFi</span></span>
   <span class="pill" id="pMqtt"><i></i><span>MQTT</span></span>
   <span class="pill" id="pAlarm"><i></i><span id="alarmTxt">OK</span></span>
  </div>
 </div>

 <section class="sec on" id="sec-dash">
  <section class="card hero">
   <div class="state" id="heatState">—</div>
   <div class="big"><span class="t" id="tVal">--</span><span class="u">°C</span></div>
   <div class="sub" id="tSrc" style="margin-top:2px">—</div>
   <div class="sub">Nastawa <b id="setVal">--</b> °C · Moc grzałki <b id="pwrVal">0</b> %</div>
   <div class="bar"><i id="pwrBar"></i></div>
   <div class="meta">
    <span title="KAmodTEM (MCP9801, I²C) — komora z wymianą powietrza z komorą drukarki">Temp komory · KAmodTEM <b id="tMcp">--</b> °C</span>
    <span title="DS18B20 na GPIO10 — wnętrze komory grzałki">Obudowa 1 · DS18B20 GPIO10 <b id="tDs">--</b> °C</span>
    <span id="outWrap" title="DS18B20 na GPIO6 — na zewnątrz">Obudowa 2 (zewn.) · DS18B20 GPIO6 <b id="tOut">--</b> °C</span>
    <span>Dmuchawa <b id="fanVal">0</b> / 255</span>
    <span>Max <b id="maxVal">--</b> °C</span>
    <span id="pwrWrap">Moc <b id="wattVal">--</b> W · <b id="voltVal">--</b> V</span>
   </div>
  </section>
  <div class="grid">
   <section class="card">
    <h2>Szybkie sterowanie</h2>
    <button class="btn heat" id="heatBtn" onclick="toggleHeat()">Włącz grzałkę</button>
    <button class="btn ghost" onclick="resetAlarm()">Reset alarmu / blokady</button>
   </section>
   <section class="card">
    <h2>Bezpieczeństwo</h2>
    <ul class="safety" id="safetyList"></ul>
    <div class="sub" id="faultTxt"></div>
   </section>
   <section class="card">
    <h2>Ostatnie zdarzenia</h2>
    <table><tbody id="lastLogs"></tbody></table>
   </section>
   <section class="card">
    <h2>Drukarka K2 (Moonraker)</h2>
    <div class="meta" style="margin-top:0">
     <span>Stan <b id="mState">–</b></span>
     <span>Dysza <b id="mNoz">–</b> °C</span>
     <span>Stół <b id="mBed">–</b> °C</span>
     <span>Postęp <b id="mProg">–</b> %</span>
     <span>Materiał <b id="mMat">–</b></span>
    </div>
    <div class="sub" id="mInfo">—</div>
   </section>
  </div>
 </section>

 <section class="sec" id="sec-ctrl">
  <div class="grid">
   <section class="card">
    <h2>Profil filamentu</h2>
    <div class="row">
     <select id="profSel" onchange="profPick()" style="flex:2;min-width:0"></select>
     <button class="btn small" onclick="profApply()">Zastosuj</button>
     <button class="btn small ghost" onclick="preset('OFF')">STOP</button>
    </div>
    <div class="sub" id="profInfo">Profil ustawia nastawę, limit mocy, dmuchawę, wybieg i limity bezpieczeństwa.</div>
    <details style="margin-top:10px">
     <summary>Parametry i profile własne</summary>
     <div class="row" style="margin-top:8px">
      <div style="flex:1;min-width:120px"><label class="f">Nastawa °C</label><input type="number" id="p_temp" min="20" max="60" step="1"></div>
      <div style="flex:1;min-width:120px"><label class="f">Moc maks. %</label><input type="number" id="p_maxduty" min="5" max="100" step="5"></div>
     </div>
     <div class="row">
      <div style="flex:1;min-width:120px"><label class="f">Dmuchawa min</label><input type="number" id="p_fanmin" min="0" max="255" step="5"></div>
      <div style="flex:1;min-width:120px"><label class="f">Dmuchawa max</label><input type="number" id="p_fanmax" min="0" max="255" step="5"></div>
     </div>
     <div class="row">
      <div style="flex:1;min-width:120px"><label class="f">Wybieg s</label><input type="number" id="p_cooldown" min="0" max="3600" step="10"></div>
      <div style="flex:1;min-width:120px"><label class="f">Czas nagrzew. min</label><input type="number" id="p_maxheat" min="0" max="600" step="5"></div>
     </div>
     <div class="row">
      <div style="flex:1;min-width:120px"><label class="f">Limit safety °C</label><input type="number" id="p_safety" min="30" max="70" step="1"></div>
      <label class="chk" style="margin-top:22px"><input type="checkbox" id="p_heat"> grzeje</label>
     </div>
     <label class="f">Nazwa profilu (do zapisu)</label>
     <div class="row">
      <input type="text" id="p_name" maxlength="9" placeholder="np. ABS+" style="flex:1;min-width:0">
      <button class="btn small" onclick="profSave()">Zapisz</button>
      <button class="btn small ghost" onclick="profDel()">Usuń</button>
     </div>
    </details>
   </section>
   <section class="card">
    <h2>Nastawa temperatury</h2>
    <div class="row">
     <input type="number" id="setIn" min="20" max="60" step="1" inputmode="numeric" value="50">
     <button class="btn small" onclick="setTemp()">Ustaw</button>
    </div>
    <div class="sub">Zakres 20–60 °C. Realnie PTC 12 V osiąga 45–50 °C.</div>
   </section>
   <section class="card">
    <h2>Moc ręczna (tryb testowy)</h2>
    <div class="row">
     <input type="number" id="manIn" min="0" max="100" step="5" inputmode="numeric" value="100">
     <button class="btn small" onclick="setManual()">Ustaw stałą moc</button>
     <button class="btn small ghost" onclick="stopHeat()">STOP</button>
    </div>
    <div class="sub">Stała moc grzałki 0–100 %, bez PID i rampy. Zabezpieczenia (60 °C, prąd, napięcie, komora grzałki) nadal działają.</div>
   </section>
   <section class="card">
    <h2>Dmuchawa</h2>
    <input type="range" id="fanIn" min="0" max="255" step="5" value="180" oninput="fanUi()">
    <div class="row" style="justify-content:space-between;margin-top:2px">
     <span class="sub" style="margin:0">PWM <b id="fanLbl">180</b></span>
     <label class="chk"><input type="checkbox" id="fanAuto" onchange="setFan()"> tryb auto</label>
    </div>
    <button class="btn" onclick="setFan()">Ustaw obroty</button>
    <div class="sub" id="fanHint">Auto: nawiew przy grzaniu + 90 s wybiegu.</div>
   </section>
  </div>
 </section>

 <section class="sec" id="sec-logs">
  <section class="card">
   <h2>Log zdarzeń (48 ostatnich)</h2>
   <div class="row" style="margin-bottom:10px">
    <button class="btn small" onclick="loadLogs(1)">Odśwież</button>
    <button class="btn small ghost" onclick="clearLogs()">Wyczyść</button>
    <a class="btn small ghost" href="/api/log" style="text-decoration:none;text-align:center">Pobierz JSON</a>
   </div>
   <table><thead><tr><th>Czas</th><th>Poziom</th><th>Zdarzenie</th></tr></thead><tbody id="logBody"></tbody></table>
  </section>
 </section>

 <section class="sec" id="sec-net">
  <section class="card">
   <h2>WiFi / sieć</h2>
   <form id="cfgForm" onsubmit="saveCfg(event)">
    <label class="f">SSID</label><input type="text" id="c_ssid" autocomplete="off">
    <label class="f">Hasło WiFi</label><input type="password" id="c_pass" autocomplete="new-password" placeholder="(bez zmian = puste)">
    <label class="chk" style="margin-top:12px"><input type="checkbox" id="c_static"> Stały adres IP</label>
    <label class="f">IP / brama</label>
    <div class="row"><input type="text" id="c_ip" inputmode="decimal" style="flex:1;min-width:0"><input type="text" id="c_gw" inputmode="decimal" style="flex:1;min-width:0"></div>
    <label class="f">Maska</label><input type="text" id="c_mask" inputmode="decimal">
    <h2 style="margin-top:20px">MQTT / Home Assistant</h2>
    <label class="f">Host brokera</label><input type="text" id="c_mhost">
    <label class="f">Port</label><input type="number" id="c_mport" min="1" max="65535">
    <label class="f">Użytkownik</label><input type="text" id="c_muser" autocomplete="off">
    <label class="f">Hasło MQTT</label><input type="password" id="c_mpass" autocomplete="new-password" placeholder="(bez zmian = puste)">
    <label class="f">Prefix tematów</label><input type="text" id="c_mtopic">
    <h2 style="margin-top:20px">Drukarka K2 (Moonraker)</h2>
    <label class="f">Host Moonraker</label><input type="text" id="c_rmhost">
    <label class="f">Port</label><input type="number" id="c_rmport" min="1" max="65535">
    <label class="chk" style="margin-top:12px"><input type="checkbox" id="c_rauto"> Auto: grzałka ON przy starcie druku i stole ≥ 90 °C, OFF po zakończeniu</label>
    <label class="f">Nastawa auto (°C)</label><input type="number" id="c_rtemp" min="20" max="60" step="1">
    <button class="btn" type="submit">Zapisz i uruchom ponownie</button>
   </form>
  </section>
 </section>

 <section class="sec" id="sec-meas">
  <section class="card">
   <h2>Pomiary prądu i napięcia</h2>
   <div class="tiles">
    <div class="tile"><div class="n">Napięcie zasilacza (INA226 · 0x40)</div><div class="t" id="mVolt">–</div></div>
    <div class="tile"><div class="n">Prąd grzałki (INA226 · 0x40)</div><div class="t" id="mAmpH">–</div></div>
    <div class="tile"><div class="n">Moc grzałki (INA226 · 0x40)</div><div class="t" id="mWatt">–</div></div>
    <div class="tile"><div class="n">Prąd dmuchawy (INA219 · 0x41)</div><div class="t" id="mAmpF">–</div></div>
    <div class="tile"><div class="n">Napięcie dmuchawy (INA219 · 0x41)</div><div class="t" id="mVoltF">–</div></div>
   </div>
   <div class="sub" id="inaNote"></div>
  </section>
 </section>

 <section class="sec" id="sec-diag">
  <section class="card">
   <h2>System</h2>
   <div class="tiles">
    <div class="tile"><div class="n">Firmware</div><div class="t" id="dFw">–</div></div>
    <div class="tile"><div class="n">Płytka</div><div class="t" id="dBoard">–</div></div>
    <div class="tile"><div class="n">Uptime</div><div class="t" id="dUp">–</div></div>
    <div class="tile"><div class="n">Starty od OTA</div><div class="t" id="dBoots">–</div></div>
    <div class="tile"><div class="n">Powód resetu</div><div class="t" id="dReset">–</div></div>
    <div class="tile"><div class="n">Partycja</div><div class="t" id="dPart">–</div></div>
    <div class="tile"><div class="n">Wolny RAM</div><div class="t" id="dHeap">–</div></div>
    <div class="tile"><div class="n">Min. RAM</div><div class="t" id="dMinHeap">–</div></div>
    <div class="tile"><div class="n">PWM grzałka</div><div class="t" id="dPwmH">–</div></div>
    <div class="tile"><div class="n">PWM dmuchawa</div><div class="t" id="dPwmF">–</div></div>
    <div class="tile"><div class="n">Czujnik I²C</div><div class="t" id="dMcp">–</div></div>
    <div class="tile"><div class="n">IP / RSSI</div><div class="t" id="dIp">–</div></div>
    <div class="tile"><div class="n">Max zanotowana</div><div class="t" id="dMax">–</div></div>
    <div class="tile"><div class="n">Limit grzałki</div><div class="t" id="dLimit">–</div></div>
    <div class="tile"><div class="n">Ostatni alarm</div><div class="t" id="dLastFault">–</div></div>
    <div class="tile"><div class="n">Prąd grzałki (INA226)</div><div class="t" id="dAmpH">–</div></div>
    <div class="tile"><div class="n">Prąd dmuchawy (INA219)</div><div class="t" id="dAmpF">–</div></div>
    <div class="tile"><div class="n">Obudowa 1 (GPIO10)</div><div class="t" id="dOut">–</div></div>
    <div class="tile"><div class="n">Obudowa 2 (GPIO6)</div><div class="t" id="dExt">–</div></div>
   </div>
  </section>
  <section class="card">
   <h2>Akcje serwisowe</h2>
   <div class="row">
    <button class="btn small" onclick="restartDev()">Restart urządzenia</button>
    <button class="btn small ghost" onclick="resetAlarm()">Reset alarmu</button>
    <button class="btn small ghost" onclick="nvReset()">Reset konfiguracji</button>
    <button class="btn small ghost" onclick="scanWifi()">Skanuj WiFi</button>
   </div>
   <pre id="scanOut" style="background:var(--card2);border:1px solid var(--line);border-radius:10px;padding:10px;font-size:12px;color:var(--dim);overflow:auto;margin:12px 0 0;max-height:220px"></pre>
   <div class="sub">Reset konfiguracji kasuje WiFi/MQTT/nastawy i uruchamia tryb AP <b>K2-Komora</b>.</div>
  </section>
 </section>

 <footer id="foot">—</footer>
</div>
<div class="toast" id="toast"></div>
<script>
const $=id=>document.getElementById(id);

let L=localStorage.k2lang||'pl';
const TR=[["Stan komory i bezpieczeństwo", "Chamber state & safety"], ["Nastawa, grzałka, dmuchawa", "Setpoint, heater, fan"], ["Zdarzenia systemowe", "System events"], ["Prąd i napięcie — INA226 / INA219", "Current & voltage — INA226 / INA219"], ["System i czujniki", "System & sensors"], ["Reset konfiguracji kasuje WiFi/MQTT/nastawy i uruchamia tryb AP", "Reset erases WiFi/MQTT/settings and starts AP mode"], ["Auto: grzałka ON przy starcie druku i stole ≥ 90 °C, OFF po zakończeniu", "Auto: heater ON when print starts and bed ≥ 90 °C, OFF when finished"], ["Profil ustawia nastawę, limit mocy, dmuchawę, wybieg i limity bezpieczeństwa.", "Profile sets setpoint, power limit, fan, cooldown and safety limits."], ["Zakres 20–60 °C. Realnie PTC 12 V osiąga 45–50 °C.", "Range 20–60 °C. Real 12 V PTC reaches 45–50 °C."], ["Auto: nawiew przy grzaniu + 90 s wybiegu.", "Auto: airflow while heating + 90 s cooldown."], ["Ręcznie: stałe obroty, także bez grzania.", "Manual: constant speed, also without heating."], ["Brak połączenia z Moonraker — sprawdź host/port w zakładce Sieć.", "No Moonraker connection — check host/port in Network tab."], ["Temperatura komory — czujnik KAmodTEM (MCP9801, I²C 0x48)", "Chamber temperature — KAmodTEM sensor (MCP9801, I²C 0x48)"], ["Temperatura — awaryjnie DS18B20 GPIO10 (obudowa 1)", "Temperature — fallback DS18B20 GPIO10 (enclosure 1)"], ["Temperatura — BRAK CZUJNIKA", "Temperature — NO SENSOR"], ["Połączono z Moonraker (", "Connected to Moonraker ("], [" % wydruku)", " % progress)"], [" · rezerwa: DS18B20 GPIO10", " — backup: DS18B20 GPIO10"], ["Blokada: ", "Lockout: "], ["Blokada alarmu – najpierw reset", "Alarm lockout — reset first"], ["Reset odrzucony – temperatura za wysoka", "Reset rejected — temperature too high"], ["Grzałka wyłączona", "Heater OFF"], ["Grzałka włączona", "Heater ON"], ["Wyłącz grzałkę", "Turn heater OFF"], ["Włącz grzałkę", "Turn heater ON"], ["Brak czujnika temperatury", "No temperature sensor"], ["To profil fabryczny – nie można usunąć", "Factory profile — cannot delete"], ["Brak miejsca na profile (max 6)", "No space for profiles (max 6)"], ["Podaj nazwę profilu", "Enter profile name"], ["Usunąć profil ", "Delete profile "], ["Zrestartować urządzenie?", "Restart device?"], ["Skasować konfigurację WiFi/MQTT/nastawy?", "Erase WiFi/MQTT/settings configuration?"], ["Wyczyścić log?", "Clear log?"], ["Reset – urządzenie w trybie AP", "Reset — device in AP mode"], ["Zapisano – restart…", "Saved – restarting…"], ["Skan nieudany", "Scan failed"], ["Restart…", "Restarting?"], ["Alarm skasowany", "Alarm cleared"], ["Profil usunięty", "Profile deleted"], ["brak urządzenia", "no device"], ["brak wpisów", "no entries"], ["brak zdarzeń", "no events"], ["brak łącza", "no link"], ["brak (0x40)", "none (0x40)"], ["brak (0x41)", "none (0x41)"], ["brak (GPIO10)", "none (GPIO10)"], ["brak (GPIO6)", "none (GPIO6)"], ["brak sieci", "no networks"], ["Skanowanie…", "Scanning…"], ["(ukryta)", "(hidden)"], ["kanał ", "channel "], ["Brak konfiguracji", "No configuration"], ["Błędny", "Invalid"], ["Przegrzanie < 60 °C", "Overtemp < 60 °C"], ["Rozjazd czujników < 5 °C", "Sensor divergence < 5 °C"], ["Wzrost temp. w 10 min", "Temp rise in 10 min"], ["Czujnik temperatury", "Temp sensor"], ["ALERT sprzętowy", "Hardware ALERT"], ["Rozjazd czujników", "Sensor divergence"], ["Brak nawiewu", "No airflow"], ["Zbyt szybki wzrost", "Rise too fast"], ["Wzrost po wył. grzałki", "Rise after heater OFF"], ["Błąd czujnika", "Sensor error"], ["Brak wzrostu", "No rise"], ["Przegrzanie", "Overheat"], ["Obudowa 1 · DS18B20 GPIO10", "Enclosure 1 — DS18B20 GPIO10"], ["Obudowa 2 (zewn.) · DS18B20 GPIO6", "Enclosure 2 (ext.) — DS18B20 GPIO6"], ["Obudowa 2 (GPIO6)", "Enclosure 2 (GPIO6)"], ["Obudowa 1 (GPIO10)", "Enclosure 1 (GPIO10)"], ["Temp komory · KAmodTEM", "Chamber temp — KAmodTEM"], ["Napięcie zasilacza (INA226 · 0x40)", "Supply voltage (INA226 — 0x40)"], ["Prąd grzałki (INA226 · 0x40)", "Heater current (INA226 — 0x40)"], ["Moc grzałki (INA226 · 0x40)", "Heater power (INA226 — 0x40)"], ["Prąd dmuchawy (INA219 · 0x41)", "Fan current (INA219 — 0x41)"], ["Napięcie dmuchawy (INA219 · 0x41)", "Fan voltage (INA219 — 0x41)"], ["Prąd grzałki (INA226)", "Heater current (INA226)"], ["Prąd dmuchawy (INA219)", "Fan current (INA219)"], ["Pomiary prądu i napięcia", "Current & voltage measurements"], ["Reset alarmu / blokady", "Reset alarm / lockout"], ["Drukarka K2 (Moonraker)", "Printer K2 (Moonraker)"], ["Zapisz i uruchom ponownie", "Save and reboot"], ["Nazwa profilu (do zapisu)", "Profile name (to save)"], ["Log zdarzeń (48 ostatnich)", "Event log (last 48)"], ["Parametry i profile własne", "Parameters & custom profiles"], ["°C · Moc grzałki", "°C — Heater power"], ["Nastawa auto (°C)", "Auto setpoint (°C)"], ["Czas nagrzew. min", "Heat time min"], ["Limit safety °C", "Safety limit °C"], ["Pobierz JSON", "Download JSON"], ["Starty od OTA", "Boots since OTA"], ["Max zanotowana", "Max recorded"], ["Ostatni alarm", "Last alarm"], ["Limit grzałki", "Heater limit"], ["Host Moonraker", "Moonraker host"], ["Host brokera", "Broker host"], ["Prefix tematów", "Topic prefix"], ["Hasło MQTT", "MQTT password"], ["Hasło WiFi", "WiFi password"], ["Stały adres IP", "Static IP"], ["IP / brama", "IP / gateway"], ["Ustaw obroty", "Set speed"], ["Reset konfiguracji", "Reset configuration"], ["Restart urządzenia", "Restart device"], ["Szybkie sterowanie", "Quick control"], ["Ostatnie zdarzenia", "Recent events"], ["Akcje serwisowe", "Service actions"], ["Profil filamentu", "Filament profile"], ["Nastawa temperatury", "Temperature setpoint"], ["Reset alarmu", "Reset alarm"], ["Skanuj WiFi", "Scan WiFi"], ["Czujnik I²C", "I²C sensor"], ["Powód resetu", "Reset reason"], ["PWM grzałka", "Heater PWM"], ["PWM dmuchawa", "Fan PWM"], ["Min. RAM", "Min RAM"], ["Wolny RAM", "Free RAM"], ["IP / RSSI", "IP / RSSI"], ["WiFi / sieć", "WiFi / network"], ["MQTT / Home Assistant", "MQTT / Home Assistant"], ["Moc maks. %", "Max power %"], ["Dmuchawa min", "Fan min"], ["Dmuchawa max", "Fan max"], ["Nastawa °C", "Setpoint °C"], ["Wybieg s", "Cooldown s"], ["tryb auto", "auto mode"], ["grzałka PTC · ESP32", "PTC heater — ESP32"], ["Komora K2", "K2 Chamber"], ["Zdarzenie", "Event"], ["Użytkownik", "User"], ["Materiał", "Material"], ["Zastosuj", "Apply"], ["Odśwież", "Refresh"], ["Wyczyść", "Clear"], ["Pomiary", "Measurements"], ["Diagnostyka", "Diagnostics"], ["Sterowanie", "Control"], ["Dmuchawa", "Fan"], ["Firmware", "Firmware"], ["Partycja", "Partition"], ["Nastawa", "Setpoint"], ["Uptime", "Uptime"], ["Postęp", "Progress"], ["Poziom", "Level"], ["Płytka", "Board"], ["System", "System"], ["grzeje", "heats"], ["Maska", "Netmask"], ["Dysza", "Nozzle"], ["Stół", "Bed"], ["Motyw", "Theme"], ["Usuń", "Delete"], ["Zapisz", "Save"], ["Ustaw", "Set"], ["Sieć", "Network"], ["Logi", "Logs"], ["Pulpit", "Dashboard"], ["Czas", "Time"], ["Stan", "State"], ["WiFi", "WiFi"], ["SSID", "SSID"], ["Port", "Port"], ["Moc", "Power"], ["Max", "Max"], ["brak", "none"], ["Moc ręczna (tryb testowy)", "Manual power (test mode)"], ["Ustaw stałą moc", "Set fixed power"], ["Stała moc grzałki 0–100 %, bez PID i rampy. Zabezpieczenia (60 °C, prąd, napięcie, komora grzałki) nadal działają.", "Fixed heater power 0–100 %, no PID or ramp. Safeties (60 °C, current, voltage, heater chamber) stay active."], ["Moc ręczna: ", "Manual power: "]];

const TITLES={dash:['Pulpit','Stan komory i bezpieczeństwo'],ctrl:['Sterowanie','Nastawa, grzałka, dmuchawa'],logs:['Logi','Zdarzenia systemowe'],meas:['Pomiary','Prąd i napięcie — INA226 / INA219'],net:['Sieć','WiFi, IP, MQTT'],diag:['Diagnostyka','System i czujniki']};
let S=null,D=null,cur='dash';
const fmt=v=>(typeof v==='number'&&isFinite(v))?v.toFixed(1):'--';
function toast(t,err){const el=$('toast');el.textContent=tr(t);el.className='toast show'+(err?' err':'');clearTimeout(el._t);el._t=setTimeout(()=>el.className='toast',2600);}
function up(sec){if(sec<60)return sec+' s';if(sec<3600)return Math.floor(sec/60)+' min';if(sec<86400){const h=Math.floor(sec/3600),m=Math.floor(sec%3600/60);return h+' h '+m+' min';}return Math.floor(sec/86400)+' d';}
function hm(sec){const h=Math.floor(sec/3600),m=Math.floor(sec%3600/60),s=Math.floor(sec%60);return (h?h+':':'')+String(m).padStart(2,'0')+':'+String(s).padStart(2,'0');}
function show(s){cur=s;document.querySelectorAll('.sec').forEach(e=>e.classList.toggle('on',e.id==='sec-'+s));document.querySelectorAll('.nav').forEach(e=>e.classList.toggle('on',e.dataset.s===s));$('title').textContent=tr(TITLES[s][0]);$('subtitle').textContent=tr(TITLES[s][1]);if(s==='logs')loadLogs(1);}
async function api(path,opt){const r=await fetch(path,opt||{method:'POST'});if(!r.ok)throw new Error('HTTP '+r.status);try{return await r.json();}catch(e){return {};}}
async function refresh(){
 try{
  const r=await fetch('/api/status',{cache:'no-store'});S=await r.json();
  D=await fetch('/api/diag',{cache:'no-store'}).then(x=>x.json());
  $('pWifi').className='pill'+(S.ip&&S.rssi!==0?' up':'');
  $('pMqtt').className='pill'+(S.mqtt?' up':'');
  $('pAlarm').className='pill'+(S.alarm?' warnp':' up');
  $('alarmTxt').textContent=S.alarm?'ALARM':'OK';
  $('tVal').textContent=S.ok?fmt(S.temp):'--';
  $('tSrc').textContent=S.mcpOk?'Temperatura komory — czujnik KAmodTEM (MCP9801, I²C 0x48)'+(S.tempDs?' · rezerwa: DS18B20 GPIO10':'')
                        :(S.dsOk?'Temperatura — awaryjnie DS18B20 GPIO10 (obudowa 1)':'Temperatura — BRAK CZUJNIKA');
  $('setVal').textContent=fmt(S.set);
  $('pwrVal').textContent=Math.round(S.pwr||0);
  $('pwrBar').style.width=(S.pwr||0)+'%';
  $('tMcp').textContent=S.mcpOk?fmt(S.tempMcp):'brak';
  $('tDs').textContent=S.dsOk?fmt(S.tempDs):'brak';
  $('outWrap').style.display=S.outOk?'':'none';
  if(S.outOk)$('tOut').textContent=fmt(S.tempOut);
  $('fanVal').textContent=S.fan;
  $('maxVal').textContent=S.max?fmt(S.max):'--';
  $('pwrWrap').style.display=S.inaOk?'':'none';
  if(S.inaOk){$('wattVal').textContent=Math.round(S.watt);$('voltVal').textContent=fmt(S.volt);}
  $('heatState').textContent=S.alarm?'BLOKADA':(S.enabled?'GRZANIE':'CZUWANIE');
  $('heatState').className='state'+(S.alarm?' alarm':(S.enabled?' on':''));
  $('heatBtn').textContent=S.enabled?'Wyłącz grzałkę':'Włącz grzałkę';
  $('heatBtn').className='btn '+(S.enabled?'off':'heat');
  if(document.activeElement!==$('setIn'))$('setIn').value=Math.round(S.set);
  if(document.activeElement!==$('fanIn'))$('fanIn').value=S.fanPwm;
  $('fanAuto').checked=!!S.fanAuto;fanUi();$('fanLbl').textContent=S.fanPwm;
  const items=[
   ['Czujnik temperatury',!S.alarm||S.faultId!==4],
   ['Przegrzanie < 60 °C',!(S.alarm&&S.faultId===1)],
   ['Rozjazd czujników < 5 °C',!(S.alarm&&S.faultId===2)],
   ['Wzrost temp. w 10 min',!(S.alarm&&S.faultId===3)],
   ['ALERT sprzętowy',!(S.alarm&&S.faultId===5)]
  ];
  $('safetyList').innerHTML=items.map(([n,ok])=>'<li class="'+(ok?'':'bad')+'">'+n+'</li>').join('');
  $('faultTxt').textContent=S.alarm?('Blokada: '+S.fault):'';
  $('foot').textContent='FW '+S.fw+' · '+S.board+' · '+S.mode;
  if(S.moon){$('mState').textContent=S.mState;$('mNoz').textContent=fmt(S.mNoz);$('mBed').textContent=fmt(S.mBed);$('mProg').textContent=S.mProg;$('mMat').textContent=S.mMat||'–';$('mInfo').textContent='Połączono z Moonraker ('+S.mProg+' % wydruku)';}
  else{$('mState').textContent='brak łącza';$('mNoz').textContent='–';$('mBed').textContent='–';$('mProg').textContent='–';$('mMat').textContent='–';$('mInfo').textContent='Brak połączenia z Moonraker — sprawdź host/port w zakładce Sieć.';}
  if(D){
   $('dFw').textContent=D.fw;$('dBoard').textContent=D.board;$('dUp').textContent=up(D.up);
   $('dBoots').textContent=D.boots;$('dReset').textContent=D.reset;$('dPart').textContent=D.part;
   $('dHeap').textContent=Math.round(D.heap/1024)+' kB';$('dMinHeap').textContent=Math.round(D.minHeap/1024)+' kB';
   $('dPwmH').textContent=D.pwmHeater+' Hz';$('dPwmF').textContent=D.pwmFan+' Hz';
   $('dMcp').textContent=D.mcpAddr?('0x'+D.mcpAddr.toString(16).toUpperCase()):'brak';
   $('dIp').textContent=(D.ip||'–')+(D.rssi?' · '+D.rssi+' dBm':'');
   $('dMax').textContent=S.max?fmt(S.max)+' °C':'–';
   $('dLimit').textContent=S.limit?fmt(S.limit)+' °C':'–';
   const FN={0:'brak',1:'Przegrzanie',2:'Rozjazd czujników',3:'Brak wzrostu',4:'Błąd czujnika',5:'ALERT sprzętowy',6:'Brak nawiewu',7:'Zbyt szybki wzrost',8:'Wzrost po wył. grzałki'};
   $('dLastFault').textContent=FN[D.lastFault]||('kod '+D.lastFault);
   $('mVolt').textContent=S.inaOk?(fmt(S.volt)+' V'):'brak';
   $('mAmpH').textContent=S.inaOk?(fmt(S.ampH)+' A'):'brak';
   $('mWatt').textContent=S.inaOk?(Math.round(S.watt)+' W'):'brak';
   $('mAmpF').textContent=S.inaFanOk?(S.ampF.toFixed(3)+' A'):'brak';
   $('mVoltF').textContent=S.inaFanOk?(fmt(S.voltF)+' V'):'brak';
   $('inaNote').textContent='INA226 (0x40): '+(S.inaOk?'OK':'brak urządzenia')+' · INA219 (0x41): '+(S.inaFanOk?'OK':'brak');
   $('dAmpH').textContent=S.inaOk?(fmt(S.ampH)+' A · 0x40'):'brak (0x40)';
   $('dAmpF').textContent=S.inaFanOk?(S.ampF.toFixed(3)+' A · 0x41'):'brak (0x41)';
   $('dOut').textContent=S.dsOk?(fmt(S.tempDs)+' °C'):'brak (GPIO10)';
   $('dExt').textContent=S.outOk?(fmt(S.tempOut)+' °C'):'brak (GPIO6)';
  }
 }catch(e){$('pWifi').className='pill';$('pMqtt').className='pill';$('pAlarm').className='pill warnp';$('alarmTxt').textContent=tr('brak łącza');}
 if(L==='en')translateDOM();
}
function fanUi(){const v=+$('fanIn').value;$('fanLbl').textContent=v;$('fanIn').style.setProperty('--p',(v/255*100)+'%');$('fanHint').textContent=$('fanAuto').checked?'Auto: nawiew przy grzaniu + 90 s wybiegu.':'Ręcznie: stałe obroty, także bez grzania.';}
async function setTemp(){const t=+$('setIn').value;try{await api('/api/set?temp='+encodeURIComponent(t));toast('Nastawa: '+t+' °C');refresh();}catch(e){toast('Błąd: '+e.message,1);}}
async function toggleHeat(){if(!S)return;try{const r=await api('/api/heater?on='+(S.enabled?0:1));if(r.alarm)return toast('Blokada alarmu – najpierw reset',1);if(r.sensor)return toast('Brak czujnika temperatury',1);toast(S.enabled?'Grzałka wyłączona':'Grzałka włączona');refresh();}catch(e){toast('Błąd: '+e.message,1);}}
async function setManual(){const p=+$('manIn').value;try{const r=await api('/api/heater?on=1&pwr='+encodeURIComponent(p));if(r.alarm)return toast('Blokada alarmu – najpierw reset',1);if(r.sensor)return toast('Brak czujnika temperatury',1);toast('Moc ręczna: '+p+' %');refresh();}catch(e){toast('Błąd: '+e.message,1);}}
async function stopHeat(){try{await api('/api/heater?on=0');toast('Grzałka wyłączona');refresh();}catch(e){toast('Błąd: '+e.message,1);}}
async function setFan(){const p=+$('fanIn').value,a=$('fanAuto').checked?1:0;try{await api('/api/fan?pwm='+p+'&auto='+a);toast('Dmuchawa: '+p+(a?' (auto)':''));refresh();}catch(e){toast('Błąd: '+e.message,1);}}
async function preset(n){try{const r=await api('/api/preset?name='+n);if(r.alarm)return toast('Blokada alarmu – najpierw reset',1);if(r.sensor)return toast('Brak czujnika temperatury',1);toast(n==='OFF'?'Grzałka wyłączona':('Profil '+n+': '+Math.round(r.set)+' °C'));loadProfiles();refresh();}catch(e){toast('Błąd: '+e.message,1);}}
let PROF=[];
async function loadProfiles(){try{PROF=await fetch('/api/presets',{cache:'no-store'}).then(r=>r.json());const sel=$('profSel');const cur=sel.value;sel.innerHTML=PROF.map((p,i)=>'<option value="'+i+'">'+(p.name||'?')+' · '+Math.round(p.temp)+'° · '+(p.custom?'własny':'fabryczny')+(p.heat?'':' · off')+'</option>').join('');if(cur!==''&&sel.options.length>cur)sel.value=cur;if(S){const k=PROF.findIndex(p=>p.name===S.profile);if(k>=0)sel.value=k;}profPick();}catch(e){}}
function profPick(){const p=PROF[+$('profSel').value];if(!p)return;$('p_temp').value=Math.round(p.temp);$('p_maxduty').value=p.maxDuty;$('p_fanmin').value=p.fanMin;$('p_fanmax').value=p.fanMax;$('p_cooldown').value=p.cooldown;$('p_maxheat').value=p.maxHeatMin;$('p_safety').value=Math.round(p.safety);$('p_heat').checked=!!p.heat;$('p_name').value=p.custom?p.name:'';$('profInfo').textContent='Moc ≤'+p.maxDuty+'%, dmuchawa '+p.fanMin+'–'+p.fanMax+', wybieg '+p.cooldown+' s, limit '+Math.round(p.safety)+' °C'+(p.heat?'':' · grzałka OFF');}
async function profApply(){const p=PROF[+$('profSel').value];if(!p)return;preset(p.name);}
async function profSave(){const n=($('p_name').value||'').trim().toUpperCase();if(!n)return toast('Podaj nazwę profilu',1);const q=new URLSearchParams({name:n,temp:$('p_temp').value,maxduty:$('p_maxduty').value,fanmin:$('p_fanmin').value,fanmax:$('p_fanmax').value,cooldown:$('p_cooldown').value,maxheat:$('p_maxheat').value,safety:$('p_safety').value,heat:$('p_heat').checked?1:0});try{const r=await fetch('/api/profile',{method:'POST',body:q});const j=await r.json();if(!j.ok)return toast('Brak miejsca na profile (max 6)',1);toast('Profil '+n+' zapisany');loadProfiles();}catch(e){toast('Błąd: '+e.message,1);}}
async function profDel(){const p=PROF[+$('profSel').value];if(!p||!p.custom)return toast('To profil fabryczny – nie można usunąć',1);if(!confirm('Usunąć profil '+p.name+'?'))return;try{await fetch('/api/profile/del?name='+encodeURIComponent(p.name),{method:'POST'});toast('Profil usunięty');loadProfiles();}catch(e){toast('Błąd: '+e.message,1);}}
async function resetAlarm(){try{const r=await api('/api/reset');if(r.alarm)return toast('Reset odrzucony – temperatura za wysoka',1);toast('Alarm skasowany');refresh();}catch(e){toast('Błąd: '+e.message,1);}}
async function restartDev(){if(!confirm('Zrestartować urządzenie?'))return;await api('/api/restart');toast('Restart…');}
async function nvReset(){if(!confirm('Skasować konfigurację WiFi/MQTT/nastawy?'))return;await api('/api/nvreset');toast('Reset – urządzenie w trybie AP');}
async function scanWifi(){const el=$('scanOut');el.textContent='Skanowanie…';try{for(let i=0;i<12;i++){const j=await fetch('/api/scan',{cache:'no-store'}).then(r=>r.json());if(!j.running){el.textContent=(j||[]).map(x=>(x.ssid||'(ukryta)')+'  '+x.rssi+' dBm  kanał '+x.ch).join('\n')||'brak sieci';return;}await new Promise(r=>setTimeout(r,700));}el.textContent='Skan nieudany';}catch(e){el.textContent='Skan nieudany';}}
async function loadLogs(){try{const r=await fetch('/api/log',{cache:'no-store'});const j=await r.json();const rows=(j.items||[]).slice().reverse();
  $('logBody').innerHTML=rows.map(e=>'<tr class="s'+e.s+'"><td class="tm">'+hm(e.t)+'</td><td>'+(e.s===0?'INFO':e.s===1?'WARN':'BŁĄD')+'</td><td>'+e.m+'</td></tr>').join('')||'<tr><td colspan="3">brak wpisów</td></tr>';
  $('lastLogs').innerHTML=rows.slice(0,4).map(e=>'<tr class="s'+e.s+'"><td class="tm">'+hm(e.t)+'</td><td>'+e.m+'</td></tr>').join('')||'<tr><td>brak zdarzeń</td></tr>';
 }catch(e){}}
async function clearLogs(){if(!confirm('Wyczyścić log?'))return;await api('/api/log/clear');loadLogs();}
async function loadCfg(){try{const c=await fetch('/api/config',{cache:'no-store'}).then(r=>r.json());$('c_ssid').value=c.ssid||'';$('c_static').checked=!!c.staticip;$('c_ip').value=c.ip||'';$('c_gw').value=c.gw||'';$('c_mask').value=c.mask||'';$('c_mhost').value=c.mhost||'';$('c_mport').value=c.mport||1883;$('c_muser').value=c.muser||'';$('c_mtopic').value=c.mtopic||'';$('c_rmhost').value=c.rmhost||'';$('c_rmport').value=c.rmport||7125;$('c_rauto').checked=!!c.rauto;$('c_rtemp').value=Math.round(c.rtemp||50);}catch(e){toast('Brak konfiguracji',1);}}
async function saveCfg(ev){ev.preventDefault();const f=new URLSearchParams();for(const k of ['ssid','pass','mhost','mport','muser','mpass','mtopic','rmhost','rmport','rtemp'])f.append(k,$('c_'+k).value);f.append('staticip',$('c_static').checked?1:0);f.append('rauto',$('c_rauto').checked?1:0);for(const k of ['ip','gw','mask'])f.append(k,$('c_'+k).value);try{await fetch('/api/config',{method:'POST',body:f});toast('Zapisano – restart…');setTimeout(()=>location.reload(),6000);}catch(e){toast('Błąd: '+e.message,1);}}
function toggleTheme(){const l=document.documentElement.getAttribute('data-theme')==='light';document.documentElement.setAttribute('data-theme',l?'dark':'light');localStorage.k2theme=l?'dark':'light';}
if(localStorage.k2theme)document.documentElement.setAttribute('data-theme',localStorage.k2theme);
$('langBtn').textContent=L==='en'?'PL':'EN';loadCfg();refresh();loadLogs();loadProfiles();setInterval(refresh,2000);setInterval(()=>{if(cur==='logs')loadLogs();},5000);
</script></body></html>)rawliteral";
