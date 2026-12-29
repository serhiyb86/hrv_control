// Web UI served at "/". Built from the approved mockup (mockup.html) and wired to the /api endpoints.
#pragma once
#include <pgmspace.h>

const char PAGE_HTML[] PROGMEM = R"HTMLPAGE(
<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>HRV Control — CH-HRV3.5KDC</title>
<link rel="icon" type="image/svg+xml" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'%3E%3Crect width='32' height='32' rx='7' fill='%231f7a5c'/%3E%3Cg fill='%23fff'%3E%3Cpath id='b' d='M16 16C13 12 13 6 17.5 4.5C21.5 3.5 22.5 9 16 16Z'/%3E%3Cuse href='%23b' transform='rotate(90 16 16)'/%3E%3Cuse href='%23b' transform='rotate(180 16 16)'/%3E%3Cuse href='%23b' transform='rotate(270 16 16)'/%3E%3C/g%3E%3Ccircle cx='16' cy='16' r='2.6' fill='%231f7a5c' stroke='%23fff' stroke-width='1.4'/%3E%3C/svg%3E">
<style>
:root{--bg:#f4f6f8;--card:#fff;--ink:#1d2329;--mut:#6b7680;--line:#dde3e8;--acc:#1f7a5c;--acc2:#e6f3ee;
--warn:#b7791f;--warnbg:#fff6e0;--err:#c0392b;--errbg:#fdecea;--blue:#2563a8;--bluebg:#e8f0fb}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,Segoe UI,Arial,sans-serif;background:var(--bg);color:var(--ink)}
header{background:#16202a;color:#fff;padding:10px 16px;display:flex;align-items:center;gap:14px;flex-wrap:wrap}
header h1{font-size:17px;margin:0;font-weight:600}
header .sub{font-size:12px;color:#9fb0bf}
.pill{display:inline-flex;align-items:center;gap:6px;font-size:12px;padding:3px 9px;border-radius:20px;background:#24313d}
.dot{width:8px;height:8px;border-radius:50%;background:#3ad07f}
.dot.bad{background:#e74c3c}
.dot.warn{background:#f0b429}
header .sp{flex:1}
header a{color:#cfe;font-size:13px}
nav{display:flex;gap:2px;background:#fff;border-bottom:1px solid var(--line);padding:0 10px;overflow-x:auto}
nav button{border:0;background:none;padding:11px 14px;font-size:14px;cursor:pointer;color:var(--mut);border-bottom:3px solid transparent;white-space:nowrap}
nav button.on{color:var(--ink);border-bottom-color:var(--acc);font-weight:600}
main{max-width:1100px;margin:0 auto;padding:14px}
.tab{display:none}.tab.on{display:block}
.grid{display:grid;gap:12px;grid-template-columns:repeat(auto-fit,minmax(250px,1fr))}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px}
.card h3{margin:0 0 10px;font-size:14px;text-transform:uppercase;letter-spacing:.04em;color:var(--mut);display:flex;justify-content:space-between;align-items:center}
.reg{font-size:11px;color:var(--mut);font-weight:400;text-transform:none;letter-spacing:0;background:#eef1f4;padding:1px 6px;border-radius:4px;font-family:monospace}
.big{font-size:34px;font-weight:700;line-height:1.1}
.unit{font-size:16px;color:var(--mut);font-weight:400}
.temps{display:grid;grid-template-columns:repeat(4,1fr);gap:10px}
.temps.c5{grid-template-columns:repeat(5,1fr)}
@media(max-width:700px){.temps,.temps.c5{grid-template-columns:repeat(2,1fr)}}
.t{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px}
.t .lbl{font-size:12px;color:var(--mut);display:flex;justify-content:space-between}
.power{display:flex;align-items:center;gap:16px}
.pwr{width:74px;height:74px;border-radius:50%;border:0;font-size:30px;cursor:pointer;background:#d9dee3;color:#fff}
.pwr.on{background:var(--acc);box-shadow:0 0 0 6px var(--acc2)}
.speeds{display:flex;gap:4px;flex-wrap:wrap;margin:6px 0}
.speeds button{width:34px;height:34px;border:1px solid var(--line);background:#fff;border-radius:6px;cursor:pointer;font-weight:600}
.speeds button.on{background:var(--acc);color:#fff;border-color:var(--acc)}
.speeds button.stop{width:auto;padding:0 10px}
.row{display:flex;align-items:center;gap:8px;margin:6px 0;flex-wrap:wrap}
.flags{display:flex;flex-wrap:wrap;gap:6px}
.flag{font-size:12px;padding:4px 9px;border-radius:14px;background:#eef1f4;color:var(--mut)}
.flag.on{background:var(--acc2);color:var(--acc);font-weight:600}
.flag.warn{background:var(--warnbg);color:var(--warn);font-weight:600}
.flag.err{background:var(--errbg);color:var(--err);font-weight:600}
table{border-collapse:collapse;width:100%;font-size:13px}
td,th{border-bottom:1px solid var(--line);padding:7px 6px;text-align:left;vertical-align:middle}
th{font-size:12px;color:var(--mut);font-weight:600;background:#fafbfc}
input[type=number],select,input[type=text],input[type=time]{padding:5px 7px;border:1px solid #c8d0d7;border-radius:6px;font-size:14px}
input[type=number]{width:80px}
.btn{padding:6px 12px;border:1px solid #c8d0d7;background:#fff;border-radius:6px;cursor:pointer;font-size:13px}
.btn.pri{background:var(--acc);border-color:var(--acc);color:#fff}
.btn.dng{background:#fff;border-color:var(--err);color:var(--err)}
.btn:disabled{opacity:.45;cursor:default}
.mut{color:var(--mut);font-size:12px}
.changed{background:var(--warnbg)}
.note{background:var(--bluebg);border-left:4px solid var(--blue);padding:8px 12px;border-radius:4px;font-size:13px;margin:8px 0}
.note.warn{background:var(--warnbg);border-color:var(--warn)}
.note.err{background:var(--errbg);border-color:var(--err);color:var(--err);font-weight:600}
.switch{position:relative;display:inline-block;width:42px;height:24px}
.switch input{display:none}
.slider{position:absolute;inset:0;background:#cfd6dc;border-radius:24px;cursor:pointer;transition:.2s}
.slider:before{content:"";position:absolute;width:18px;height:18px;left:3px;top:3px;background:#fff;border-radius:50%;transition:.2s}
.switch input:checked+.slider{background:var(--acc)}
.switch input:checked+.slider:before{transform:translateX(18px)}
#log{background:#111;color:#9f9;font:12px monospace;padding:8px;height:200px;overflow:auto;white-space:pre-wrap;border-radius:6px}
.bar{height:8px;background:#eef1f4;border-radius:4px;overflow:hidden;margin-top:6px}
.bar>div{height:100%;background:var(--acc)}
.bypass-vis{font-size:12px;color:var(--mut);margin-top:4px}
/* ---- energy charts ---- */
#energy,#dbg,#bsmt,#hp{--surface-1:#fcfcfb;--text-primary:#0b0b0b;--text-secondary:#52514e;--grid:#e6e5e1;
 --series-1:#2a78d6;--series-2:#eb6834;--series-3:#1baf7a;--series-4:#eda100}
.ev-seg{display:inline-flex;border:1px solid #c8d0d7;border-radius:7px;overflow:hidden}
.ev-seg button{border:0;background:#fff;padding:6px 12px;font-size:13px;cursor:pointer;border-right:1px solid #c8d0d7}
.ev-seg button:last-child{border-right:0}
.ev-seg button.on{background:#16202a;color:#fff}
.ev-tiles{display:grid;grid-template-columns:repeat(5,1fr);gap:10px;margin:12px 0}
@media(max-width:800px){.ev-tiles{grid-template-columns:repeat(2,1fr)}}
.ev-tile{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px}
.ev-tile .lbl{font-size:12px;color:var(--text-secondary);display:flex;align-items:center;gap:6px}
.ev-tile .v{font-size:28px;font-weight:700;color:var(--text-primary);margin-top:4px}
.ev-tile .v small{font-size:14px;font-weight:400;color:var(--text-secondary)}
.ev-tile .s{font-size:12px;color:var(--text-secondary);margin-top:2px}
.ev-key{display:inline-block;width:10px;height:10px;border-radius:2px}
.ev-chart{position:relative;background:var(--surface-1);border-radius:6px}
.ev-chart svg{width:100%;height:auto;display:block}
.ev-chart text{font:12px system-ui,Segoe UI,Arial,sans-serif;fill:var(--text-secondary)}
.ev-legend{display:flex;gap:14px;flex-wrap:wrap;font-size:12px;color:var(--text-secondary);margin-bottom:6px}
.ev-legend span{display:inline-flex;align-items:center;gap:6px}
.ev-legend i{display:inline-block;width:16px;height:2px;border-radius:1px}
.ev-legend i.box{width:10px;height:10px;border-radius:2px}
.ev-tip{position:absolute;pointer-events:none;background:#fff;border:1px solid var(--line);border-radius:6px;
 box-shadow:0 2px 8px rgba(0,0,0,.12);padding:7px 9px;font-size:12px;display:none;min-width:150px;z-index:5}
.ev-tip .h{color:var(--text-secondary);margin-bottom:4px}
.ev-tip .r{display:flex;align-items:center;gap:6px;margin:2px 0;color:var(--text-secondary)}
.ev-tip .r b{color:var(--text-primary);margin-left:auto;padding-left:10px}
.ev-tip .r i{display:inline-block;width:12px;height:2px}
/* ---- debug inputs ---- */
#dbgCards{display:grid;grid-template-columns:repeat(auto-fill,minmax(200px,1fr));gap:10px;margin-bottom:12px}
#dbgCards .lbl{align-items:center;gap:6px}
#dbgCards .lbl>span:first-child{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-weight:600;color:var(--ink)}
.ib{border:0;background:none;cursor:pointer;color:var(--mut);font-size:15px;padding:0 3px;line-height:1}
.ib:hover{color:var(--ink)}
.t.add{border-style:dashed;display:flex;align-items:center;justify-content:center;cursor:pointer;color:var(--acc);font-weight:600;font-size:14px;min-height:98px;font-family:inherit}
.t.add:disabled{color:var(--mut);cursor:default}
.dbg-leg span{cursor:pointer;user-select:none}
.dbg-leg span.off{opacity:.4;text-decoration:line-through}
.errtxt{color:var(--err)}
.api code{font-size:12px;background:#eef1f4;padding:1px 4px;border-radius:3px}
.api td:first-child code{white-space:nowrap}
.api table{margin-bottom:6px}
.big.on{color:var(--acc)}
.stobar{height:10px;background:#eef1f4;border-radius:5px;overflow:hidden;display:flex;margin:6px 0 8px}
.stobar>div{height:100%}
/* ---- split ACs (IR) ---- */
.seg{display:inline-flex;border:1px solid #c8d0d7;border-radius:7px;overflow:hidden;flex-wrap:wrap}
.seg button{border:0;background:#fff;padding:6px 10px;font-size:13px;cursor:pointer;border-right:1px solid #c8d0d7;white-space:nowrap}
.seg button:last-child{border-right:0}
.seg.fill{display:flex;flex-wrap:nowrap}
.seg.fill button{flex:1 1 auto;padding:6px 6px}
.seg button.on{background:var(--acc);color:#fff}
.seg button:disabled{opacity:.45;cursor:default}
.pwr.sm{width:56px;height:56px;font-size:24px}
.comp{display:inline-flex;align-items:center;gap:8px;font-size:13px;color:var(--mut)}
.comp svg{width:26px;height:26px;flex:none;color:#b0b8c0}
.comp.run{color:var(--ink)}
.comp.run svg{color:#1f78c8;animation:spin 1s linear infinite}
.comp.sm svg{width:18px;height:18px}
@keyframes spin{to{transform:rotate(360deg)}}
details summary{cursor:pointer;color:var(--mut);font-size:13px;margin-top:8px}
.modal{position:fixed;inset:0;background:rgba(0,0,0,.35);display:none;align-items:center;justify-content:center;z-index:10}
.modal.on{display:flex}
.dlg{background:#fff;border-radius:10px;padding:16px;max-width:480px;width:calc(100% - 28px)}
.dlg h3{margin:0 0 10px;font-size:15px}
.toast{position:fixed;top:60px;right:14px;background:#16202a;color:#fff;padding:8px 14px;border-radius:6px;font-size:13px;display:none}
</style></head><body>
<header>
  <div><h1>CH-HRV3.5KDC — Ventilation</h1><div class="sub" id="hdrSub">HKL-EA8 · Modbus RTU</div></div>
  <span class="pill"><span class="dot bad" id="linkDot"></span><span id="linkTxt">connecting…</span></span>
  <span class="pill" id="hdrState">—</span>
  <span class="pill" id="hpPill0" style="display:none;cursor:pointer" title="Heat pump manager (WPM) · opens the Heat pump tab" onclick="hpOpen(0)"><span class="dot bad" id="hpDot0"></span><span id="hpPillTxt0"></span></span>
  <span class="pill" id="hpPill1" style="display:none;cursor:pointer" title="Heat pump manager (WPM) · opens the Heat pump tab" onclick="hpOpen(1)"><span class="dot bad" id="hpDot1"></span><span id="hpPillTxt1"></span></span>
  <span class="pill" id="hdrTime">—</span>
  <span class="sp"></span>
  <a href="#" onclick="show('manual');return false">Manual</a>
  <a href="/relays">Relays</a>
</header>

<nav id="nav">
  <button data-t="dash" class="on">HRV Dashboard</button>
  <button data-t="settings">HRV settings</button>
  <button data-t="auto">HRV Automation</button>
  <button data-t="energy">HRV Energy</button>
  <button data-t="splits">Split ACs</button>
  <button data-t="bsmt">Basement</button>
  <button data-t="hp">Heat pump</button>
  <button data-t="tg">Telegram</button>
  <button data-t="dbg">Debug</button>
  <button data-t="adv">Advanced / Modbus</button>
  <button data-t="manual">Manual</button>
</nav>

<main>
<!-- ================= DASHBOARD ================= -->
<section class="tab on" id="dash">
  <div class="temps" style="margin-bottom:12px">
    <div class="t"><div class="lbl">Return air (RA) <span class="reg">R12</span></div><div class="big" id="tRA">--</div><div class="mut">from the rooms</div></div>
    <div class="t"><div class="lbl">Fresh air (FR) <span class="reg">R15</span></div><div class="big" id="tFR">--</div><div class="mut">intake from outdoors</div></div>
    <div class="t"><div class="lbl">Supply air (SA) <span class="reg">R14</span></div><div class="big" id="tSA">--</div><div class="mut">into the rooms</div></div>
    <div class="t"><div class="lbl">Exhaust air (OA) <span class="reg">R13</span></div><div class="big" id="tOA">--</div><div class="mut">out to outdoors</div></div>
  </div>
  <div class="grid">
    <div class="card">
      <h3>Power <span class="reg">R9</span></h3>
      <div class="power">
        <button class="pwr" id="pwr" onclick="togglePower()">⏻</button>
        <div><div class="big" id="pwrTxt" style="font-size:24px">--</div>
        <div class="mut" id="modeTxt"></div></div>
      </div>
      <div class="row mut" style="margin-top:12px">External on/off input <span class="reg">R16</span>: <b id="extIn">--</b></div>
    </div>
    <div class="card">
      <h3>ByPass cond <span class="reg">relay 1 · R18 B1</span></h3>
      <div class="row" style="justify-content:space-between;margin-top:0">
        <div class="big" id="acBig" style="font-size:24px">--</div>
        <label class="row" style="margin:0;cursor:pointer" title="Turn ByPass cond on or off. The other settings are in HRV Automation.">
          <span class="mut" id="acDashLbl">Off</span>
          <span class="switch"><input type="checkbox" id="acDashOn" onchange="acToggle(this)"><span class="slider"></span></span></label>
      </div>
      <div class="mut" id="acWhy"></div>
      <div class="flags" style="margin-top:8px" id="acRelay"></div>
      <table style="margin-top:8px">
        <tr><td>Cools when</td><td id="acTgt">--</td></tr>
        <tr><td>Relay state for</td><td id="acSince">--</td></tr>
      </table>
      <div class="note warn" id="acWarn" style="display:none"></div>
      <div class="row"><a href="#" onclick="show('auto');$('acCard').scrollIntoView({behavior:'smooth'});return false">Settings</a></div>
    </div>
    <div class="card" style="grid-column:span 2;min-width:0">
      <h3>Fan speed <span><span class="reg">R10</span> <span class="reg">R11</span></span></h3>
      <div class="row"><label><input type="checkbox" id="linkFans" checked onchange="localStorage.linkFans=this.checked?1:0;renderFans()"> Same speed for both fans</label></div>
      <div><b>Supply</b> <span class="mut" id="supCode"></span></div>
      <div class="speeds" id="spSup"></div>
      <div id="exhBlock"><b>Exhaust</b> <span class="mut" id="exhCode"></span>
      <div class="speeds" id="spExh"></div></div>
      <div class="row" style="margin-top:8px">
        <span class="mut">Presets:</span>
        <button class="btn" onclick="preset(2,2)">Night (2)</button>
        <button class="btn" onclick="preset(5,5)">Normal (5)</button>
        <button class="btn" onclick="preset(10,10)">Max (10)</button>
        <button class="btn" onclick="preset(4,6)">Overpressure (S4 / E6)</button>
      </div>
      <div class="row" style="margin-top:8px">
        <span class="mut">Modes:</span>
        <button class="btn" id="prBoost" onclick="prSet('boost')">🚀 Boost</button>
        <button class="btn" id="prAway" onclick="prSet('away')">🏖 Away</button>
        <button class="btn" id="prStop" onclick="prSet('stop')" style="display:none">⏹ Stop and go back</button>
      </div>
      <div class="note" id="prNote" style="display:none"></div>
    </div>
    <div class="card">
      <h3>Status <span class="reg">R18 / R19 / R22</span></h3>
      <div class="flags" id="flags"></div>
      <table style="margin-top:10px">
        <tr><td>Bypass window</td><td id="bpWin">--</td></tr>
        <tr><td>Electric heater stage</td><td id="heater">--</td></tr>
        <tr><td>Defrost mode</td><td id="dMode">--</td></tr>
        <tr><td>CO₂ on/off signal <span class="reg">R17</span></td><td id="co2sig">--</td></tr>
      </table>
    </div>
    <div class="card">
      <h3>Errors <span class="reg">R20</span></h3>
      <div class="flags" id="errs"></div>
      <div class="mut" style="margin-top:8px">Bits: B2 outdoor sensor, B3 defrost sensor, B4 room sensor, B5 EEPROM.</div>
    </div>
    <div class="card">
      <h3>Heat recovery now</h3>
      <div class="big" id="eff">--</div>
      <div class="bar"><div id="effBar" style="width:0"></div></div>
      <table style="margin-top:8px">
        <tr><td>Heat kept</td><td id="liveKept">--</td></tr>
        <tr><td>Heat lost</td><td id="liveLost">--</td></tr>
        <tr><td>Fans</td><td id="liveFan">--</td></tr>
        <tr><td>Exhaust side</td><td id="effExh">--</td></tr>
        <tr><td>Free cooling</td><td id="liveCool">--</td></tr>
      </table>
      <div class="mut" style="margin-top:6px">Efficiency = (SA − FR) / (RA − FR), supply side. Exhaust side = (RA − OA) / (RA − FR). Free cooling = 0.335 × supply airflow × (RA − FR) while the bypass is open. Power uses the airflow table in Energy.</div>
    </div>
    <div class="card">
      <h3>Split ACs <span class="reg">IR</span></h3>
      <table id="splDash"></table>
      <div class="row"><a href="#" onclick="show('splits');return false">Control and settings</a></div>
    </div>
  </div>
</section>

<!-- ================= SPLIT ACs (IR) ================= -->
<section class="tab" id="splits">
  <div class="note">Each air conditioner has its own IR LED, wired through one board relay. To send, the controller closes that relay, sends the command on the IR output and opens the relay again.
    IR is one-way: the controller shows the last command it sent. Changes made with the handheld remote are not seen; use <b>Send again</b> to bring an AC back to the shown state.
    Compressor feedback (Settings of each AC): a relay on the compressor's 220 V closes input X<i>n</i> (n = the AC's relay), so the card shows whether the compressor really runs.</div>
  <div class="grid" id="splGrid"></div>
  <div class="row" style="margin-top:12px"><button class="btn" id="splAddBtn" onclick="splAdd()">+ Add air conditioner</button> <span class="mut" id="splFree"></span></div>
</section>

<!-- ================= BASEMENT VENT ================= -->
<section class="tab" id="bsmt">
  <div class="note warn" id="bsMsgTop" style="display:none"></div>
  <div class="temps" id="bsCards"></div>
  <div class="card" style="margin-top:12px">
    <h3>Basement fan <span class="reg">relay 8</span></h3>
    <div class="row"><span class="flag" id="bsStFlag">—</span> <span id="bsWhy" class="mut"></span></div>
    <div class="row" style="margin-top:10px">
      <div class="seg" id="bsMode"><button data-m="auto">Auto</button><button data-m="off">Off</button><button data-m="run">Run <span id="bsRunLbl">60</span> min</button></div>
      <span class="mut" id="bsRunTxt"></span>
    </div>
    <div class="mut" style="margin-top:6px">Auto runs the fan by the goals below. Off keeps it off until Auto is pressed again. Run turns it on for a while whatever the sensors say, then goes back to Auto.</div>
  </div>

  <div class="row" style="justify-content:space-between;margin-top:12px">
    <div class="ev-seg" id="bsRange">
      <button data-r="today" class="on">Today</button><button data-r="yday">Yesterday</button>
      <button data-r="week">Week</button><button data-r="month">Month</button><button data-r="year">Year</button>
    </div>
    <div class="row" style="margin:0">
      <span class="mut" id="bsStore"></span>
      <button class="btn dng" onclick="bsClear()">Clear basement history</button>
    </div>
  </div>
  <div class="note warn" id="bsMsg" style="display:none"></div>
  <div class="card">
    <h3>Humidity <span class="row" style="margin:0;gap:10px"><span class="mut" style="text-transform:none;letter-spacing:0" id="bsHumSub"></span>
      <span class="ev-seg" id="bsHumSel"><button data-h="rh" class="on">RH %</button><button data-h="ah">AH g/m³</button></span></span></h3>
    <div class="ev-legend" id="bsHumLeg"></div>
    <div class="ev-chart" id="bsHum"></div>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>Temperature <span class="mut" style="text-transform:none;letter-spacing:0" id="bsTempSub"></span></h3>
    <div class="ev-legend" id="bsTempLeg"></div>
    <div class="ev-chart" id="bsTemp"></div>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>Statistics <span class="mut" style="text-transform:none;letter-spacing:0" id="bsStSub"></span></h3>
    <div id="bsStats"></div>
  </div>

  <div class="grid" style="margin-top:12px">
    <div class="card">
      <h3>Goals</h3>
      <div class="row"><label class="switch"><input type="checkbox" id="bsOn"><span class="slider"></span></label> <b>Enabled</b></div>
      <div class="note warn" id="bsSplWarn" style="display:none">Relay 8 is used by a split AC. Move that AC to another relay on the Split ACs tab before enabling.</div>
      <table style="margin-top:8px">
        <tr><td colspan="2"><label><input type="checkbox" id="bsDry"> <b>Drying</b></label></td></tr>
        <tr><td>Basement humidity above</td><td><input type="number" id="bsRhTgt" min="30" max="90"> % RH</td></tr>
        <tr><td>Stop when it is down by</td><td><input type="number" id="bsRhHyst" min="1" max="20"> %</td></tr>
        <tr><td>Outdoor air drier by at least</td><td><input type="number" id="bsDAH" min="0.2" max="5" step="0.1"> g/m³</td></tr>
        <tr><td>Hysteresis</td><td><input type="number" id="bsDHyst" min="0.1" max="3" step="0.1"> g/m³</td></tr>
        <tr><td colspan="2" style="padding-top:12px"><label><input type="checkbox" id="bsTempOn"> <b>Temperature</b></label></td></tr>
        <tr><td>Keep the basement between</td><td style="white-space:nowrap"><input type="number" id="bsTLo" min="0" max="25" style="width:60px"> – <input type="number" id="bsTHi" min="5" max="35" style="width:60px"> °C</td></tr>
        <tr><td>Outdoor cooler / warmer by at least</td><td><input type="number" id="bsDT" min="1" max="15"> °C</td></tr>
        <tr><td>Hysteresis</td><td><input type="number" id="bsTHyst" min="0" max="5"> °C</td></tr>
      </table>
      <div class="mut" style="margin-top:6px">Drying: ON when the basement RH is above the target and the outdoor air holds less water (absolute humidity, AH) by the margin.
        It does not run when the outdoor air would take the basement below or above the temperature range.<br>
        Temperature: cools with cooler outdoor air above the range, warms with warmer outdoor air below it, but only with outdoor air that is drier than the basement air,
        so warm summer air never condenses on cold walls.</div>
      <div class="row"><button class="btn pri" onclick="saveBs()">Save</button></div>
    </div>
    <div class="card">
      <h3>Limits</h3>
      <table>
        <tr><td>Outdoor not below</td><td><input type="number" id="bsToMin" min="-30" max="20"> °C</td></tr>
        <tr><td>Min on / off time</td><td><input type="number" id="bsHold" min="0" max="240"> min</td></tr>
        <tr><td>Max run per day</td><td><input type="number" id="bsMaxDay" min="0" max="1440" step="10"> min <span class="mut">0 = no limit</span></td></tr>
        <tr><td><label><input type="checkbox" id="bsHrs" onchange="bsHrsUi()"> Only between</label></td>
          <td style="white-space:nowrap"><input type="time" id="bsFrom"> – <input type="time" id="bsTo"></td></tr>
        <tr><td>Run button</td><td><input type="number" id="bsRunMin" min="5" max="480" step="5"> min</td></tr>
      </table>
      <div class="mut" style="margin-top:6px">The relay opens on a sensor error, when the vent is disabled and after a controller restart. Relay 8 is locked on the Relays page and for split ACs while this is enabled.</div>
      <div class="row"><button class="btn pri" onclick="saveBs()">Save</button></div>
    </div>
    <div class="card">
      <h3>Sensors <span class="reg">RS485</span></h3>
      <table>
        <tr><td>Basement sensor address</td><td><input type="number" id="bsAIn" min="1" max="247"></td></tr>
        <tr><td>Outdoor sensor address</td><td><input type="number" id="bsAOut" min="1" max="247"></td></tr>
        <tr><td>Read with</td><td><select id="bsFc"><option value="4">FC04 input registers</option><option value="3">FC03 holding registers</option></select></td></tr>
        <tr><td>Temperature register</td><td><input type="number" id="bsReg" min="0" max="65535"> <span class="mut">humidity is the next one</span></td></tr>
      </table>
      <div id="bsSenTbl" style="margin-top:8px"></div>
      <div class="note" style="margin-bottom:0">XY-MD02 / SHT20 type sensors on the same A/B pair as the HRV. They must use the HRV's line settings (4800 8N1) and an address of their own (not 14).
        Set address and baud once from a PC with a USB-RS485 adapter; the controller only reads them, every 10 s while the vent is enabled.</div>
      <div class="row"><button class="btn pri" onclick="saveBs()">Save</button></div>
    </div>
  </div>
  <div class="mut" style="margin-top:8px">History: one record per 5 minutes (31 days) and one per day (10 years), written while the vent is enabled and the controller knows the time.
    Shaded columns in the charts show when the fan ran.</div>
</section>

<!-- ================= SETTINGS ================= -->
<section class="tab" id="settings">
  <div class="note">Values are read from the unit. Changed fields are highlighted. <b>Apply</b> writes only the changed registers, then reads them back to confirm.</div>
  <div class="card">
    <table id="setTbl"></table>
    <div class="row" style="margin-top:10px">
      <button class="btn pri" onclick="applySettings()">Apply changes</button>
      <button class="btn" onclick="renderSettings()">Revert</button>
      <button class="btn" onclick="restoreDefaults()">Fill factory defaults</button>
      <span class="mut" id="setMsg"></span>
    </div>
  </div>
  <div class="grid" style="margin-top:12px">
    <div class="card">
      <h3>Bypass preview</h3>
      <div id="bpPreview"></div>
      <div class="bypass-vis">Bypass opens when X ≤ FR (outdoor) &lt; X + Y (manual p.19). Not used when SW4-2 is ON (bypass by dry contact, see ByPass cond in HRV Automation).</div>
    </div>
    <div class="card">
      <h3>Restricted <span class="reg">R8 / R21</span></h3>
      <table>
        <tr><td>Modbus address</td><td><b id="curAddr">--</b></td><td><input type="number" min="1" max="16" id="newAddr"></td><td><button class="btn dng" onclick="changeAddr()">Change</button></td></tr>
        <tr><td>Model selection</td><td><b id="model">--</b></td><td colspan="2" class="mut">Read-only here. A wrong model changes fan curves.</td></tr>
      </table>
    </div>
  </div>
</section>

<!-- ================= AUTOMATION ================= -->
<section class="tab" id="auto">
  <div class="note warn">These features run on the ESP32, not on the HRV. They work only while the controller is powered and connected.</div>
  <div class="grid">
    <div class="card">
      <h3>Auto-restart after power loss</h3>
      <div class="row"><label class="switch"><input type="checkbox" id="rstOn"><span class="slider"></span></label> <b>Enabled</b></div>
      <div class="mut">The controller remembers the last state (on/off and fan speeds), including changes made on the wall controller. When the link comes back after an outage and the unit differs from that state, the controller writes it back.</div>
      <table style="margin-top:8px">
        <tr><td>Stored state</td><td id="stored">--</td></tr>
        <tr><td>Last restore</td><td id="lastRst">never</td></tr>
        <tr><td>Restore delay after link up</td><td><input type="number" id="rstDelay" min="0" max="600"> s</td></tr>
      </table>
      <div class="row"><button class="btn pri" onclick="saveRst()">Save</button></div>
    </div>

    <div class="card">
      <h3>Boost and Away</h3>
      <div class="mut">Started from the HRV Dashboard or the Telegram bot. Both remember the state before (on/off and speeds) and go back to it when they end.</div>
      <table style="margin-top:8px">
        <tr><td><b>🚀 Boost</b> speed</td><td style="white-space:nowrap">S <input type="number" id="prBs" min="1" max="10" style="width:52px"> / E <input type="number" id="prBe" min="1" max="10" style="width:52px"></td></tr>
        <tr><td>for</td><td><input type="number" id="prBm" min="5" max="240" step="5"> min, then back</td></tr>
        <tr><td><b>🏖 Away</b> speed</td><td style="white-space:nowrap">S <input type="number" id="prAs" min="1" max="10" style="width:52px"> / E <input type="number" id="prAe" min="1" max="10" style="width:52px"></td></tr>
        <tr><td></td><td class="mut">until stopped</td></tr>
      </table>
      <div class="mut" style="margin-top:6px">Temperature rules pause while a mode runs. A manual change (web, bot or wall controller) or a weekly timer switch ends the mode and keeps the new state. If the controller restarts during Boost, it goes back once the time is synced.</div>
      <div class="row"><button class="btn pri" onclick="savePr()">Save</button></div>
    </div>

    <div class="card" id="acCard">
      <h3>ByPass cond (free cooling by bypass)</h3>
      <div class="row"><label class="switch"><input type="checkbox" id="acOn"><span class="slider"></span></label> <b>Enabled</b></div>
      <div class="row" id="acAutoSt"></div>
      <div class="mut">Closes relay 1 (bypass dry contact) when the room is too warm and the outdoor air is cool enough. Fresh air then goes straight into the rooms past the heat exchanger.
        ByPass cond wins over the weekly timer: while cooling is needed, the unit stays on even if the timer says OFF (and is switched on if it is off). When cooling is no longer needed, the timer is in charge again.
        Turning the unit OFF by hand stops cooling until the next timer ON or a manual ON.</div>
      <table style="margin-top:8px">
        <tr><td>Desired room temperature (RA)</td><td><input type="number" id="acTgtIn" step="1" min="10" max="35"> °C</td></tr>
        <tr><td>Outdoor (FR) cooler than room by at least</td><td><input type="number" id="acD" step="1" min="0" max="15"> °C</td></tr>
        <tr><td>Hysteresis</td><td><input type="number" id="acHyst" step="1" min="0" max="5"> °C</td></tr>
        <tr><td>Min hold time</td><td><input type="number" id="acHold" min="0" max="240"> min</td></tr>
        <tr><td><label><input type="checkbox" id="acHrs" onchange="acHrsUi()"> Only between</label></td>
          <td style="white-space:nowrap"><input type="time" id="acFrom"> – <input type="time" id="acTo"></td></tr>
      </table>
      <div class="mut" style="margin-top:6px">ON: RA &gt; desired and FR ≤ RA − delta. OFF: RA ≤ desired − hysteresis or FR &gt; RA − delta + hysteresis.
        The relay opens on a sensor error (R20), when the link is lost, and after a controller restart.</div>
      <div class="note warn">Needs DIP switch SW4-2 = ON (bypass by dry contact). With it, the unit runs the fans at high speed while the bypass is open and does not use its own bypass window (R2/R3). Relay 1 is locked on the Relays page while this is enabled.</div>
      <div class="row"><button class="btn pri" onclick="saveAc()">Save</button></div>
    </div>

    <div class="card" style="grid-column:span 2;min-width:0">
      <h3>Fan control by outdoor (FR) / return (RA) temperature</h3>
      <div class="row"><label class="switch"><input type="checkbox" id="rulesOn"><span class="slider"></span></label> <b>Enabled</b>
        <span class="mut">— speeds change only when another rule takes over, so a manual change stays until then. Only while the unit is ON.</span></div>
      <div class="mut" style="margin:6px 0">Rules are checked top to bottom; the first match sets the speeds. Ranges are “from ≤ value &lt; to”, an empty field means any.</div>
      <div style="overflow-x:auto"><table id="rules"></table></div>
      <div class="row">
        <button class="btn" onclick="addRule()">+ Add rule</button>
        Hysteresis <input type="number" id="hyst" step="0.5" min="0" max="5"> °C
        Min hold time <input type="number" id="hold" min="0" max="240"> min
        No rule matches: <select id="fb"><option value="0">keep current speed</option><option value="1">Normal (5/5)</option></select>
        <button class="btn pri" onclick="saveRules()">Save rules</button>
      </div>
    </div>
  </div>

  <div class="card" style="margin-top:12px">
    <h3>Weekly timer <span class="mut" style="text-transform:none;letter-spacing:0" id="clock"></span></h3>
    <div class="row"><label class="switch"><input type="checkbox" id="timerOn" onchange="renderTimer()"><span class="slider"></span></label> <b>Enabled</b>
      <span class="mut">— up to 2 ON/OFF periods per day. An OFF time earlier than the ON time means OFF on the next day (e.g. ON 18:00, OFF 09:00). At ON time the unit turns on with the fan speeds last set on the Dashboard (or by the temperature rules, if enabled); at OFF time it turns off. Saving applies the schedule immediately.</span></div>
    <div class="note warn">Time comes from NTP (Europe/Kyiv). If the time is unknown, the timer does nothing. Do not run the wall controller's own weekly timer at the same time.</div>
    <div style="overflow-x:auto"><table id="timerTbl"></table></div>
    <div class="row" style="margin-top:8px">
      <button class="btn" onclick="copyDay(0,[1,2,3,4])">Copy Monday → Tue–Fri</button>
      <button class="btn" onclick="copyDay(0,[1,2,3,4,5,6])">Copy Monday → all days</button>
      <button class="btn" onclick="copyDay(5,[6])">Copy Saturday → Sunday</button>
      <span style="flex:1"></span>
      <button class="btn pri" onclick="saveTimer()">Save timer</button>
    </div>
    <div class="row mut">Manual change: <select id="rev"><option value="0">keep until the next timer event</option><option value="60">revert after 1 h</option><option value="120">revert after 2 h</option><option value="240">revert after 4 h</option></select></div>
    <div class="row">Next event: <b id="nextEv">—</b> <span class="mut" style="margin-left:14px">Last timer action:</span> <b id="tmrLast">—</b></div>
  </div>
</section>

<!-- ================= ENERGY ================= -->
<section class="tab" id="energy">
  <div class="row" style="justify-content:space-between">
    <div class="ev-seg" id="evRange">
      <button data-r="24h" class="on">24 h</button><button data-r="7d">7 days</button>
      <button data-r="30d">30 days</button><button data-r="12m">12 months</button>
    </div>
    <div class="row" style="margin:0">
      <span class="mut" id="evStore"></span>
      <button class="btn" onclick="location.href='/api/csv?range='+EV.range">Download CSV</button>
      <button class="btn dng" onclick="clearHistory()">Clear history</button>
    </div>
  </div>
  <div class="note warn" id="evMsg" style="display:none"></div>
  <div class="ev-tiles" id="evTiles"></div>
  <div class="card">
    <h3>Temperatures <span class="mut" style="text-transform:none;letter-spacing:0" id="evTempSub"></span></h3>
    <div class="ev-legend" id="evTempLeg"></div>
    <div class="ev-chart" id="evTemp"></div>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>Heat kept vs lost <button class="btn" id="evTblBtn" onclick="evToggleTable()">Show table</button></h3>
    <div class="ev-legend" id="evEnLeg"></div>
    <div class="ev-chart" id="evEn"></div>
    <div id="evTbl" style="display:none;max-height:260px;overflow:auto;margin-top:8px"></div>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>Heat recovery efficiency <span class="mut" style="text-transform:none;letter-spacing:0">heating time only; bypass and defrost excluded</span></h3>
    <div class="ev-chart" id="evEff"></div>
  </div>
  <div class="grid" style="margin-top:12px">
    <div class="card">
      <h3>Prices</h3>
      <table>
        <tr><td>Heat price <span class="mut">(what 1 kWh of heating costs you)</span></td><td><input type="number" id="evHeatP" step="0.01" onchange="renderEnergy()"> ₴/kWh</td></tr>
        <tr><td>Electricity price <span class="mut">(fans)</span></td><td><input type="number" id="evElP" step="0.01" onchange="renderEnergy()"> ₴/kWh</td></tr>
      </table>
      <div class="row"><button class="btn pri" onclick="saveEnergy()">Save</button></div>
      <div class="mut" style="margin-top:8px">Calculated every poll from the four temperatures and the current fan speeds (R10/R11):<br>
        kept = 0.335 × supply airflow × (SA − FR)<br>
        lost = 0.335 × supply airflow × (RA − SA)<br>
        kept + lost is what heating the outdoor air (FR) to room temperature would take without the HRV.
        Counted only while heating (FR below RA), not during defrost (R18 B3) or with the bypass open (R18 B1).
        Free cooling while the bypass is open is shown live on the HRV Dashboard; it is not stored in the history.
        Only sensible heat; moisture recovery is not counted, so real savings are a bit higher.</div>
    </div>
    <div class="card">
      <h3>Airflow and fan power per speed</h3>
      <div class="mut" style="margin-bottom:6px">Defaults are estimates (straight line to 350 m³/h). Replace with measured values if you have them. Fan W is for both fans together.</div>
      <div style="max-height:300px;overflow:auto"><table id="evFlowTbl"></table></div>
      <div class="row"><button class="btn pri" onclick="saveEnergy()">Save</button> <button class="btn" onclick="flowDefaults()">Fill defaults</button></div>
    </div>
  </div>
</section>

<!-- ================= HEAT PUMP ================= -->
<section class="tab" id="hp">
  <div class="row" style="margin-top:0;margin-bottom:12px"><div class="seg" id="hpSel"><button data-i="0" class="on">House HP</button><button data-i="1">Garage HP</button></div>
    <span class="mut" id="hpSelNote"></span></div>
  <div class="note warn" id="hpMsgTop" style="display:none"></div>
  <div class="note err" id="hpFault" style="display:none"></div>
  <div class="temps c5" id="hpTemps"></div>
  <div class="grid" style="margin-top:12px">
    <div class="card">
      <h3>State <span class="reg">R14 · R94 · R134</span></h3>
      <div class="big" id="hpSt" style="font-size:24px">--</div>
      <div class="mut" id="hpStSub"></div>
      <table style="margin-top:8px">
        <tr><td>Operating mode</td><td id="hpMode">--</td></tr>
        <tr><td>Hot water block</td><td id="hpBlock">--</td></tr>
        <tr><td>Link</td><td id="hpLink">--</td></tr>
      </table>
    </div>
    <div class="card">
      <h3>Outputs and inputs <span class="reg">coils 56–99</span></h3>
      <div class="comp" id="hpComp"></div>
      <div class="flags" id="hpOuts" style="margin-top:10px"></div>
      <div class="mut" style="margin-top:10px">Inputs</div>
      <div class="flags" id="hpIns" style="margin-top:4px"></div>
    </div>
    <div class="card">
      <h3>Today</h3>
      <table id="hpToday"></table>
      <div class="mut" style="margin-top:6px" id="hpTodayNote"></div>
    </div>
  </div>

  <div class="note warn" id="hpCtlOff" style="display:none;margin-top:12px">Control needs a link to the WPM.</div>
  <div class="grid" style="margin-top:12px" id="hpCtl">
    <div class="card">
      <h3>Operating mode <span class="reg">R134</span></h3>
      <div class="seg fill" id="hpModeSeg"><button data-m="1">Auto</button><button data-m="0">Summer</button><button data-m="2">Vacation</button><button data-m="3">Party</button><button data-m="4">2nd heat gen.</button></div>
      <table style="margin-top:8px">
        <tr><td>Vacation for <span class="reg">R136</span></td><td><input type="number" id="hpVac" min="1" max="150"> days</td></tr>
        <tr><td>Party for <span class="reg">R135</span></td><td><input type="number" id="hpParty" min="1" max="72"> h</td></tr>
      </table>
      <div class="mut" style="margin-top:6px">Auto: heating and hot water by the heating curve. Summer: heating off, hot water still runs.
        Vacation: lowered heating for the days set. Party: no lowering for the hours set. 2nd heat generator: the electric heater heats alone.
        Vacation and Party use the number next to them; the WPM goes back to Auto when it runs out.</div>
    </div>
    <div class="card" id="hpDhwCard">
      <h3>Hot water <span class="reg">R149 · R131 · block 192–207</span></h3>
      <div class="row" style="justify-content:space-between;margin-top:0">
        <span id="hpDhwSt" class="flag">--</span>
        <button class="btn" id="hpDhwBtn" onclick="hpDhw()">Stop hot water</button>
      </div>
      <table style="margin-top:8px">
        <tr><td>Target temperature</td><td><input type="number" id="hpDhwT" min="20" max="85" data-k="dhwT"> °C</td></tr>
        <tr><td>Hysteresis</td><td><input type="number" id="hpDhwH" min="2" max="15" data-k="dhwH"> K</td></tr>
      </table>
      <div class="mut" style="margin-top:6px">Stop = a hot water block over the whole day, every day, until Resume. The WPM's own block times are saved first and written back on Resume.
        It does not change the operating mode.</div>
      <div class="row"><button class="btn pri" onclick="hpSetApply('hpDhwCard')">Apply</button></div>
    </div>
    <div class="card" id="hpHeatCard">
      <h3>Heating <span class="reg">R129 · R142 · R130 · R22</span></h3>
      <table>
        <tr><td>Parallel shift</td><td style="white-space:nowrap"><button class="btn" onclick="hpShift(-1)">−</button>
          <input type="number" id="hpShift" min="-19" max="19" data-k="shift" style="width:60px"> <button class="btn" onclick="hpShift(1)">+</button> K</td></tr>
        <tr><td>Heating curve end point</td><td><input type="number" id="hpEnd" min="20" max="70" data-k="end"> °C</td></tr>
        <tr><td>Fixed setpoint</td><td><input type="number" id="hpFix" min="18" max="60" data-k="fix"> °C</td></tr>
        <tr><td>Hysteresis</td><td><input type="number" id="hpHyst" min="0.5" max="5" step="0.1" data-k="hyst"> K</td></tr>
      </table>
      <div class="mut" style="margin-top:6px">Parallel shift moves the whole heating curve up or down (+1 K ≈ 1 K warmer return water). The end point is the return
        temperature at −20 °C outdoors. The fixed setpoint is used only when the WPM is set to fixed-value control.</div>
      <div class="row"><button class="btn pri" onclick="hpSetApply('hpHeatCard')">Apply</button></div>
    </div>
  </div>
  <div class="mut" style="margin-top:6px">Changed fields are highlighted. Apply writes only those, one register at a time (FC06), and reads each back.
    Before a write the controller checks that the current value is in the expected range, so a wrong scale cannot write nonsense. Every change is logged.</div>

  <div class="row" style="justify-content:space-between;margin-top:12px">
    <div class="ev-seg" id="hpRange">
      <button data-r="today" class="on">Today</button><button data-r="yday">Yesterday</button>
      <button data-r="week">Week</button><button data-r="month">Month</button>
    </div>
    <div class="row" style="margin:0">
      <span class="mut" id="hpStore"></span>
      <button class="btn dng" onclick="hpClear()">Clear heat pump history</button>
    </div>
  </div>
  <div class="note warn" id="hpMsg" style="display:none"></div>
  <div class="card">
    <h3>Temperatures <span class="mut" style="text-transform:none;letter-spacing:0" id="hpTempSub"></span></h3>
    <div class="ev-legend" id="hpTempLeg"></div>
    <div class="ev-chart" id="hpTemp"></div>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>Operation <span class="mut" style="text-transform:none;letter-spacing:0" id="hpOpSub"></span></h3>
    <div class="ev-legend" id="hpOpLeg"></div>
    <div class="ev-chart" id="hpOp"></div>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>Statistics <span class="mut" style="text-transform:none;letter-spacing:0" id="hpStatSub"></span></h3>
    <div id="hpStats" style="overflow-x:auto"></div>
    <div class="mut" style="margin-top:6px" id="hpEstNote"></div>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>Faults and locks <span class="mut" style="text-transform:none;letter-spacing:0" id="hpEvSub"></span></h3>
    <div id="hpEvents"></div>
  </div>

  <div class="grid" style="margin-top:12px">
    <div class="card">
      <h3>Counters <span class="reg">R64–R71 · R228–R236</span></h3>
      <table id="hpHours"></table>
      <div class="mut" style="margin-top:6px" id="hpKwh"></div>
    </div>
    <div class="card">
      <h3>Estimates</h3>
      <table>
        <tr><td>Water flow, heating circuit</td><td><input type="number" id="hpFlow" min="0" max="10" step="0.1"> m³/h <span class="mut">0 = off</span></td></tr>
        <tr><td>Compressor electric power</td><td><input type="number" id="hpKw" min="0.1" max="20" step="0.1"> kW</td></tr>
        <tr><td>Electricity price</td><td id="hpPrice">--</td></tr>
      </table>
      <div class="mut" style="margin-top:6px">The WPM has no heat meter here, so the heat is estimated: 1.163 × water flow × (flow − return) kW while the compressor runs.
        Electricity = compressor run time × its power. COP = heat / electricity. They are shown as ≈ and hidden while the water flow is 0.
        Take the flow from the circulation pump's display or the commissioning report. Changes apply to new records only.</div>
      <div class="row"><button class="btn pri" onclick="saveHp()">Save</button></div>
    </div>
    <div class="card">
      <h3>Connection <span class="reg">RS485</span></h3>
      <div class="row"><label class="switch"><input type="checkbox" id="hpOn"><span class="slider"></span></label> <b>Read this heat pump manager</b></div>
      <table style="margin-top:8px">
        <tr><td>Name</td><td><input type="text" id="hpName" maxlength="15" style="width:150px"></td></tr>
        <tr><td>Modbus address</td><td><input type="number" id="hpAddr" min="1" max="247"></td></tr>
        <tr><td>Read registers with</td><td><select id="hpFc"><option value="3">FC03 holding registers</option><option value="4">FC04 input registers</option></select></td></tr>
        <tr><td>Address offset</td><td><select id="hpOfs"><option value="0">0 (number = address)</option><option value="-1">−1 (number − 1)</option></select></td></tr>
        <tr><td>Temperatures</td><td><select id="hpTs"><option value="0">×0.1 °C</option><option value="1">whole °C</option></select></td></tr>
        <tr><td>Settings with decimals <span class="mut">(hysteresis)</span></td><td><select id="hpDs"><option value="1">×0.1</option><option value="0">whole numbers</option></select></td></tr>
        <tr><td>Registers per request</td><td><input type="number" id="hpBlk" min="1" max="20"></td></tr>
        <tr><td>Read every</td><td><input type="number" id="hpPoll" min="5" max="120"> s</td></tr>
      </table>
      <div id="hpLinkTbl" style="margin-top:8px"></div>
      <div class="note" style="margin-bottom:0">Dimplex WPM (Carel pCO2, software H) with the LWPM 410 card, on the same A/B pair as the HRV.
        On the WPM: Menu + Enter → Modem: protocol Modbus, this address, 4800 baud. The address must differ from the HRV (14), the other heat pump and the basement sensors.
        With both heat pumps read, each keeps minute records for 4 days and hour records for 6 months (instead of 8 days and 12 months), so both fit in the heat pump flash; day records stay 5 years.
        Offset, temperature format and block size are settled once at commissioning (compare with the WPM display).</div>
      <div class="row"><button class="btn pri" onclick="saveHp()">Save</button></div>
    </div>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>Registers read <span class="mut" style="text-transform:none;letter-spacing:0" id="hpRawSub"></span></h3>
    <details><summary>Show all values (for commissioning)</summary><div id="hpRaw" style="margin-top:8px"></div></details>
  </div>
  <div class="mut" style="margin-top:8px">History per heat pump: minutes (8 days; 4 days while both heat pumps are read), hours (12 months; 6 months while both are read), days (5 years)
    and a log of state and fault changes (3 months), on a flash partition of their own; written while the WPM answers and the controller knows the time. Shaded columns show when the compressor ran.
</div>
</section>

<!-- ================= DEBUG ================= -->
<section class="tab" id="dbg">
  <div class="note warn" id="dbgHw" style="display:none"></div>
  <div id="dbgCards"></div>
  <div class="row" style="justify-content:space-between">
    <div class="ev-seg" id="dbgRange">
      <button data-r="today" class="on">Today</button><button data-r="yday">Yesterday</button>
      <button data-r="week">Week</button><button data-r="month">Month</button>
    </div>
    <div class="row" style="margin:0">
      <span class="mut" id="dbgStore"></span>
      <button class="btn dng" onclick="dbgClear()">Clear debug history</button>
    </div>
  </div>
  <div class="note warn" id="dbgMsg" style="display:none"></div>
  <div class="card">
    <h3>Inputs and temperatures <span class="mut" style="text-transform:none;letter-spacing:0" id="dbgSub"></span></h3>
    <div class="ev-legend dbg-leg" id="dbgLeg"></div>
    <div class="ev-chart" id="dbgChart"></div>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>Statistics <span class="mut" style="text-transform:none;letter-spacing:0" id="dbgStSub"></span></h3>
    <div id="dbgStats"></div>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>Input changes <span class="mut" style="text-transform:none;letter-spacing:0" id="dbgEvSub"></span></h3>
    <div id="dbgEv" style="max-height:340px;overflow:auto"></div>
  </div>
  <div class="mut" style="margin-top:8px">X1–X8 are the optocoupler inputs (input expander, I2C 0x26), checked every 100 ms. The NTCs are read by the ADS1115 (I2C 0x48),
    each one every 2 s. History is kept per input (minutes 8 days, hours 3 months, changes 1 month), so renaming or adding an input again keeps it.
    It is recorded whenever the controller knows the time, whether the HRV is on or not.</div>
</section>

<!-- ================= TELEGRAM ================= -->
<section class="tab" id="tg">
  <div class="note">The bot only makes outgoing HTTPS requests to api.telegram.org, so nothing at home is opened to the internet. It answers only the chats listed below and ignores everyone else.</div>
  <div class="grid">
    <div class="card">
      <h3>Bot connection <span class="flag" id="tgFlag" style="text-transform:none;letter-spacing:0">—</span></h3>
      <div class="row"><label class="switch"><input type="checkbox" id="tgOn"><span class="slider"></span></label> <b>Enabled</b></div>
      <table>
        <tr><td>Bot token</td><td><input type="text" id="tgTok" style="width:100%" autocomplete="off" spellcheck="false"></td></tr>
        <tr><td>Check for messages every</td><td style="white-space:nowrap"><input type="number" id="tgPoll" min="2" max="60"> s</td></tr>
      </table>
      <div class="mut" style="margin-top:4px">Create a bot with BotFather in Telegram (/newbot) and paste the token here. The saved token is never shown again; leave the field empty to keep it.</div>
      <table style="margin-top:8px">
        <tr><td>Last OK</td><td id="tgOk">—</td></tr>
        <tr><td>Last error</td><td id="tgErr">—</td></tr>
        <tr><td>Last message received</td><td id="tgUpd">—</td></tr>
        <tr><td>Messages sent / waiting</td><td id="tgSent">—</td></tr>
        <tr><td>Free memory</td><td id="tgHeap">—</td></tr>
      </table>
      <div class="row"><button class="btn pri" onclick="saveTg()">Save</button> <button class="btn" id="tgTestBtn" onclick="tgTest()">Send test message</button></div>
    </div>

    <div class="card">
      <h3>Allowed chats</h3>
      <div class="mut" style="margin-bottom:6px">Up to 10. Each person sends any message to the bot once; it shows up below as rejected; press Add, then Save. <b>Alerts</b> and <b>Report</b> choose who gets the notifications and the daily summary; every listed chat can use the commands.</div>
      <table id="tgChats"></table>
      <div class="note warn" id="tgRej" style="display:none"></div>
      <div class="row"><button class="btn pri" onclick="saveTg()">Save</button></div>
    </div>

    <div class="card">
      <h3>Notifications</h3>
      <table>
        <tr><td><label><input type="checkbox" id="tgEvLink"> Modbus link lost / restored</label></td><td></td></tr>
        <tr><td><label><input type="checkbox" id="tgEvBoot"> Controller restarted</label></td><td class="mut">with the reason</td></tr>
        <tr><td><label><input type="checkbox" id="tgEvSens"> Temperature sensor error for</label></td><td style="white-space:nowrap"><input type="number" id="tgSensMin" min="1" max="120"> min</td></tr>
        <tr><td><label><input type="checkbox" id="tgEvWall"> Changed on the wall controller</label></td><td></td></tr>
        <tr><td><label><input type="checkbox" id="tgEvFrost"> Frost risk: supply air (SA) below</label></td><td style="white-space:nowrap"><input type="number" id="tgFrostT" step="1" min="-20" max="20"> °C</td></tr>
        <tr><td><label><input type="checkbox" id="tgEvHot"> Hot room: return air (RA) above</label></td><td style="white-space:nowrap"><input type="number" id="tgHotT" step="1" min="15" max="40"> °C</td></tr>
        <tr><td><label><input type="checkbox" id="tgEvByp"> ByPass cond on / off</label></td><td class="mut">with the reason</td></tr>
        <tr><td><label><input type="checkbox" id="tgEvSpl"> Split AC switched off by its off timer</label></td><td></td></tr>
        <tr><td><label><input type="checkbox" id="tgEvFilt"> Filter reminder after</label></td><td style="white-space:nowrap"><input type="number" id="tgFiltH" min="100" max="9000" step="100"> h of running</td></tr>
        <tr><td colspan="2" class="mut" style="padding-left:24px"><span id="tgFiltUsed">—</span> <button class="btn" onclick="tgFiltReset()">Filter replaced</button></td></tr>
        <tr><td><label><input type="checkbox" id="tgEvBsRh"> Basement humidity above</label></td><td style="white-space:nowrap"><input type="number" id="tgBsRhMax" min="40" max="99" style="width:48px"> % for <input type="number" id="tgBsRhH" min="1" max="48" style="width:48px"> h</td></tr>
        <tr><td><label><input type="checkbox" id="tgEvBsCold"> Basement temperature below</label></td><td style="white-space:nowrap"><input type="number" id="tgBsColdT" step="1" min="-10" max="20"> °C</td></tr>
        <tr><td><label><input type="checkbox" id="tgEvBsLim"> Basement fan stopped by its daily limit</label></td><td></td></tr>
        <tr><td><label><input type="checkbox" id="tgEvBsSen"> Basement sensor not answering</label></td><td class="mut">for the sensor-error minutes above</td></tr>
        <tr><td><label><input type="checkbox" id="tgEvHpFlt"> Heat pump fault</label></td><td class="mut">and when it clears</td></tr>
        <tr><td><label><input type="checkbox" id="tgEvHpPres"> Heat pump pressure protection</label></td><td class="mut">low / high pressure (status 12–14)</td></tr>
        <tr><td><label><input type="checkbox" id="tgEvHpLock"> Heat pump locked</label></td><td><label class="mut"><input type="checkbox" id="tgEvHpEvu"> also the utility lock (EVU)</label></td></tr>
        <tr><td><label><input type="checkbox" id="tgEvHpCyc"> Heat pump short-cycling: more than</label></td><td style="white-space:nowrap"><input type="number" id="tgHpCycN" min="2" max="20" style="width:48px"> starts in an hour</td></tr>
        <tr><td><label><input type="checkbox" id="tgEvHpLink"> Heat pump manager link lost / restored</label></td><td></td></tr>
        <tr><td><label><input type="checkbox" id="tgEvHealth"> Controller health</label></td><td class="mut">free memory below 30 KB, storage over 90 % full</td></tr>
        <tr><td>Same event at most once per</td><td style="white-space:nowrap"><input type="number" id="tgRate" min="0" max="240"> min</td></tr>
      </table>
      <div class="row"><button class="btn pri" onclick="saveTg()">Save</button></div>
    </div>

    <div class="card">
      <h3>Reports</h3>
      <div class="row"><label class="switch"><input type="checkbox" id="tgRepOn"><span class="slider"></span></label> <b>Daily summary</b> at <input type="time" id="tgRepAt"></div>
      <div class="mut">Runtime, heat kept and lost, fan electricity, plus min / average / max of RA, SA and FR (outdoor), as a small table. With the basement vent: fan time and min / average / max of the basement and outdoor humidity and temperature. With the heat pump: compressor time and starts, heating / hot water time, average outdoor temperature, ≈ heat and COP. Sent once a day, only to the chats with <b>Report</b> on and only when the controller time is synced. /today answers with the same figures for today so far, /week with one row per day.</div>
      <div class="row"><button class="btn pri" onclick="saveTg()">Save</button></div>
    </div>

    <div class="card" style="grid-column:1/-1;min-width:0">
      <h3>Bot commands</h3>
      <div style="overflow-x:auto"><table>
        <tr><th>Command</th><th>What it does</th></tr>
        <tr><td><code>/start</code> · <code>/menu</code></td><td>Main menu: Status · Boost · Away · ByPass cond · Split ACs · Today · Week. Tapping a button opens that screen in the same message, with « Back to return</td></tr>
        <tr><td><code>/status</code></td><td>Unit on/off, fan speeds, RA / SA / OA / FR, active rule, timer and next switch, ByPass cond, split ACs, link. Buttons below the message: On · Off · Supply − / + · Exhaust − / + · Boost · Away (or Stop) · ByPass cond · Split ACs · Refresh</td></tr>
        <tr><td><code>/on</code> · <code>/off</code></td><td>Switch the unit, same as the power button on the HRV Dashboard</td></tr>
        <tr><td><code>/speed 5</code> · <code>/speed 5 4</code></td><td>Fan speed, supply [exhaust], levels 0–10</td></tr>
        <tr><td><code>/bypass</code></td><td>ByPass cond: state and reason, desired temperature, delta, hysteresis, hold time and allowed hours. Buttons: Enable / Disable · Desired − / + · Delta − / + · Hysteresis − / + · Hold − / + · Allowed hours (pick from / to or any time)</td></tr>
        <tr><td><code>/split</code></td><td>List of split ACs with their state; tap one to open its remote:<br>
          protocol ACs: On / Off · Mode · Temp − / + · Fan · Swing · Send<br>
          recorded commands: one button per command<br>
          off timer: 30 min · 1 h · 2 h · 4 h · Cancel<br>
          with compressor feedback on: 🌀 compressor running / ⏸ stopped, and for how long. After a button the message shows what was sent and when</td></tr>
        <tr><td><code>/boost</code> · <code>/away</code> · <code>/stop</code></td><td>Boost (high speed for a while, then back) or Away (low speed until stopped); /stop goes back to the state before. Also as buttons under /status</td></tr>
        <tr><td><code>/today</code> · <code>/week</code></td><td>Energy report for today so far (with min / avg / max temperatures), or a table with one row per day for the last 7 days</td></tr>
        <tr><td><code>/help</code></td><td>This list</td></tr>
      </table></div>
      <div class="mut" style="margin-top:6px">The commands are also in Telegram's <b>Menu</b> button next to the text field, so nothing has to be typed. Adding ACs, the IR scan, recording commands and relay assignment stay on the Split ACs tab (the scan needs the remote next to the controller). Every bot action is written to the log with the chat name.</div>
    </div>
  </div>
</section>

<!-- ================= ADVANCED ================= -->
<section class="tab" id="adv">
  <div class="grid">
    <div class="card">
      <h3>Link settings</h3>
      <table>
        <tr><td>Slave address</td><td><input type="number" id="lAddr" min="1" max="247"></td></tr>
        <tr><td>Baud</td><td><select id="lBaud"><option>1200</option><option>2400</option><option>4800</option><option>9600</option><option>19200</option><option>38400</option><option>57600</option><option>115200</option></select></td></tr>
        <tr><td>Format</td><td><select id="lFmt"><option value="0">8N1</option><option value="1">8E1</option><option value="2">8O1</option><option value="3">8N2</option></select></td></tr>
        <tr><td>Poll interval</td><td><input type="number" id="lPoll" min="1" max="60"> s</td></tr>
        <tr><td>Timeout</td><td><input type="number" id="lTo" min="50" max="2000"> ms</td></tr>
        <tr><td>Write function</td><td><select id="lWfc"><option value="6">FC06 single register</option><option value="16">FC16 multiple registers</option></select></td></tr>
      </table>
      <div class="row"><button class="btn pri" onclick="saveLink()">Save</button></div>
      <table style="margin-top:8px">
        <tr><td>Requests OK / failed</td><td id="cnt">--</td></tr>
        <tr><td>Last error</td><td id="lastErr">--</td></tr>
        <tr><td>Read mode</td><td id="rmode">--</td></tr>
        <tr><td>Uptime</td><td id="uptime">--</td></tr>
      </table>
    </div>
    <div class="card">
      <h3>Raw register access</h3>
      <div class="row">Reg <input type="number" id="rawReg" value="12" min="0" max="65535">
        Count <input type="number" id="rawCnt" value="1" min="1" max="30" style="width:60px"></div>
      <div class="row"><button class="btn" onclick="raw('r3')">Read FC03</button> <button class="btn" onclick="raw('r4')">Read FC04</button></div>
      <div class="row">Value(s) <input type="text" id="rawVal" value="0" style="width:140px">
        <button class="btn dng" onclick="raw('w6')">Write FC06</button> <button class="btn dng" onclick="raw('w16')">Write FC16</button></div>
      <div class="mut">FC16 takes comma-separated values starting at Reg. Writes ask for confirmation.</div>
      <div class="mut" id="rawOut" style="font-family:monospace;margin-top:8px;white-space:pre-wrap"></div>
    </div>
    <div class="card">
      <h3>Web login <span class="flag" id="auFlag" style="text-transform:none;letter-spacing:0">—</span></h3>
      <div class="row"><label class="switch"><input type="checkbox" id="auOn"><span class="slider"></span></label> <b>Ask for a user name and password</b></div>
      <table style="margin-top:8px">
        <tr><td>User name</td><td><input type="text" id="auUser" maxlength="23" autocomplete="off" style="width:150px"></td></tr>
        <tr><td>New password</td><td><input type="password" id="auPass" maxlength="31" autocomplete="new-password" style="width:150px"></td></tr>
        <tr><td>Repeat</td><td><input type="password" id="auPass2" maxlength="31" autocomplete="new-password" style="width:150px"></td></tr>
      </table>
      <div class="mut" style="margin-top:6px">Leave the password empty to keep the stored one (at least 6 characters). Applies to every page and <code>/api</code> call, also <code>/relays</code>.
        HTTP digest login: the password itself is never sent, but the pages are not encrypted. Use it behind a VPN or a tunnel, not with a plain port forward.
        After 10 wrong logins within 2 minutes the controller refuses logins for 2 minutes.
        Forgot the password? Any of these turns the login off: <code>/weblogin off</code> to the Telegram bot, <code>weblogin off</code> in the USB serial monitor (115200 baud), or hold the BOOT button for 10 s while the controller runs (not at power-up).</div>
      <div class="row"><button class="btn pri" onclick="saveAuth()">Save</button></div>
    </div>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>All registers (live) <span class="mut" style="text-transform:none;letter-spacing:0">refreshed every 2 s · read-only; use “Load to raw access” to read or write one register</span></h3>
    <table id="regTbl"></table>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>Storage <button class="btn" onclick="loadStorageTbl()">Refresh</button></h3>
    <div id="stoTbl"></div>
    <div class="mut" style="margin-top:6px">Checked every hour: files older than the time kept are deleted. With less than 80 KB free the oldest files go first
      (never today's): Debug minutes, HRV minutes, Debug changes, Debug hours, HRV hours. Day records and IR commands are never deleted.
      Below 16 KB free nothing more is written.</div>
  </div>
  <div class="card" style="margin-top:12px">
    <h3>Log <button class="btn" onclick="loadLog()">Refresh</button></h3>
    <div id="log"></div>
  </div>
</section>

<!-- ================= MANUAL ================= -->
<section class="tab" id="manual">
  <div class="grid">
    <div class="card">
      <h3>DIP switch SW4 (p.20)</h3>
      <div class="note warn" style="margin-top:0">Turn the power off before changing.</div>
      <table>
        <tr><th>Switch</th><th>OFF</th><th>ON</th></tr>
        <tr><td>SW4-1</td><td>Standard defrost using the exhaust fan</td><td>Defrost with an electric heater on the outdoor-air side (parameter 01 forced to 0)</td></tr>
        <tr><td>SW4-2</td><td>Automatic bypass</td><td>Manual bypass by dry contact (free cooling); fans at high speed</td></tr>
        <tr><td>SW4-3</td><td>CO₂ sensor</td><td>Humidity/temperature sensor (E3 if missing)</td></tr>
        <tr><td>SW4-4</td><td>Not used</td><td>Not used</td></tr>
      </table>
    </div>
    <div class="card">
      <h3>Display error codes (p.19)</h3>
      <table>
        <tr><th>Code</th><th>Error</th></tr>
        <tr><td>E1</td><td>Outdoor air temperature sensor</td></tr>
        <tr><td>E2</td><td>EEPROM</td></tr>
        <tr><td>E3</td><td>Exhaust air temperature sensor</td></tr>
        <tr><td>E4</td><td>Defrost sensor</td></tr>
        <tr><td>E5</td><td>Communication</td></tr>
        <tr><td>E6</td><td>Supply air temperature sensor</td></tr>
        <tr><td>E7</td><td>Exhaust fan</td></tr>
        <tr><td>E8</td><td>Supply fan</td></tr>
      </table>
    </div>
    <div class="card">
      <h3>Specifications (p.5)</h3>
      <table>
        <tr><td>Airflow</td><td>350 m³/h (100 l/s)</td></tr>
        <tr><td>Enthalpy efficiency</td><td>69 % heat / 66 % cool</td></tr>
        <tr><td>Temperature efficiency</td><td>75 %</td></tr>
        <tr><td>Sound pressure</td><td>28 dB(A)</td></tr>
        <tr><td>Power</td><td>220 V / 1 ph / 50 Hz, 112 W</td></tr>
        <tr><td>Cables</td><td>power 2×1.5 mm², control 2×0.5 mm²</td></tr>
        <tr><td>Duct</td><td>Ø150 mm</td></tr>
        <tr><td>Dimensions</td><td>804 × 270 × 882 mm, 37 kg</td></tr>
        <tr><td>Fans</td><td>DC, 10 speeds each</td></tr>
        <tr><td>Inputs</td><td>External on/off; fire alarm (dry contact, closed = off)</td></tr>
        <tr><td>Model code (R21)</td><td>4</td></tr>
      </table>
    </div>
    <div class="card">
      <h3>RS485 wiring</h3>
      <table>
        <tr><td>Main board terminal</td><td>12V | A | B | GND</td></tr>
        <tr><td>ESP32 UART</td><td>RX GPIO14 / TX GPIO13</td></tr>
        <tr><td>Link</td><td>Modbus RTU, addr 14, 4800 8N1</td></tr>
      </table>
      <div class="mut" style="margin-top:6px">Leave 12V unconnected. If there is no reply, swap A/B.</div>
    </div>
  </div>

  <div class="card api" style="margin-top:12px">
    <h3>Web API <span class="reg">http://192.168.1.200</span></h3>
    <div class="note" style="margin-top:0">This page uses the same API, so everything here can also be done from a script, <code>curl</code> or Postman
      (desktop app, or the web app with the Postman Desktop Agent: the controller is only reachable on the home network).
      Replies are JSON. POST parameters go in the query string or as a form (<code>application/x-www-form-urlencoded</code>), not as JSON.
      An error reply is <code>{"ok":false,"err":"…"}</code>.</div>
    <div class="note warn">Without the web login (Advanced / Modbus tab) anyone on the home network can call it. With it, send the user name and password as HTTP digest (<code>curl --digest -u user:pass …</code>). Even with the login, do not forward the controller's port to the internet; use a VPN or a tunnel.
      Requests marked <span class="flag warn">writes</span> switch or change the HRV, the heat pump or a relay for real, like the buttons on the page, and are logged.</div>
    <pre class="mut" style="margin:8px 0">curl http://192.168.1.200/api/state
curl -X POST "http://192.168.1.200/api/speed?s=5&amp;e=5"
curl -X POST http://192.168.1.200/api/raw -d slave=3 -d op=r3 -d reg=27 -d cnt=1</pre>
    <details open><summary><b>HRV</b></summary><table>
      <tr><th>Request</th><th>Parameters</th><th>What it does</th></tr>
      <tr><td><code>GET /api/state</code></td><td></td><td>Everything live: link, registers <code>r</code> (R0–R22, null = not read), power and heat recovery, desired state, rules, timer, ByPass cond, Boost / Away, and <code>wpm</code> for the heat pump pill</td></tr>
      <tr><td><code>POST /api/power</code> <span class="flag warn">writes</span></td><td><code>on</code> 1 / 0</td><td>Switch the unit on / off (ends Boost / Away)</td></tr>
      <tr><td><code>POST /api/speed</code> <span class="flag warn">writes</span></td><td><code>s</code>, <code>e</code> 0–10</td><td>Supply and exhaust fan speed</td></tr>
      <tr><td><code>POST /api/preset</code> <span class="flag warn">writes</span></td><td><code>m</code> boost | away | stop</td><td>Boost (for the set minutes), Away (until stopped), stop and go back</td></tr>
      <tr><td><code>POST /api/write</code> <span class="flag warn">writes</span></td><td><code>r2</code> … <code>r7</code> = value</td><td>HRV settings registers (bypass, defrost, CO₂ setpoint), each read back</td></tr>
      <tr><td><code>POST /api/addr</code> <span class="flag warn">writes</span></td><td><code>v</code> 1–16</td><td>Change the unit's Modbus address</td></tr>
      <tr><td><code>GET /api/history</code></td><td><code>range</code> 24h | 7d | 30d | 12m</td><td>Temperatures and energy for the HRV Energy tab</td></tr>
      <tr><td><code>GET /api/csv</code></td><td><code>range</code> as above</td><td>The same temperatures as a CSV file</td></tr>
      <tr><td><code>POST /api/history/clear</code> <span class="flag warn">writes</span></td><td></td><td>Delete the HRV history</td></tr>
      <tr><td><code>POST /api/filter/reset</code></td><td></td><td>Filter replaced: count the running hours from zero</td></tr>
    </table></details>
    <details><summary><b>Heat pumps (WPM)</b></summary><table>
      <tr><th>Request</th><th>Parameters</th><th>What it does</th></tr>
      <tr><td colspan="3" class="mut">Every request below takes <code>hp</code> 0 = House HP (default) or 1 = Garage HP. <code>/api/state</code> → <code>wpm</code> is a list with one entry per heat pump.</td></tr>
      <tr><td><code>GET /api/wpm</code></td><td></td><td>Link, status, fault, temperatures <code>t</code>, outputs <code>o</code> / inputs <code>i</code> (1 / 0 / null), run hours, today's totals, control values <code>ctl</code>, settings, and every register / coil read (<code>r</code> / <code>c</code>)</td></tr>
      <tr><td><code>GET /api/wpm/hist</code></td><td><code>range</code> today | yday | week | month</td><td>Charts, statistics per day, faults and locks</td></tr>
      <tr><td><code>POST /api/wpm/set</code> <span class="flag warn">writes</span></td><td>any of <code>mode</code> 0 summer · 1 auto · 2 vacation · 3 party · 4 2nd heat generator, <code>vac</code> days, <code>party</code> hours,
        <code>shift</code> −19…19, <code>end</code>, <code>fix</code>, <code>hyst</code>, <code>dhwT</code>, <code>dhwH</code></td><td>Write settings to the WPM (range checked, read back); the reply lists each one in <code>res</code></td></tr>
      <tr><td><code>POST /api/wpm/dhw</code> <span class="flag warn">writes</span></td><td><code>stop</code> 1 / 0</td><td>Stop hot water (block all day) / resume (saved block written back)</td></tr>
      <tr><td><code>POST /api/wpm/clear</code> <span class="flag warn">writes</span></td><td></td><td>Delete the heat pump history</td></tr>
    </table></details>
    <details><summary><b>Basement vent</b></summary><table>
      <tr><th>Request</th><th>Parameters</th><th>What it does</th></tr>
      <tr><td><code>GET /api/bs</code></td><td></td><td>State, fan relay, both sensors (T, RH, AH, dew point), settings</td></tr>
      <tr><td><code>POST /api/bs/mode</code> <span class="flag warn">writes</span></td><td><code>m</code> auto | off | run, <code>min</code> (run)</td><td>Fan mode; run = on for <code>min</code> minutes, then Auto</td></tr>
      <tr><td><code>GET /api/bs/hist</code></td><td><code>range</code> today | yday | week | month | year</td><td>Humidity, temperature and fan history</td></tr>
      <tr><td><code>POST /api/bs/clear</code> <span class="flag warn">writes</span></td><td></td><td>Delete the basement history</td></tr>
    </table></details>
    <details><summary><b>Split ACs (IR)</b></summary><table>
      <tr><th>Request</th><th>Parameters</th><th>What it does</th></tr>
      <tr><td><code>GET /api/split</code></td><td></td><td>All ACs: relay, IR kind, last sent state, commands, off timer, compressor feedback</td></tr>
      <tr><td><code>POST /api/split/send</code> <span class="flag warn">writes</span></td><td><code>id</code>; protocol: <code>on</code>, <code>mode</code> 0–4, <code>temp</code> 16–30, <code>fan</code> 0–5, <code>swing</code>; recorded: <code>cmd</code></td><td>Send IR to an AC</td></tr>
      <tr><td><code>POST /api/split/offtimer</code></td><td><code>id</code>, <code>min</code> (0 cancels) or <code>at</code> minutes since midnight</td><td>Off timer</td></tr>
      <tr><td><code>POST /api/split/cfg</code></td><td><code>id</code> (−1 = new), <code>name</code>, <code>relay</code>, <code>offCmd</code>, <code>fb</code></td><td>Add or change an AC</td></tr>
      <tr><td><code>POST /api/split/del</code> · <code>/copy</code> · <code>/cmddel</code></td><td><code>id</code>; <code>from</code>; <code>cmd</code></td><td>Delete an AC · copy the IR setup of another AC · delete a recorded command</td></tr>
      <tr><td><code>GET|POST /api/ir/scan</code> · <code>POST /api/ir/stop</code></td><td></td><td>Scan state / start a 15 s scan of a remote / stop it</td></tr>
      <tr><td><code>POST /api/ir/use</code> · <code>/api/ir/learn</code></td><td><code>id</code>; learn: <code>name</code></td><td>Use the scanned protocol for an AC / save the scanned signal as a command</td></tr>
    </table></details>
    <details><summary><b>Settings, Telegram, Debug, storage</b></summary><table>
      <tr><th>Request</th><th>Parameters</th><th>What it does</th></tr>
      <tr><td><code>GET /api/config</code></td><td></td><td>All settings, grouped like the sections below (the Telegram token is masked, the web password is never sent)</td></tr>
      <tr><td><code>POST /api/config</code></td><td><code>section</code> link | rst | rules | tmr | en | ac | pr | tg | dbg | bs | wpm | auth, plus its fields</td><td>Save one section, with the same fields the Save button of that tab sends. <code>bs</code> and <code>wpm</code> take only the fields given; <code>wpm</code> also takes <code>hp</code> 0 / 1 and <code>name</code>. <code>auth</code>: <code>on</code>, <code>user</code>, <code>pass</code> (empty = keep); GET returns only <code>on</code>, <code>user</code> and <code>set</code></td></tr>
      <tr><td><code>POST /api/raw</code> <span class="flag warn">writes</span> with w…</td><td><code>slave</code> (default the HRV), <code>op</code> r1 | r2 | r3 | r4 | w5 | w6 | w16, <code>reg</code>, <code>cnt</code> / <code>val</code> / <code>vals</code>=a,b,c</td><td>Raw Modbus: read coils / inputs / registers, write a coil / register(s); returns the bytes sent and received</td></tr>
      <tr><td><code>GET /api/log</code></td><td></td><td>The last 60 log lines</td></tr>
      <tr><td><code>GET /api/tg</code> · <code>POST /api/tg/test</code></td><td></td><td>Telegram bot state / send a test message</td></tr>
      <tr><td><code>GET /api/dbg</code> · <code>/api/dbg/hist</code></td><td>hist: <code>range</code> today | yday | week | month</td><td>Debug inputs (X1–X8, NTCs) live / history</td></tr>
      <tr><td><code>POST /api/dbg/clear</code> <span class="flag warn">writes</span></td><td></td><td>Delete the debug history</td></tr>
      <tr><td><code>GET /api/storage</code></td><td></td><td>Flash use per file system and history folder</td></tr>
      <tr><td><code>GET /relays</code> · <code>/relay</code> <span class="flag warn">writes</span></td><td><code>ch</code> 0–7, <code>state</code> 1 / 0</td><td>Plain HTML page for the 8 board relays (relays used by ByPass cond, the basement vent or an AC are locked)</td></tr>
    </table></details>
  </div>
</section>
</main>
<div class="modal" id="scanDlg"><div class="dlg">
  <h3>Scan remote — <span id="scName"></span></h3>
  <div id="scBody"></div>
  <div class="row" id="scBtns" style="margin-top:12px"></div>
</div></div>
<div class="modal" id="dbgDlg"><div class="dlg">
  <h3 id="ddTitle">Add channel</h3>
  <table>
    <tr><td>Input</td><td><select id="ddSrc" onchange="ddSrcChange()"></select></td></tr>
    <tr><td>Name</td><td><input type="text" id="ddName" maxlength="15" style="width:100%" placeholder="e.g. Compressor"></td></tr>
    <tr class="ddX"><td>Invert</td><td><label><input type="checkbox" id="ddInv"> ON while the contact is open</label></td></tr>
    <tr class="ddA"><td>NTC supply</td><td><input type="number" id="ddVs" step="0.01" min="1" max="6"> V <span class="mut">5V terminal</span></td></tr>
    <tr class="ddA"><td>Resistor input → GND</td><td><input type="number" id="ddRl" min="10" oninput="ddUi()"> Ω</td></tr>
    <tr class="ddA"><td>NTC at 25 °C</td><td><input type="number" id="ddR25" min="100"> Ω</td></tr>
    <tr class="ddA"><td>NTC Beta</td><td><input type="number" id="ddBeta" min="1000" max="10000"> K</td></tr>
    <tr class="ddA"><td>Correction</td><td><input type="number" id="ddOfs" step="0.1" min="-20" max="20"> °C</td></tr>
  </table>
  <div class="mut ddA" id="ddLive" style="margin-top:6px"></div>
  <div class="mut" id="ddHelp" style="margin-top:6px"></div>
  <div class="note warn" id="ddHeat">With 200 Ω to GND the NTC carries up to about 4 mA when it is hot (≈ 15 mW), which warms the NTC itself
    by a few °C. For accurate readings use ADC01 with a 10 kΩ resistor to GND.</div>
  <div class="row" style="margin-top:12px"><button class="btn pri" onclick="ddSave()">Save</button> <button class="btn" onclick="ddClose()">Cancel</button>
    <span style="flex:1"></span><button class="btn dng" id="ddDel" onclick="dbgDel(DD.src)">Delete</button></div>
</div></div>
<div class="toast" id="toast"></div>

<script>
const $=id=>document.getElementById(id);
const SPEED_CODES=[0,2,3,5,8,9,10,11,12,13,14];
const lvl=c=>SPEED_CODES.indexOf(c);
const s16=v=>v>32767?v-65536:v;
const DAYS=['Mon','Tue','Wed','Thu','Fri','Sat','Sun'];
const FLOW_DEF=[0,35,70,105,140,175,210,245,280,315,350],FANW_DEF=[0,8,11,15,20,27,36,48,63,85,112];
const META={
 0:{n:'Automatic reloading'},1:{n:'Heater connection'},
 2:{n:'Bypass opening temperature X',u:'°C',min:5,max:30,def:19},
 3:{n:'Bypass temperature band Y',u:'°C',min:2,max:15,def:3},
 4:{n:'Defrost interval',u:'min',min:15,max:99,def:30},
 5:{n:'Outdoor temp that triggers defrost',u:'°C',min:-9,max:5,def:-1},
 6:{n:'Defrost duration',u:'min',min:2,max:20,def:10},
 7:{n:'CO₂ setpoint',u:'ppm',min:392,max:1960,def:1000,co2:1},
 8:{n:'Modbus address'},9:{n:'Unit on/off'},10:{n:'Supply fan speed'},11:{n:'Exhaust fan speed'},
 12:{n:'Return air (RA) temperature'},13:{n:'Exhaust air (OA) temperature'},14:{n:'Supply air (SA) temperature'},15:{n:'Fresh air (FR) temperature'},
 16:{n:'External on/off input'},17:{n:'CO₂ on/off signal'},18:{n:'Status bits'},19:{n:'Electric heater stage'},
 20:{n:'Error bits'},21:{n:'Model selection'},22:{n:'Defrost mode'}};
let S=null,CFG=null,R=[],RULES=[],TIMER=[],TAB='dash';

function toast(t){const e=$('toast');e.textContent=t;e.style.display='block';clearTimeout(e._t);e._t=setTimeout(()=>e.style.display='none',2600)}
async function call(path,params,method){
  const u=path+(params?'?'+new URLSearchParams(params):'');
  try{const r=await fetch(u,{method:method||'POST'});const t=await r.text();let j;
    try{j=JSON.parse(t)}catch(e){j={ok:r.ok,err:t}}
    if(!r.ok&&typeof j==='object'&&!Array.isArray(j))j.ok=false;return j}
  catch(e){return{ok:false,err:'network error'}}}
const get=(p,q)=>call(p,q,'GET');
function done(j,okMsg){if(j.ok){if(okMsg)toast(okMsg);return true}toast('Failed: '+(j.err||'error'));return false}
const T_OFS=40;  // R12..R15: °C = raw − 40
const temp=r=>(!S||R[r]==null)?null:R[r]-T_OFS;
const fT=v=>v==null||isNaN(v)?'--':String(Math.round(v));
const unitOn=()=>R[9]===1;
const hm=m=>String(Math.floor(m/60)).padStart(2,'0')+':'+String(m%60).padStart(2,'0');
const toMin=s=>{const p=(s||'0:0').split(':');return(+p[0])*60+(+p[1])};
function dur(s){if(s<0)return'—';if(s<90)return s+' s';if(s<5400)return Math.round(s/60)+' min';if(s<172800)return Math.round(s/3600)+' h';return Math.round(s/86400)+' days'}
const dt=t=>new Date(t*1000).toLocaleString('en-GB',{day:'numeric',month:'short',hour:'2-digit',minute:'2-digit'});

// ---------- tabs ----------
function show(t){if(!$(t))t='dash';TAB=t;history.replaceState(null,'','#'+t);document.querySelectorAll('.tab').forEach(s=>s.classList.toggle('on',s.id==t));
 document.querySelectorAll('nav button').forEach(b=>b.classList.toggle('on',b.dataset.t==t));
 if(t=='settings')renderSettings();
 if(t=='energy')loadEnergy();
 if(t=='dbg')loadDbg();
 if(t=='bsmt')loadBs();
 if(t=='hp')loadHp();
 if(t=='splits')loadSplits();
 if(t=='tg')loadTg();
 if(t=='adv'){renderRegs();loadLog();loadStorageTbl()}}
$('nav').onclick=e=>{if(e.target.dataset.t)show(e.target.dataset.t)};

// ---------- polling ----------
async function poll1(){const j=await get('/api/state');if(j&&j.r){S=j;R=j.r;renderAll()}}
async function poll(){
  const j=await get('/api/state');
  if(j&&j.r){S=j;R=j.r;renderAll()}
  else{$('linkDot').className='dot bad';$('linkTxt').textContent='controller not reachable';$('hpPill0').style.display=$('hpPill1').style.display='none'}
  setTimeout(poll,2000)}
function renderAll(){
  const L=S.link;
  $('linkDot').className='dot'+(L.ok?'':' bad');
  $('linkTxt').textContent=L.ok?`HRV link OK · polled ${L.ago<=1?'just now':L.ago+' s ago'}`:`HRV no link · ${L.err}`;
  // heat pump managers: a pill for each one that is read; amber dot with a fault, red without a link
  (S.wpm||[]).forEach((W,i)=>{if(i>1)return;$('hpPill'+i).style.display=W.on?'':'none';
    if(W.on){$('hpDot'+i).className='dot'+(!W.ok?' bad':W.flt?' warn':'');
      $('hpPillTxt'+i).textContent=!W.ok?`${W.name} no link · ${W.err}`:
        `${W.name}${W.flt?' ⚠ fault '+W.flt:''} · ${W.stn||'—'}${W.comp?' · 🌀':''} · ${W.ago<=1?'just now':W.ago+' s ago'}`}});
  hpSelRender();
  $('hdrSub').textContent=`HKL-EA8 · Modbus RTU addr ${L.addr} · ${L.baud} ${L.fmt}`;
  $('hdrState').textContent=R[9]==null?'Unit —':`Unit ${unitOn()?'ON':'OFF'} · S${lvl(R[10])} / E${lvl(R[11])}`;
  $('hdrTime').textContent=S.tv?new Date(S.t*1000).toLocaleString('en-GB',{weekday:'short',hour:'2-digit',minute:'2-digit'}):'time not synced';
  renderDash();
  // automation status
  $('stored').textContent=S.des.valid?`${S.des.on?'ON':'OFF'} · S${S.des.s} / E${S.des.e}`:'not known yet';
  $('lastRst').textContent=S.rst.last?dt(S.rst.last):'never'+(S.rst.pend>=0?` (check in ${S.rst.pend} s)`:'');
  document.querySelectorAll('#rules tr[data-i]').forEach(tr=>tr.classList.toggle('changed',S.rule.on&&+tr.dataset.i===S.rule.act));
  if(S.tv)$('clock').textContent='Controller time: '+new Date(S.t*1000).toLocaleString('en-GB');
  else $('clock').textContent='Controller time: not synced';
  nextEvent();
  $('tmrLast').textContent=S.tmr.last||'none since start';
  // advanced
  $('cnt').textContent=`${L.okc} / ${L.errc}`;
  $('lastErr').textContent=L.errAgo<0?'none':`${L.err}, ${dur(L.errAgo)} ago`;
  $('rmode').textContent=(L.single?'single registers':'block read R2–R21 + R22 single')+(L.echo?', transceiver echo handled':'');
  $('uptime').textContent=dur(S.up);
  if(TAB=='adv')renderRegs();
}

// ---------- dashboard ----------
async function togglePower(){if(R[9]==null)return;const j=await call('/api/power',{on:unitOn()?0:1});done(j,unitOn()?'Switching OFF':'Switching ON')}
function speedButtons(el,reg){
  let h=`<button class="stop ${R[reg]===0?'on':''}" onclick="setSpeed(${reg},0)">Stop</button>`;
  for(let i=1;i<=10;i++)h+=`<button class="${lvl(R[reg])==i?'on':''}" onclick="setSpeed(${reg},${i})">${i}</button>`;
  $(el).innerHTML=h}
async function setSpeed(reg,l){let s=lvl(R[10]),e=lvl(R[11]);
  if($('linkFans').checked){s=e=l}else if(reg==10)s=l;else e=l;
  if(s<0||e<0){toast('Current speed unknown');return}
  done(await call('/api/speed',{s,e}))}
async function preset(s,e){$('linkFans').checked=(s==e);localStorage.linkFans=s==e?1:0;renderFans();done(await call('/api/speed',{s,e}),`Speeds set: S${s} / E${e}`)}
async function prSet(m){done(await call('/api/preset',{m}),m=='stop'?'Back to the previous state':m=='boost'?'Boost started':'Away started')}
function renderPr(){const p=S.pr;if(!p)return;const n=$('prNote'),on=p.m>0;
  $('prBoost').textContent=`🚀 Boost ${CFG?CFG.pr.bm:30} min`;
  $('prBoost').classList.toggle('pri',p.m==1);$('prAway').classList.toggle('pri',p.m==2);$('prStop').style.display=on?'':'none';
  n.style.display=on?'block':'none';if(!on)return;
  const back=p.prev.on?`ON · S${p.prev.s} / E${p.prev.e}`:'OFF';
  n.innerHTML=p.m==1?`<b>🚀 Boost</b> · S${p.s} / E${p.e} · ${dur(p.left)} left, then back to ${back}`
    :`<b>🏖 Away</b> · S${p.s} / E${p.e} · until stopped, then back to ${back}`}
async function savePr(){if(done(await call('/api/config',{section:'pr',bs:$('prBs').value,be:$('prBe').value,bm:$('prBm').value,as:$('prAs').value,ae:$('prAe').value}),'Boost and Away saved'))loadConfig()}
function renderFans(){speedButtons('spSup',10);speedButtons('spExh',11);
  $('exhBlock').style.display=$('linkFans').checked?'none':'block';
  $('supCode').textContent=R[10]==null?'':`level ${lvl(R[10])} (code ${R[10]})`+($('linkFans').checked?' — applies to both fans':'');
  $('exhCode').textContent=R[11]==null?'':`level ${lvl(R[11])} (code ${R[11]})`}
const flag=(t,c)=>`<span class="flag ${c||''}">${t}</span>`;
const deg=v=>`${fT(v)}<span class="unit"> °C</span>`;
function renderDash(){
  $('tRA').innerHTML=deg(temp(12));$('tOA').innerHTML=deg(temp(13));$('tSA').innerHTML=deg(temp(14));$('tFR').innerHTML=deg(temp(15));
  $('pwr').classList.toggle('on',unitOn());$('pwrTxt').textContent=R[9]==null?'--':unitOn()?'ON':'OFF';
  $('modeTxt').textContent='Speed: '+(S.rule.on?'temperature rules'+(S.rule.act>=0?` (rule ${S.rule.act+1})`:''):'manual')+(S.tmr.on?' · timer on':'')+(S.ac&&S.ac.st==2?' · ByPass cond cooling':'');
  $('extIn').textContent=R[16]==null?'--':R[16]?'closed':'open';
  renderFans();renderPr();
  const b=R[18];
  $('flags').innerHTML=b==null?'--':(b&1?flag('FIRE ALARM','err'):flag('Fire alarm: no'))+
    (b&2?flag('Bypass OPEN','on'):'')+(b&4?flag('Bypass closed'):'')+(b&8?flag('Defrosting','warn'):flag('Defrost: idle'));
  $('bpWin').textContent=R[2]==null?'--':`${R[2]} – ${R[2]+R[3]} °C (FR now ${fT(temp(15))} °C)`;
  $('heater').textContent=R[19]??'--';$('dMode').textContent=R[22]??'--';$('co2sig').textContent=R[17]==null?'--':R[17]?'on':'off';
  const e=R[20],E=[[4,'Outdoor sensor'],[8,'Defrost sensor'],[16,'Room sensor'],[32,'EEPROM']];
  $('errs').innerHTML=e==null?'--':e?E.filter(x=>e&x[0]).map(x=>flag(x[1],'err')).join('')+(e&~60?flag('Other bits: 0x'+e.toString(16),'err'):''):flag('No errors','on');
  const ra=temp(12),oa=temp(13),sa=temp(14),fr=temp(15),byp=!!(b&2),dT=ra!=null&&fr!=null&&Math.abs(ra-fr)>=2&&unitOn()&&!byp;
  if(dT&&sa!=null){const ef=Math.round(100*(sa-fr)/(ra-fr));
    $('eff').innerHTML=ef+'<span class="unit"> %</span>';$('effBar').style.width=Math.max(0,Math.min(100,ef))+'%'}
  else{$('eff').innerHTML=(byp?'bypass':'--')+'<span class="unit">'+(byp?'':' %')+'</span>';$('effBar').style.width='0'}
  $('effExh').textContent=dT&&oa!=null?Math.round(100*(ra-oa)/(ra-fr))+' %':'--';
  const lv=S.live,kw=w=>w==null?'--':w>=1000?(w/1000).toFixed(2)+' kW':Math.round(w)+' W';
  $('liveKept').textContent=lv.heating?kw(lv.kept):'0 W (not heating)';$('liveLost').textContent=lv.heating?kw(lv.lost):'—';
  $('liveFan').textContent=kw(lv.fan);
  $('liveCool').textContent=lv.cool>0?kw(lv.cool):'— (bypass closed)';
  renderAcDash();
}

// ---------- ByPass cond status (Dashboard card + Automation card) ----------
const AC_ST=['Off','Waiting','Cooling','Blocked'],AC_CLS=['','','on','err'];
function acStatus(){const a=S.ac;if(!a)return null;
  let warn='';
  // the unit reports the bypass in R18 B1; if the relay has been closed for a minute and the unit does not confirm, say so
  if(a.relay&&a.ago>=60&&R[18]!=null&&!(R[18]&2))warn='Relay 1 is closed but the unit does not report the bypass open (R18 B1). Check SW4-2 and the wiring.';
  if(!a.relay&&a.ago>=60&&R[18]!=null&&(R[18]&2))warn='The unit reports the bypass open although relay 1 is open (automatic bypass? check SW4-2).';
  return{txt:AC_ST[a.st]||'--',cls:AC_CLS[a.st]||'',why:a.why,warn}}
// Dashboard toggle: saves the stored ByPass cond settings with only "on" changed
async function acToggle(el){const a=CFG&&CFG.ac;if(!a){el.checked=!el.checked;return}
  el.disabled=true;
  const ok=done(await call('/api/config',{section:'ac',on:el.checked?1:0,tgt:a.tgt,d:a.d,hyst:a.hyst,hold:a.hold,hrs:a.hrs,from:a.from,to:a.to}),
    el.checked?'ByPass cond enabled':'ByPass cond disabled');
  el.disabled=false;
  if(ok){a.on=el.checked?1:0;$('acOn').checked=el.checked;await refreshState()}else el.checked=!el.checked}
function renderAcDash(){const s=acStatus();if(!s)return;const a=S.ac;
  if(!$('acDashOn').disabled)$('acDashOn').checked=!!a.on;$('acDashLbl').textContent=a.on?'On':'Off';
  $('acBig').textContent=s.txt;$('acBig').style.color=a.st==2?'var(--acc)':a.st==3?'var(--err)':'';
  $('acWhy').textContent=s.why||'';
  $('acRelay').innerHTML=a.relay?flag('Relay 1 closed · bypass on','on'):flag('Relay 1 open');
  $('acSince').textContent=a.ago>=0?dur(a.ago):'—';
  $('acTgt').textContent=CFG&&CFG.ac?`room > ${CFG.ac.tgt} °C, FR ≤ RA − ${CFG.ac.d} °C`:'--';
  $('acWarn').style.display=s.warn?'block':'none';$('acWarn').textContent=s.warn;
  $('acAutoSt').innerHTML=flag(s.txt,s.cls)+(s.why?` <span class="mut">${s.why}</span>`:'')}

// ---------- unit settings ----------
const toDisp=(r,v)=>META[r].co2?Math.round(v*9.8):s16(v);
const toVal=(r,v)=>META[r].co2?Math.round(v/9.8):v;
function renderSettings(){
  let h='<tr><th>Reg</th><th>Parameter</th><th>Current</th><th>New value</th><th>Range</th><th>Default</th></tr>';
  for(const r of [2,3,4,5,6,7]){const m=META[r],cur=R[r]==null?null:toDisp(r,R[r]);
    h+=`<tr id="row${r}"><td><span class="reg">R${r}</span></td><td>${m.n}</td><td><b>${cur??'--'}</b> ${m.u}</td>`+
     `<td><input type="number" id="in${r}" value="${cur??''}" min="${m.min}" max="${m.max}" ${m.co2?'step="10"':''} oninput="markChg(${r})"> ${m.u}</td>`+
     `<td class="mut">${m.min} … ${m.max}</td><td class="mut">${m.def}</td></tr>`}
  $('setTbl').innerHTML=h;$('setMsg').textContent='';
  $('curAddr').textContent=R[8]??'--';if(!$('newAddr').value)$('newAddr').value=R[8]??'';
  $('model').textContent=R[21]==null?'--':R[21]+(R[21]==4?' (3.5KDC)':'');
  bpPreview()}
function markChg(r){const cur=R[r]==null?null:toDisp(r,R[r]);$('row'+r).classList.toggle('changed',$('in'+r).value!==''&&+$('in'+r).value!==cur);bpPreview()}
async function applySettings(){const q={},bad=[];
  for(const r of [2,3,4,5,6,7]){const m=META[r],s=$('in'+r).value;if(s==='')continue;const v=+s;
    if(R[r]!=null&&v===toDisp(r,R[r]))continue;
    if(v<m.min||v>m.max){bad.push(m.n);continue}
    q['r'+r]=toVal(r,v)}
  if(bad.length){$('setMsg').textContent='Out of range: '+bad.join(', ');return}
  if(!Object.keys(q).length){$('setMsg').textContent='Nothing changed';return}
  $('setMsg').textContent='Writing…';
  const j=await call('/api/write',q);
  const failed=(j.res||[]).filter(x=>!x.ok);
  await refreshState();renderSettings();
  $('setMsg').textContent=j.ok?`${(j.res||[]).length} register(s) written and verified`:
    'Failed: '+(failed.length?failed.map(x=>`R${x.r} (${x.err})`).join(', '):j.err)}
function restoreDefaults(){for(const r of [2,3,4,5,6,7]){$('in'+r).value=META[r].def;markChg(r)}}
function bpPreview(){const X=+$('in2').value,Y=+$('in3').value,o=temp(15);
  $('bpPreview').innerHTML=`<div class="big" style="font-size:24px">${X} – ${X+Y} °C</div>`+
   (o==null?'':`<div class="mut">Outdoor now ${fT(o)} °C → bypass would be <b>${(o>=X&&o<X+Y)?'OPEN':'closed'}</b></div>`)}
async function changeAddr(){const v=+$('newAddr').value;
  if(!(v>=1&&v<=16)){toast('Address must be 1..16');return}
  if(!confirm(`Change the unit's Modbus address to ${v}? The controller will switch to the new address.`))return;
  if(done(await call('/api/addr',{v}),'Address changed')){await loadConfig();renderSettings()}}
async function refreshState(){const j=await get('/api/state');if(j&&j.r){S=j;R=j.r;renderAll()}}

// ---------- automation: restore ----------
async function saveRst(){done(await call('/api/config',{section:'rst',on:$('rstOn').checked?1:0,delay:$('rstDelay').value}),'Auto-restart saved')}

// ---------- automation: rules ----------
function renderRules(){
  const opts=v=>[...Array(11).keys()].map(i=>`<option value="${i}" ${i==v?'selected':''}>${i==0?'stop':i}</option>`).join('');
  const num=(i,k,v)=>`<input type="number" step="0.5" style="width:58px" value="${v??''}" placeholder="any" onchange="RULES[${i}][${k}]=this.value===''?null:+this.value">`;
  let h='<tr><th>#</th><th>FR °C from – to</th><th>RA °C from – to</th><th>FR vs RA</th><th>Supply</th><th>Exhaust</th><th>Active</th><th></th></tr>';
  RULES.forEach((r,i)=>{
    h+=`<tr data-i="${i}"><td>${i+1}</td><td style="white-space:nowrap">${num(i,1,r[1])} – ${num(i,2,r[2])}</td><td style="white-space:nowrap">${num(i,3,r[3])} – ${num(i,4,r[4])}</td>`+
     `<td><select onchange="RULES[${i}][5]=+this.value;renderRules()"><option value="0" ${r[5]==0?'selected':''}>any</option>`+
     `<option value="1" ${r[5]==1?'selected':''}>FR cooler by ≥</option><option value="2" ${r[5]==2?'selected':''}>FR warmer</option></select>`+
     (r[5]==1?` <input type="number" step="0.5" style="width:56px" value="${r[6]??3}" onchange="RULES[${i}][6]=+this.value"> °C`:'')+`</td>`+
     `<td><select onchange="RULES[${i}][7]=+this.value">${opts(r[7])}</select></td><td><select onchange="RULES[${i}][8]=+this.value">${opts(r[8])}</select></td>`+
     `<td><input type="checkbox" ${r[0]?'checked':''} onchange="RULES[${i}][0]=this.checked?1:0"></td>`+
     `<td style="white-space:nowrap"><button class="btn" title="Move up" onclick="moveRule(${i})" ${i?'':'disabled'}>↑</button> <button class="btn" title="Delete" onclick="RULES.splice(${i},1);renderRules()">✕</button></td></tr>`});
  $('rules').innerHTML=h}
function addRule(){if(RULES.length>=8){toast('Up to 8 rules');return}RULES.push([1,null,null,null,null,0,3,5,5]);renderRules()}
function moveRule(i){const t=RULES[i];RULES[i]=RULES[i-1];RULES[i-1]=t;renderRules()}
async function saveRules(){const q={section:'rules',on:$('rulesOn').checked?1:0,hyst:$('hyst').value,hold:$('hold').value,fb:$('fb').value,n:RULES.length};
  RULES.forEach((r,i)=>q['r'+i]=r.map(v=>v==null?'':v).join(','));
  done(await call('/api/config',q),'Rules saved')}

// ---------- automation: weekly timer ----------
function renderTimer(){
  const dis=$('timerOn').checked?'':'disabled';
  let h='<tr><th>Day</th><th>Period 1</th><th>ON</th><th>OFF</th><th style="border-left:2px solid var(--line)">Period 2</th><th>ON</th><th>OFF</th></tr>';
  const today=S&&S.tv?(new Date(S.t*1000).getDay()+6)%7:-1;
  TIMER.forEach((d,i)=>{h+=`<tr ${i==today?'style="background:var(--acc2)"':''}><td><b>${DAYS[i]}</b>${i==today?' <span class="mut">today</span>':''}</td>`;
    d.forEach((p,k)=>{const f=x=>`onchange="tSet(${i},${k},'${x}',this)"`,off=dis||(!p[0]?'disabled':'');
      h+=`<td ${k?'style="border-left:2px solid var(--line)"':''}><input type="checkbox" ${p[0]?'checked':''} ${dis} ${f('en')}></td>`+
       `<td><input type="time" value="${hm(p[1])}" ${off} ${f('on')}></td><td style="white-space:nowrap"><input type="time" value="${hm(p[2])}" ${off} ${f('off')}>${p[0]&&p[2]<p[1]?` <span class="mut">next day (${DAYS[(i+1)%7]})</span>`:''}</td>`});
    h+='</tr>'});
  $('timerTbl').innerHTML=h;nextEvent()}
function tSet(d,k,key,el){const p=TIMER[d][k];
  if(key=='en')p[0]=el.checked?1:0;else if(key=='on')p[1]=toMin(el.value);else p[2]=toMin(el.value);
  if(p[0]&&p[2]==p[1]&&key!='en')toast('OFF time must differ from ON time');renderTimer()}
function copyDay(src,dst){dst.forEach(d=>TIMER[d]=JSON.parse(JSON.stringify(TIMER[src])));renderTimer();toast(`${DAYS[src]} copied — press Save timer`)}
function nextEvent(){
  if(!TIMER.length)return;
  if(!$('timerOn').checked){$('nextEv').textContent='timer disabled';return}
  if(!S||!S.tv){$('nextEv').textContent='controller time not synced';return}
  const now=new Date(S.t*1000),today=(now.getDay()+6)%7,cur=now.getHours()*60+now.getMinutes();
  for(let o=0;o<8;o++){const d=(today+o)%7,ev=[];
    TIMER[d].forEach(p=>{if(p[0]){ev.push([p[1],'ON']);if(p[2]>p[1])ev.push([p[2],'OFF'])}});
    TIMER[(d+6)%7].forEach(p=>{if(p[0]&&p[2]<p[1])ev.push([p[2],'OFF'])});   // overnight periods of the previous day
    ev.sort((a,b)=>a[0]-b[0]);
    for(const e of ev)if(o>0||e[0]>cur){$('nextEv').textContent=`${o==0?'today':o==1?'tomorrow':DAYS[d]} ${hm(e[0])} — ${e[1]}`;return}}
  $('nextEv').textContent='no periods set'}
async function saveTimer(){
  for(let d=0;d<7;d++)for(const p of TIMER[d])if(p[0]&&p[2]==p[1]){toast(`${DAYS[d]}: OFF must differ from ON`);return}
  const q={section:'tmr',on:$('timerOn').checked?1:0,rev:$('rev').value};
  TIMER.forEach((d,i)=>q['d'+i]=d.map(p=>p.join(',')).join(','));
  done(await call('/api/config',q),'Timer saved')}

// ---------- split ACs (IR) ----------
const SPL_MODE=['Auto','Cool','Heat','Dry','Fan'],SPL_FAN=['Auto','Min','Low','Medium','High','Max'];
const esc=s=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
let SPL=null;const SPL_OPEN={},SPL_T={};
const splU=id=>SPL&&SPL.list.find(u=>u.id==id);
async function loadSplits(){const j=await get('/api/split');if(j&&j.list){SPL=j;renderSplits()}}
function splTxt(u){if(!u.kind)return'IR not set up';
  if(u.kind==2)return u.last?'last sent: '+u.last:'nothing sent yet';
  const s=u.st;return s.on?`${SPL_MODE[s.mode]}${s.mode==4?'':' '+s.temp+' °C'} · fan ${SPL_FAN[s.fan].toLowerCase()}${s.swing?' · swing':''}`:'Off'}
// compressor feedback (input X<relay>): spinning fan while the compressor runs
const SPL_FAN_SVG='<svg viewBox="0 0 24 24" fill="currentColor"><circle cx="12" cy="12" r="2.3"/>'+[0,120,240].map(a=>`<path transform="rotate(${a} 12 12)" d="M12.6 9.8C11.9 6.6 12.8 3.2 15.9 2.3c2.5-.7 3.7 1.9 2.2 3.8-1.4 1.7-3.3 2.9-5.5 3.7z"/>`).join('')+'</svg>';
function splComp(u,sm){if(!u.fb)return'';const c=sm?' sm':'';
  if(u.comp==null)return`<span class="comp${c}" title="Input X${u.relay} cannot be read (input expander not answering)">${SPL_FAN_SVG}${sm?'':'<span class="errtxt">Compressor: input X'+u.relay+' not readable</span>'}</span>`;
  const t=u.compS>=0?' · '+dur(u.compS):'';
  if(sm)return`<span class="comp${c}${u.comp?' run':''}" title="Compressor ${u.comp?'running':'stopped'}${t} (input X${u.relay})">${SPL_FAN_SVG}</span>`;
  const odd=u.kind==1&&!u.st.on&&u.comp?' <span class="flag warn">running although Off was sent — changed with the remote?</span>':'';
  return`<span class="comp${u.comp?' run':''}" title="Input X${u.relay}">${SPL_FAN_SVG}<span>${u.comp?'<b>Compressor running</b>':'Compressor stopped'}<span class="mut">${t}</span>${odd}</span></span>`}
function splRelayOpts(cur){const r=[...SPL.free,...(cur?[cur]:[])].sort((a,b)=>a-b);
  return r.map(x=>`<option value="${x}" ${x==cur?'selected':''}>Relay ${x}</option>`).join('')}
function renderSplits(){if(!SPL)return;
  // dashboard card
  $('splDash').innerHTML=SPL.list.length?SPL.list.map(u=>`<tr><td><b>${esc(u.name)}</b></td><td class="mut">${esc(splTxt(u))}${u.offIn>=0?(u.offT?' · off at '+splOffAt(u):' · off timer set'):''}</td><td style="text-align:right;white-space:nowrap">`+splComp(u,true)+' '+
    (u.kind==1?`<label class="switch" title="On / off"><input type="checkbox" ${u.st.on?'checked':''} onchange="splPower(${u.id})"><span class="slider"></span></label>`:'')+
    `</td></tr>`).join(''):'<tr><td class="mut">No air conditioners added yet.</td></tr>';
  // tab: keep a settings panel the user is typing in
  if(document.activeElement&&$('splGrid').contains(document.activeElement)&&document.activeElement.matches('input[type=text],input[type=time],select'))return;
  $('splGrid').innerHTML=SPL.list.map(splCard).join('');
  $('splAddBtn').disabled=!SPL.free.length;
  $('splFree').textContent=SPL.free.length?`Free relays: ${SPL.free.join(', ')}`:'All relays are in use'+(SPL.acRelay||SPL.bsRelay?' ('+[SPL.acRelay?'relay 1 is used by ByPass cond':'',SPL.bsRelay?'relay 8 by Basement vent':''].filter(x=>x).join(', ')+')':'')}
function splCard(u){const id=u.id,s=u.st,on=u.kind==1&&!!s.on,dis=on?'':'disabled';
  let h=`<div class="card"><h3>${esc(u.name)} <span class="reg">relay ${u.relay}${u.kind==1?' · '+esc(u.proto):u.kind==2?' · recorded':''}</span></h3>`;
  if(!u.kind)h+=`<div class="note warn" style="margin-top:0">IR not set up. Open Settings below and scan the remote, or copy the IR settings from another air conditioner.</div>`;
  else if(u.kind==1){
    h+=`<div class="power"><button class="pwr sm ${on?'on':''}" onclick="splPower(${id})" title="On / off">⏻</button>`+
      `<div><div class="big" style="font-size:22px">${on?SPL_MODE[s.mode]:'Off'}</div><div class="mut">${esc(splTxt(u))}</div></div></div>`+
      `<div class="row" style="margin-top:10px"><div class="seg">${SPL_MODE.map((m,i)=>`<button class="${s.mode==i?'on':''}" ${dis} onclick="splSet(${id},'mode',${i})">${m}</button>`).join('')}</div></div>`+
      `<div class="row"><button class="btn" ${on&&s.mode!=4&&s.temp>16?'':'disabled'} onclick="splSet(${id},'temp',${s.temp-1})">−</button>`+
      `<span class="big" style="font-size:24px;min-width:74px;text-align:center">${s.mode==4?'--':s.temp}<span class="unit"> °C</span></span>`+
      `<button class="btn" ${on&&s.mode!=4&&s.temp<30?'':'disabled'} onclick="splSet(${id},'temp',${s.temp+1})">+</button></div>`+
      `<div class="row">Fan <select ${dis} onchange="splSet(${id},'fan',+this.value)">${SPL_FAN.map((f,i)=>`<option value="${i}" ${s.fan==i?'selected':''}>${f}</option>`).join('')}</select>`+
      `<label><input type="checkbox" ${dis} ${s.swing?'checked':''} onchange="splSet(${id},'swing',this.checked?1:0)"> Swing</label></div>`}
  else h+=`<div class="row">${u.cmds.map((c,i)=>`<button class="btn ${u.last==c?'pri':''}" onclick="splCmd(${id},${i})">${esc(c)}</button>`).join('')||'<span class="mut">No commands recorded yet.</span>'}</div>`;
  if(u.fb)h+=`<div class="row" style="margin-top:10px">${splComp(u)}</div>`;
  if(u.kind==1&&on||u.kind==2&&u.offCmd>=0)h+=splOffRow(u);
  if(u.kind)h+=`<div class="row mut">Last sent: ${u.ago<0?'never':dur(u.ago)+' ago'}`+
    (u.kind==1?` <button class="btn" onclick="splSend(${id})" title="Send the shown state again, e.g. after the AC was changed with its own remote">Send again</button>`:'')+`</div>`;
  // settings
  const others=SPL.list.filter(o=>o.id!=id&&o.kind);
  const ir=u.kind==1?`${esc(u.proto)}${u.model?', model '+esc(u.model):''} <span class="mut">— commands are built by the controller</span>`:
    u.kind==2?`Recorded commands (${u.cmds.length})`:'<span class="mut">not set up</span>';
  h+=`<details ${SPL_OPEN[id]?'open':''} ontoggle="SPL_OPEN[${id}]=this.open"><summary>Settings</summary>`+
    `<table style="margin-top:6px"><tr><td>Name</td><td><input type="text" id="splN${id}" value="${esc(u.name)}" maxlength="23" style="width:100%"></td></tr>`+
    `<tr><td>Relay</td><td><select id="splR${id}">${splRelayOpts(u.relay)}</select></td></tr>`+
    `<tr><td>Compressor</td><td><label><input type="checkbox" id="splF${id}" ${u.fb?'checked':''}> Feedback on input X${u.relay}</label> <span class="mut">— contact closed = compressor running (relay on the compressor's 220 V)</span></td></tr>`+
    `<tr><td>IR</td><td>${ir}</td></tr>`+
    (u.kind==2?`<tr><td>Off command</td><td><select id="splOC${id}"><option value="-1">none (no off timer)</option>${u.cmds.map((c,i)=>`<option value="${i}" ${u.offCmd==i?'selected':''}>${esc(c)}</option>`).join('')}</select></td></tr>`:'')+`</table>`;
  if(u.kind==2)h+=`<table style="margin-top:6px"><tr><th>Recorded command</th><th></th></tr>`+u.cmds.map((c,i)=>`<tr><td>${esc(c)}</td><td style="text-align:right;white-space:nowrap">`+
    `<button class="btn" onclick="splCmd(${id},${i})">Send</button> <button class="btn" title="Delete" onclick="splCmdDel(${id},${i})">✕</button></td></tr>`).join('')+`</table>`;
  h+=`<div class="row"><button class="btn pri" onclick="splSave(${id})">Save</button>`+
    `<button class="btn" onclick="splScan(${id})">${u.kind==2?'Record command':'Scan remote'}</button>`+
    (others.length?`<select id="splC${id}">${others.map(o=>`<option value="${o.id}">${esc(o.name)}</option>`).join('')}</select><button class="btn" onclick="splCopy(${id})">Copy IR</button>`:'')+
    `<span style="flex:1"></span><button class="btn dng" onclick="splDel(${id})">Delete</button></div></details></div>`;
  return h}
// off timer: "in N min" or "at HH:MM" (the next time it comes); turning the AC off by hand cancels it
const SPL_OFF=[30,60,90,120,180,240,360,480],SPL_AT={};
const splOffAt=u=>{const t=new Date(u.offT*1000);return hm(t.getHours()*60+t.getMinutes())};
const splLeft=s=>{const m=Math.ceil(s/60);return m<60?m+' min':Math.floor(m/60)+' h'+(m%60?' '+m%60+' min':'')};
function splOffRow(u){const id=u.id;
  if(u.offIn>=0)return`<div class="row"><span class="flag on">Turns off${u.offT?' at '+splOffAt(u):''}</span><span class="mut">in ${splLeft(u.offIn)}</span>`+
    `<button class="btn" onclick="splOffSet(${id},{min:0})">Cancel</button></div>`;
  const at=!!SPL_AT[id];
  return`<div class="row">Turn off <select onchange="splOffPick(${id},this.value)"><option value="">never</option>`+
    SPL_OFF.map(m=>`<option value="${m}">in ${m<60?m+' min':m/60+' h'}</option>`).join('')+`<option value="at" ${at?'selected':''}>at time…</option></select>`+
    (at?`<input type="time" id="splAt${id}" value="23:00"><button class="btn pri" onclick="splOffSet(${id},{at:toMin($('splAt${id}').value)})">Set</button>`:'')+`</div>`}
function splOffPick(id,v){if(v=='at'){SPL_AT[id]=true;document.activeElement?.blur();renderSplits();$('splAt'+id)?.focus();return}
  SPL_AT[id]=false;if(v)splOffSet(id,{min:+v})}
async function splOffSet(id,q){const u=splU(id);document.activeElement?.blur();
  if(done(await call('/api/split/offtimer',{id,...q}),q.min===0?'Off timer cancelled':`${u.name} will turn off`))SPL_AT[id]=false;
  await loadSplits()}
// controls: the change shows at once and is sent 0.6 s after the last click, so − − − sends one command
function splSet(id,k,v){const u=splU(id);if(!u)return;u.st[k]=v;renderSplits();clearTimeout(SPL_T[id]);SPL_T[id]=setTimeout(()=>splSend(id),600)}
function splPower(id){const u=splU(id);if(!u)return;u.st.on=u.st.on?0:1;clearTimeout(SPL_T[id]);return splSend(id)}
async function splSend(id){const u=splU(id);if(!u)return;done(await call('/api/split/send',{id,...u.st}));await loadSplits()}
async function splCmd(id,i){const u=splU(id);done(await call('/api/split/send',{id,cmd:i}),`${u.name}: “${u.cmds[i]}” sent`);await loadSplits()}
async function splCmdDel(id,i){const u=splU(id);if(!confirm(`Delete the recorded command “${u.cmds[i]}”?`))return;done(await call('/api/split/cmddel',{id,cmd:i}));await loadSplits()}
async function splSave(id){if(done(await call('/api/split/cfg',{id,name:$('splN'+id).value,relay:$('splR'+id).value,fb:$('splF'+id).checked?1:0,...($('splOC'+id)?{offCmd:$('splOC'+id).value}:{})}),'Saved')){document.activeElement?.blur();await loadSplits()}}
async function splAdd(){const r=SPL.free[0],n=SPL.list.length+1;
  const j=await call('/api/split/cfg',{id:-1,name:'Air conditioner '+n,relay:r});
  if(done(j,`Added on relay ${r} — set the name and scan the remote`)){SPL_OPEN[j.id]=true;await loadSplits()}}
async function splDel(id){const u=splU(id);if(!confirm(`Delete “${u.name}” and its IR settings? Relay ${u.relay} becomes free.`))return;
  if(done(await call('/api/split/del',{id}),'Deleted'))await loadSplits()}
async function splCopy(id){const u=splU(id),f=splU(+$('splC'+id).value);
  if(u.kind&&!confirm(`Replace the IR settings of “${u.name}” with those of “${f.name}”?`))return;
  if(done(await call('/api/split/copy',{id,from:f.id}),`IR copied from ${f.name}`))await loadSplits()}
// scan dialog
const SCAN={id:-1,t:0};
async function splScan(id){const u=splU(id);SCAN.id=id;$('scName').textContent=u.name;$('scanDlg').classList.add('on');
  if(!done(await call('/api/ir/scan'))){splScanClose();return}scanPoll()}
async function scanPoll(){clearTimeout(SCAN.t);if(SCAN.id<0)return;const j=await get('/api/ir/scan');if(SCAN.id<0)return;
  renderScan(j);if(j.st==1)SCAN.t=setTimeout(scanPoll,500)}
async function splScanClose(){clearTimeout(SCAN.t);SCAN.id=-1;$('scanDlg').classList.remove('on');await call('/api/ir/stop')}
function renderScan(j){const u=splU(SCAN.id);if(!u)return;
  const again=`<button class="btn" onclick="splScan(${u.id})">Scan again</button>`,close=`<button class="btn" onclick="splScanClose()">Close</button>`;
  const learn=`<div class="row">Command name <input type="text" id="scCmd" maxlength="23" placeholder="e.g. Cool 24 °C" style="flex:1"></div>`;
  let b='',btn='';
  if(j.st==1){b=`<div class="note" style="margin-top:0">Point the remote at the controller (IR receiver on the board) and press one button, for example ON in cool mode at 24 °C.</div>`+
    `<div class="big" style="font-size:22px">Listening… <span class="unit">${j.left} s</span></div>`;btn=close}
  else if(j.st==3){b=`<div class="note warn" style="margin-top:0">Nothing received in 15 s. Hold the remote closer to the controller and try again.</div>`;btn=again+close}
  else if(j.st==2&&j.res){const r=j.res;
    b=`<table><tr><td>Protocol</td><td><b>${esc(r.proto)}</b>${r.model?', model '+esc(r.model):''}</td></tr>`+
      (r.known?`<tr><td>Decoded</td><td>${esc(r.desc)}</td></tr>`:'')+`<tr><td>Signal</td><td>${r.bits?r.bits+' bits, ':''}${r.len} pulses</td></tr></table>`;
    if(r.known){b+=`<div class="note">The controller knows this protocol and can build every command (on/off, mode, temperature, fan, swing) for “${esc(u.name)}”.</div>`;
      btn=`<button class="btn pri" onclick="scanUse()">Use ${esc(r.proto)} for ${esc(u.name)}</button>`+again+close+
        `<details style="width:100%"><summary>Save this signal as a recorded command instead</summary>${learn}<div class="row"><button class="btn" onclick="scanLearn()">Save command</button></div></details>`}
    else{b+=`<div class="note warn">This protocol is not recognised. Save the signal as a recorded command and the controller will send it unchanged. Record one command for each state you need (for example Off, Cool 24 °C, Heat 22 °C).</div>`+learn+
        (u.kind==1?`<div class="mut">“${esc(u.name)}” switches from ${esc(u.proto)} to recorded commands.</div>`:'');
      btn=`<button class="btn pri" onclick="scanLearn()">Save command</button>`+again+close}}
  $('scBody').innerHTML=b;$('scBtns').innerHTML=btn}
async function scanUse(){const id=SCAN.id;if(done(await call('/api/ir/use',{id}),'IR protocol set')){SPL_OPEN[id]=false;splScanClose();await loadSplits()}}
async function scanLearn(){const id=SCAN.id,n=$('scCmd').value.trim();if(!n){toast('Enter a command name');$('scCmd').focus();return}
  if(done(await call('/api/ir/learn',{id,name:n}),`Command “${n}” saved`)){splScanClose();await loadSplits()}}
// every 30 s; every 5 s while an AC has compressor feedback
let SPL_POLL=0;setInterval(()=>{const fb=SPL&&SPL.list.some(u=>u.fb);if(++SPL_POLL<(fb?1:6))return;SPL_POLL=0;
  if((TAB=='splits'||TAB=='dash')&&!document.hidden&&SCAN.id<0)loadSplits()},5000);

// ---------- config load ----------
async function loadConfig(){
  const c=await get('/api/config');if(!c||!c.link)return;CFG=c;
  $('lAddr').value=c.link.addr;$('lBaud').value=c.link.baud;$('lFmt').value=c.link.fmt;$('lPoll').value=c.link.poll;
  $('lTo').value=c.link.to;$('lWfc').value=c.link.wfc;
  $('rstOn').checked=!!c.rst.on;$('rstDelay').value=c.rst.delay;
  $('rulesOn').checked=!!c.rules.on;$('hyst').value=c.rules.hyst;$('hold').value=c.rules.hold;$('fb').value=c.rules.fb;
  RULES=c.rules.list.map(r=>r.slice());renderRules();
  $('timerOn').checked=!!c.tmr.on;$('rev').value=c.tmr.rev;TIMER=c.tmr.d.map(d=>d.map(p=>p.slice()));renderTimer();
  $('evHeatP').value=c.en.hp;$('evElP').value=c.en.ep;renderFlowTbl(c.en.flow,c.en.fanw);
  const a=c.ac;$('acOn').checked=!!a.on;$('acTgtIn').value=a.tgt;$('acD').value=a.d;$('acHyst').value=a.hyst;$('acHold').value=a.hold;
  $('acHrs').checked=!!a.hrs;$('acFrom').value=hm(a.from);$('acTo').value=hm(a.to);acHrsUi();fillTg(c.tg);loadSplits();
  $('prBs').value=c.pr.bs;$('prBe').value=c.pr.be;$('prBm').value=c.pr.bm;$('prAs').value=c.pr.as;$('prAe').value=c.pr.ae;fillAuth(c.auth)}
function fillAuth(a){$('auOn').checked=!!a.on;$('auUser').value=a.user;$('auPass').value=$('auPass2').value='';
  $('auPass').placeholder=a.set?'unchanged':'';const f=$('auFlag');f.textContent=a.on?'on · '+a.user:a.set?'off':'not set';f.className='flag'+(a.on?' on':'')}
async function saveAuth(){const on=$('auOn').checked,u=$('auUser').value.trim(),p=$('auPass').value;
  if(p!=$('auPass2').value){toast('The passwords differ');return}
  if(on&&!p&&!CFG.auth.set){toast('Enter a password');return}
  if(on&&!confirm('Turn the web login on? The browser will ask for the user name and password. Forgot it? /weblogin off in the Telegram bot, weblogin off over USB serial, or BOOT held 10 s.'))return;
  if(done(await call('/api/config',{section:'auth',on:on?1:0,user:u,pass:p}),on?'Web login on':'Web login saved'))loadConfig()}
function acHrsUi(){$('acFrom').disabled=$('acTo').disabled=!$('acHrs').checked}
async function saveAc(){
  if($('acHrs').checked&&$('acFrom').value==$('acTo').value){toast('Start and end time must differ');return}
  if(done(await call('/api/config',{section:'ac',on:$('acOn').checked?1:0,tgt:Math.round($('acTgtIn').value),d:Math.round($('acD').value),hyst:Math.round($('acHyst').value),
    hold:Math.round($('acHold').value),hrs:$('acHrs').checked?1:0,from:toMin($('acFrom').value),to:toMin($('acTo').value)}),'ByPass cond saved'))loadConfig()}
async function saveLink(){
  if(!confirm('Apply new link settings? Wrong values stop communication with the unit.'))return;
  if(done(await call('/api/config',{section:'link',addr:$('lAddr').value,baud:$('lBaud').value,fmt:$('lFmt').value,
    poll:$('lPoll').value,to:$('lTo').value,wfc:$('lWfc').value}),'Link settings saved'))loadConfig()}

// ---------- advanced ----------
function renderRegs(){
  let h='<tr><th>Reg</th><th>Name</th><th>Raw (hex)</th><th>Value</th><th></th></tr>';
  for(let r=0;r<=22;r++){const m=META[r],v=R[r];
    h+=`<tr><td><span class="reg">R${r}</span></td><td>${m.n}</td>`+
     `<td style="font-family:monospace">${v==null?'--':'0x'+v.toString(16).toUpperCase().padStart(4,'0')}</td>`+
     `<td>${v==null?'--':m.co2?toDisp(r,v)+' ppm':s16(v)}</td>`+
     `<td><button class="btn" title="Copy this register and its value into Raw register access" onclick="useReg(${r},${v??0})">Load to raw access</button></td></tr>`}
  $('regTbl').innerHTML=h}
for(const id of ['rawReg','rawCnt','rawVal']){const v=localStorage[id];if(v!=null)$(id).value=v;$(id).addEventListener('change',()=>localStorage[id]=$(id).value)}
if(localStorage.rawOut)$('rawOut').textContent=localStorage.rawOut;
if(localStorage.linkFans==='0')$('linkFans').checked=false;
function useReg(r,v){$('rawReg').value=r;$('rawVal').value=v;$('rawCnt').value=1;
  for(const id of ['rawReg','rawCnt','rawVal'])localStorage[id]=$(id).value;
  $('rawReg').closest('.card').scrollIntoView({behavior:'smooth',block:'center'});$('rawVal').focus();$('rawVal').select();
  toast(`R${r} loaded into Raw register access`)}
async function raw(op){
  for(const id of ['rawReg','rawCnt','rawVal'])localStorage[id]=$(id).value;
  const q={op,reg:$('rawReg').value};
  if(op[0]=='r')q.cnt=$('rawCnt').value;
  else{if(!confirm(`Write ${$('rawVal').value} to register ${q.reg} with ${op=='w6'?'FC06':'FC16'}?`))return;
    if(op=='w6')q.val=$('rawVal').value;else q.vals=$('rawVal').value}
  const j=await call('/api/raw',q);
  $('rawOut').textContent=(j.ok?(op[0]=='r'?'Values: '+j.vals.map((v,i)=>`R${+q.reg+i}=${v} (${s16(v)})`).join(', '):'Write OK'):'Error: '+j.err)+
    `\nTX: ${j.tx||''}\nRX: ${j.rx||'-'}`;localStorage.rawOut=$('rawOut').textContent}
async function loadLog(){const j=await get('/api/log');if(Array.isArray(j)){const l=$('log');l.textContent=j.join('\n');l.scrollTop=1e9}}

// ---------- energy ----------
const EV={range:'24h',data:null};
const C1='var(--series-1)',C2='var(--series-2)',C3='var(--series-3)',C4='var(--series-4)';
const evF=(t,o)=>new Date(t).toLocaleString('en-GB',o);
const EV_FMT={
  '24h':{tx:t=>evF(t,{hour:'2-digit',minute:'2-digit'}),tt:t=>evF(t,{weekday:'short',hour:'2-digit',minute:'2-digit'}),
         bx:t=>evF(t,{hour:'2-digit'}),bt:t=>evF(t,{hour:'2-digit',minute:'2-digit'})+' – '+evF(t+36e5,{hour:'2-digit',minute:'2-digit'})},
  '7d': {tx:t=>evF(t,{weekday:'short',day:'numeric'}),tt:t=>evF(t,{weekday:'short',day:'numeric',hour:'2-digit',minute:'2-digit'}),
         bx:t=>evF(t,{weekday:'short',day:'numeric'}),bt:t=>evF(t,{weekday:'long',day:'numeric',month:'short'})},
  '30d':{tx:t=>evF(t,{day:'numeric',month:'short'}),tt:t=>evF(t,{weekday:'short',day:'numeric',month:'short'}),
         bx:t=>evF(t,{day:'numeric',month:'short'}),bt:t=>evF(t,{weekday:'short',day:'numeric',month:'short'})},
  '12m':{tx:t=>evF(t,{month:'short'}),tt:t=>evF(t,{day:'numeric',month:'short',year:'numeric'}),
         bx:t=>evF(t,{month:'short'}),bt:t=>evF(t,{month:'long',year:'numeric'})}};
function evTicks(lo,hi,n){if(hi-lo<1e-9){lo-=1;hi+=1}
  const raw=(hi-lo)/n,p=10**Math.floor(Math.log10(raw)),st=[1,2,2.5,5,10].map(m=>m*p).find(x=>x>=raw);
  const r=[];for(let v=Math.floor(lo/st)*st;v<=Math.ceil(hi/st)*st+st/2;v+=st)r.push(+v.toFixed(6));return r}
function evEl(tag,cls,txt){const e=document.createElement(tag);if(cls)e.className=cls;if(txt!=null)e.textContent=txt;return e}
function evTipRow(color,name,val,box){const r=evEl('div','r'),k=evEl('i');k.style.background=color;
  if(box){k.style.width='10px';k.style.height='10px';k.style.borderRadius='2px'}
  r.append(k,evEl('span',null,name),evEl('b',null,val));return r}
function evPlaceTip(tip,svg,xVb,W){const r=svg.getBoundingClientRect(),px=xVb/W*r.width;
  tip.style.display='block';const w=tip.offsetWidth;tip.style.left=(px+14+w>r.width?px-14-w:px+14)+'px';tip.style.top='8px'}
function evLegend(id,items){$(id).replaceChildren(...items.map(it=>{const s=evEl('span'),k=evEl('i',it.box?'box':'');
  k.style.background=it.dash?`repeating-linear-gradient(90deg,${it.color} 0 4px,transparent 4px 7px)`:it.color;
  s.append(k,document.createTextNode(it.name));return s}))}
function evEmpty(el,msg){el.replaceChildren(evEl('div','mut',msg));el.firstChild.style.padding='30px';el.firstChild.style.textAlign='center'}

function evLine(el,o){
  const W=960,H=o.h||260,ml=40,mr=o.endLabels?96:16,mt=12,mb=26,iw=W-ml-mr,ih=H-mt-mb,n=o.x.length;
  const all=o.series.flatMap(s=>s.v).filter(v=>v!=null);
  if(!all.length){evEmpty(el,'No data for this period yet');return}
  if(o.ref)all.push(o.ref.v);
  const tk=o.fixedY?evTicks(o.fixedY[0],o.fixedY[1],5):evTicks(Math.min(...all),Math.max(...all),5);
  const lo=tk[0],hi=tk[tk.length-1],X=i=>ml+(n<2?iw/2:i*iw/(n-1)),Y=v=>mt+ih-(v-lo)/(hi-lo)*ih;
  let s=`<svg viewBox="0 0 ${W} ${H}" role="img" aria-label="${o.aria}">`;
  for(const v of tk)s+=`<line x1="${ml}" x2="${ml+iw}" y1="${Y(v)}" y2="${Y(v)}" stroke="var(--grid)"/><text x="${ml-8}" y="${Y(v)+4}" text-anchor="end">${v}${o.unit}</text>`;
  const nt=n<=13?n:7;
  for(let k=0;k<nt;k++){const i=Math.round(k*(n-1)/Math.max(1,nt-1));
    s+=`<text x="${X(i)}" y="${H-6}" text-anchor="${nt>1&&k==0?'start':nt>1&&k==nt-1?'end':'middle'}">${o.fmtX(o.x[i])}</text>`}
  if(o.ref)s+=`<line x1="${ml}" x2="${ml+iw}" y1="${Y(o.ref.v)}" y2="${Y(o.ref.v)}" stroke="var(--text-secondary)" stroke-dasharray="5 4"/>`+
    `<text x="${ml+iw-4}" y="${Y(o.ref.v)-6}" text-anchor="end">${o.ref.label}</text>`;
  const ends=[];
  for(const se of o.series){let d='',pen=false,single=[];
    se.v.forEach((v,i)=>{if(v==null){pen=false;return}
      const prevNull=i==0||se.v[i-1]==null,nextNull=i==n-1||se.v[i+1]==null;if(prevNull&&nextNull)single.push(i);
      d+=(pen?'L':'M')+X(i).toFixed(1)+','+Y(v).toFixed(1);pen=true});
    s+=`<path d="${d}" fill="none" stroke="${se.color}" stroke-width="2" stroke-linejoin="round" stroke-linecap="round" ${se.dash?'stroke-dasharray="6 4"':''}/>`;
    for(const i of single)s+=`<circle cx="${X(i)}" cy="${Y(se.v[i])}" r="3" fill="${se.color}"/>`;
    let li=-1;se.v.forEach((v,i)=>{if(v!=null)li=i});
    if(o.endLabels&&li>=0)ends.push({y:Y(se.v[li]),name:se.short||se.name,color:se.color})}
  ends.sort((a,b)=>a.y-b.y);for(let i=1;i<ends.length;i++)if(ends[i].y-ends[i-1].y<15)ends[i].y=ends[i-1].y+15;
  for(const e of ends)s+=`<line x1="${ml+iw+6}" x2="${ml+iw+16}" y1="${e.y}" y2="${e.y}" stroke="${e.color}" stroke-width="2"/><text x="${ml+iw+20}" y="${e.y+4}">${e.name}</text>`;
  s+=`<line class="xh" x1="0" x2="0" y1="${mt}" y2="${mt+ih}" stroke="var(--text-secondary)" stroke-width="1" visibility="hidden"/>`;
  for(const se of o.series)s+=`<circle class="dt" r="4" fill="${se.color}" stroke="var(--surface-1)" stroke-width="2" visibility="hidden"/>`;
  s+=`<rect x="${ml}" y="${mt}" width="${iw}" height="${ih}" fill="transparent"/></svg>`;
  el.innerHTML=s;const tip=evEl('div','ev-tip');el.append(tip);
  const svg=el.querySelector('svg'),xh=svg.querySelector('.xh'),dots=[...svg.querySelectorAll('.dt')];
  svg.onpointermove=e=>{const r=svg.getBoundingClientRect(),sx=(e.clientX-r.left)*W/r.width;
    const i=Math.max(0,Math.min(n-1,Math.round((sx-ml)/iw*(n-1)))),x=X(i);
    xh.setAttribute('x1',x);xh.setAttribute('x2',x);xh.setAttribute('visibility','visible');
    const rows=[evEl('div','h',o.fmtTip(o.x[i]))];
    o.series.forEach((se,k)=>{const v=se.v[i];
      if(v==null){dots[k].setAttribute('visibility','hidden');rows.push(evTipRow(se.color,se.name,'—'));return}
      dots[k].setAttribute('cx',x);dots[k].setAttribute('cy',Y(v));dots[k].setAttribute('visibility','visible');
      rows.push(evTipRow(se.color,se.name,v.toFixed(1)+o.unit))});
    tip.replaceChildren(...rows);evPlaceTip(tip,svg,x,W)};
  svg.onpointerleave=()=>{tip.style.display='none';xh.setAttribute('visibility','hidden');dots.forEach(d=>d.setAttribute('visibility','hidden'))};
}

function evBars(el,o){
  const W=960,H=270,ml=48,mr=16,mt=26,mb=26,iw=W-ml-mr,ih=H-mt-mb,n=o.x.length,ns=o.series.length;
  const mx=Math.max(0,...o.series.flatMap(s=>s.v).filter(v=>v!=null));
  if(mx<=0){evEmpty(el,'No energy data for this period yet');return}
  const tk=evTicks(0,mx,5),hi=tk[tk.length-1],Y=v=>mt+ih-v/hi*ih;
  const gw=iw/n,bw=Math.max(3,Math.min(26,(gw*0.72-2*(ns-1))/ns));
  let s=`<svg viewBox="0 0 ${W} ${H}" role="img" aria-label="${o.aria}">`;
  for(const v of tk)s+=`<line x1="${ml}" x2="${ml+iw}" y1="${Y(v)}" y2="${Y(v)}" stroke="var(--grid)"/><text x="${ml-8}" y="${Y(v)+4}" text-anchor="end">${v}</text>`;
  const every=Math.ceil(n/12);
  for(let i=0;i<n;i++){const x0=ml+i*gw+(gw-(ns*bw+2*(ns-1)))/2;
    o.series.forEach((se,j)=>{const v=se.v[i];if(!(v>0))return;const x=x0+j*(bw+2),y=Y(v),y0=Y(0),r=Math.min(4,bw/2,y0-y);
      s+=`<path d="M${x},${y0}V${y+r}Q${x},${y} ${x+r},${y}H${x+bw-r}Q${x+bw},${y} ${x+bw},${y+r}V${y0}Z" fill="${se.color}"/>`});
    if(i%every==0)s+=`<text x="${ml+i*gw+gw/2}" y="${H-6}" text-anchor="middle">${o.fmtX(o.x[i])}</text>`;
    s+=`<rect class="hit" data-i="${i}" x="${ml+i*gw}" y="${mt}" width="${gw}" height="${ih}" fill="transparent"/>`}
  s+=`<line x1="${ml}" x2="${ml+iw}" y1="${Y(0)}" y2="${Y(0)}" stroke="var(--text-secondary)"/>`;
  s+=`<text x="${ml-8}" y="12" text-anchor="end">kWh</text></svg>`;
  el.innerHTML=s;const tip=evEl('div','ev-tip');el.append(tip);const svg=el.querySelector('svg');
  svg.querySelectorAll('.hit').forEach(h=>{h.onpointerenter=()=>{const i=+h.dataset.i;h.setAttribute('fill','rgba(0,0,0,.04)');
    tip.replaceChildren(evEl('div','h',o.fmtTip(o.x[i])),...o.series.map(se=>evTipRow(se.color,se.name,se.v[i]==null?'no data':se.v[i].toFixed(2)+' kWh',true)),...(o.extra?o.extra(i):[]));
    evPlaceTip(tip,svg,ml+i*gw+gw,W)};
    h.onpointerleave=()=>{h.setAttribute('fill','transparent');tip.style.display='none'}});
}
function evTile(label,val,unit,sub,color){const t=evEl('div','ev-tile'),l=evEl('div','lbl');
  if(color){const k=evEl('span','ev-key');k.style.background=color;l.append(k)}
  l.append(document.createTextNode(label));const v=evEl('div','v',val+' ');v.append(evEl('small',null,unit));
  t.append(l,v,evEl('div','s',sub));return t}

async function loadEnergy(){
  const d=await get('/api/history',{range:EV.range});
  if(!d.temp){$('evMsg').style.display='block';$('evMsg').textContent='History not available: '+(d.err||'error')+
    '. Data is recorded only while the controller knows the time (NTP) and reads the unit.';EV.data=null;renderEnergy();loadStorage();return}
  $('evMsg').style.display='none';EV.data=d;renderEnergy();loadStorage()}
// /api/storage: fs[] = {name, total, used, low, stop, dirs: [path, what, bytes, files, days kept], guard: [s ago, text] | null}
const kb=b=>b<1024*1024?Math.round(b/1024)+' KB':(b/1048576).toFixed(2)+' MB';
const stoSum=(s,pre,fs)=>{const f=s.fs.find(x=>x.name==(fs||'main'));return f?f.dirs.filter(d=>!pre||pre.includes(d[0])).reduce((a,d)=>a+d[2],0):0};
async function loadStorage(){const s=await get('/api/storage');if(!s.ok){$('evStore').textContent='';return}
  const f=s.fs.find(x=>x.name=='main');
  $('evStore').textContent=`History ${kb(stoSum(s,['/m','/h','/d']))} · flash ${kb(f.used)} of ${kb(f.total)} used`}
const STO_COL={'/m':'#2a78d6','/h':'#2a78d6','/d':'#2a78d6','/dbm':'#eb6834','/dbh':'#eb6834','/dbe':'#eb6834',
  '/ir':'#1baf7a'};
const stoCol=(f,d)=>f.name=='wpm'?'#eda100':STO_COL[d]||'var(--mut)';
const keepTxt=d=>!d?'always':d%365==0&&d>=730?d/365+' years':d>=60?Math.round(d/30.4)+' months':d+' days';
async function loadStorageTbl(){const s=await get('/api/storage');if(!s.ok){$('stoTbl').textContent='Not available: '+(s.err||'error');return}
  let h='';
  for(const f of s.fs){const free=f.total-f.used,other=f.used-f.dirs.reduce((a,d)=>a+d[2],0),low=free<f.low;
    h+=`<div class="row" style="justify-content:space-between;margin-top:${h?14:0}px"><b>${f.name=='main'?'Main flash':esc(f.name.toUpperCase())+' flash'}</b>`+
      `<span class="mut">${kb(f.used)} of ${kb(f.total)} used · ${kb(free)} free ${low?flag(free<f.stop?'writing stopped':'low space','err'):''}</span></div>`;
    h+='<div class="stobar">'+f.dirs.map(d=>`<div title="${esc(d[1])}: ${kb(d[2])}" style="width:${100*d[2]/f.total}%;background:${stoCol(f,d[0])};border-right:1px solid #fff"></div>`).join('')+
      `<div title="Settings and file system: ${kb(other)}" style="width:${100*Math.max(0,other)/f.total}%;background:#b9c2ca"></div></div>`;
    h+='<table><tr><th>Folder</th><th>Contents</th><th>Files</th><th>Size</th><th>Kept</th></tr>';
    for(const d of f.dirs)h+=`<tr><td style="font-family:monospace"><span class="ev-key" style="background:${stoCol(f,d[0])}"></span> ${esc(d[0])}</td>`+
      `<td>${esc(d[1])}</td><td>${d[3]}</td><td>${kb(d[2])}</td><td>${keepTxt(d[4])}</td></tr>`;
    h+=`<tr><td class="mut" colspan="3">Settings, file system overhead</td><td>${kb(Math.max(0,other))}</td><td></td></tr></table>`;
    if(f.guard)h+=`<div class="mut" style="margin-top:4px">Storage check ${dur(f.guard[0])} ago: ${esc(f.guard[1])}</div>`}
  $('stoTbl').innerHTML=h}
async function clearHistory(){
  if(!confirm('Delete all temperature and energy history on the controller? This cannot be undone.'))return;
  if(done(await call('/api/history/clear'),'History cleared'))loadEnergy()}

function renderEnergy(){
  const d=EV.data,r=EV.range,F=EV_FMT[r],hp=+$('evHeatP').value,ep=+$('evElP').value;
  const rangeTxt={'24h':'last 24 h','7d':'last 7 days','30d':'last 30 days','12m':'last 12 months'}[r];
  if(!d){$('evTiles').replaceChildren();['evTemp','evEn','evEff'].forEach(id=>evEmpty($(id),'No data'));return}
  // temp rows: [t, room = RA, out = FR (outdoor intake), exh = OA (exhaust), sup = SA], °C × 10
  const T=d.temp.map(x=>({t:x[0]*1000,ra:x[1]==null?null:x[1]/10,fr:x[2]==null?null:x[2]/10,oa:x[3]==null?null:x[3]/10,sa:x[4]==null?null:x[4]/10}));
  const B=d.bars.map(x=>({t:x[0]*1000,kept:x[1]==null?null:x[1]/1000,lost:x[2]==null?null:x[2]/1000,fan:x[3]==null?null:x[3]/1000,out:x[4]==null?null:x[4]/10}));
  B.forEach(b=>b.eff=b.kept>0.005?100*b.kept/(b.kept+b.lost):null);
  const tot=B.reduce((a,b)=>({kept:a.kept+(b.kept||0),lost:a.lost+(b.lost||0),fan:a.fan+(b.fan||0)}),{kept:0,lost:0,fan:0});
  const without=tot.kept+tot.lost,pct=without?Math.round(100*tot.kept/without):0;
  const f1=v=>v<10?v.toFixed(2):v.toFixed(1);
  $('evTiles').replaceChildren(
    evTile('Heat kept at home',f1(tot.kept),'kWh',without?`${pct} % of ${f1(without)} kWh you would lose without the HRV`:'no heating in this period',C1),
    evTile('Heat lost',f1(tot.lost),'kWh','not recovered; heating has to cover it',C2),
    evTile('Fan electricity',f1(tot.fan),'kWh',`≈ ${(tot.fan*ep).toFixed(0)} ₴`),
    evTile('Net saving',(tot.kept*hp-tot.fan*ep).toFixed(0),'₴',rangeTxt),
    evTile('Return on fan power',tot.fan>0.001?(tot.kept/tot.fan).toFixed(1):'—','×','kWh of heat kept per kWh of fan electricity'));
  $('evTempSub').textContent=r=='24h'?'10-minute averages':r=='7d'?'hourly averages':'daily averages';
  const ts=[{name:'Return air (RA)',short:'RA',color:C1,v:T.map(x=>x.ra)},{name:'Supply air (SA)',short:'SA',color:C4,v:T.map(x=>x.sa)},
            {name:'Exhaust air (OA)',short:'OA',color:C3,v:T.map(x=>x.oa)},{name:'Fresh air (FR)',short:'FR',color:C2,v:T.map(x=>x.fr)}];
  evLegend('evTempLeg',ts);
  evLine($('evTemp'),{x:T.map(x=>x.t),series:ts,unit:'°',fmtX:F.tx,fmtTip:F.tt,endLabels:1,aria:'Temperatures, '+rangeTxt});
  const en=[{name:'Heat kept',color:C1,v:B.map(b=>b.kept)},{name:'Heat lost',color:C2,v:B.map(b=>b.lost)}];
  evLegend('evEnLeg',en.map(e=>({...e,box:1})));
  evBars($('evEn'),{x:B.map(b=>b.t),series:en,fmtX:F.bx,fmtTip:F.bt,aria:'Heat kept and lost, '+rangeTxt,
    extra:i=>B[i].fan==null?[]:[evTipRow('transparent','Fan electricity',B[i].fan.toFixed(2)+' kWh'),evTipRow('transparent','Avg outdoor (FR)',B[i].out==null?'—':B[i].out.toFixed(1)+' °C')]});
  evLine($('evEff'),{x:B.map(b=>b.t),series:[{name:'Efficiency',color:C1,v:B.map(b=>b.eff)}],unit:'%',fixedY:[0,100],h:200,
    ref:{v:75,label:'Spec 75 %'},fmtX:F.bx,fmtTip:F.bt,aria:'Heat recovery efficiency, '+rangeTxt});
  let h='<table><tr><th>Period</th><th>Kept kWh</th><th>Lost kWh</th><th>Fan kWh</th><th>Efficiency</th><th>Avg outdoor (FR)</th></tr>';
  const n2=v=>v==null?'—':v.toFixed(2);
  for(const b of B)h+=`<tr><td>${F.bt(b.t)}</td><td>${n2(b.kept)}</td><td>${n2(b.lost)}</td><td>${n2(b.fan)}</td><td>${b.eff==null?'—':b.eff.toFixed(0)+' %'}</td><td>${b.out==null?'—':b.out.toFixed(1)+' °C'}</td></tr>`;
  $('evTbl').innerHTML=h+'</table>'}
function evToggleTable(){const t=$('evTbl'),on=t.style.display=='none';t.style.display=on?'block':'none';$('evTblBtn').textContent=on?'Hide table':'Show table'}
$('evRange').onclick=e=>{const r=e.target.dataset.r;if(!r)return;EV.range=r;
  [...$('evRange').children].forEach(b=>b.classList.toggle('on',b.dataset.r==r));loadEnergy()};
function renderFlowTbl(flow,fanw){let h='<tr><th>Speed</th><th>Code</th><th>Airflow m³/h</th><th>Fans W</th></tr>';
  for(let i=1;i<=10;i++)h+=`<tr><td>${i}</td><td class="mut">${SPEED_CODES[i]}</td><td><input type="number" id="fl${i}" value="${flow[i]}"></td><td><input type="number" id="fw${i}" value="${fanw[i]}"></td></tr>`;
  $('evFlowTbl').innerHTML=h}
function flowDefaults(){renderFlowTbl(FLOW_DEF,FANW_DEF);toast('Defaults filled — press Save')}
async function saveEnergy(){const fl=[0],fw=[0];for(let i=1;i<=10;i++){fl.push(+$('fl'+i).value||0);fw.push(+$('fw'+i).value||0)}
  done(await call('/api/config',{section:'en',hp:$('evHeatP').value,ep:$('evElP').value,flow:fl.join(','),fanw:fw.join(',')}),'Energy settings saved')}
setInterval(()=>{if(TAB=='energy'&&!document.hidden)loadEnergy()},60000);
setInterval(()=>{if(TAB=='adv'&&!document.hidden)loadLog()},5000);

// ---------- debug inputs ----------
// Channels: src 0..7 = X1..X8 (digital), 8 = ADC01, 9 = ADC02 (NTC). History comes per source; cols tells which sources a point holds.
const DSRC=['X1','X2','X3','X4','X5','X6','X7','X8','ADC01','ADC02'];
const DSRC_TXT=[...Array(8)].map((_,i)=>`X${i+1} (digital input)`).concat(['ADC01 (0–5 V input, NTC)','ADC02 (4–20 mA input, NTC)']);
const DCOL=['#2a78d6','#eb6834','#1baf7a','#eda100','#8e5bd0','#d6457a','#3aa6b9','#7a8a2a','#c0392b','#5b6b7a'];
const DBG={range:'today',data:null,live:null,hide:new Set(JSON.parse(localStorage.getItem('dbgHide')||'[]'))};
const DBG_TXT={today:'today',yday:'yesterday',week:'last 7 days',month:'last 30 days'};
const dCh=()=>DBG.live?DBG.live.ch:[];
const dColor=src=>DCOL[Math.max(0,dCh().findIndex(c=>c.src==src))%DCOL.length];
const dName=src=>{const c=dCh().find(c=>c.src==src);return c?c.name:DSRC[src]};
const dbgDur=s=>{if(s==null||s<0)return'—';s=Math.round(s/60);return s<60?s+' min':Math.floor(s/60)+' h '+String(s%60).padStart(2,'0')+' min'};
const dbgSec=s=>s<60?s+' s':s<3600?Math.floor(s/60)+' min '+String(s%60).padStart(2,'0')+' s':dbgDur(s);
const dbgOhm=o=>o>=1000?(o/1000).toFixed(2)+' kΩ':Math.round(o)+' Ω';
const dbgCut=(t,n)=>t.length>n?t.slice(0,n-1)+'…':t;
async function loadDbg(){const [l,h]=await Promise.all([get('/api/dbg'),get('/api/dbg/hist',{range:DBG.range})]);
  if(l&&l.ch){DBG.live=l;renderDbgLive()}
  DBG.data=h&&h.pts?h:null;$('dbgMsg').style.display=DBG.data?'none':'block';
  if(!DBG.data)$('dbgMsg').textContent='History not available: '+(h&&h.err||'error')+'. It is recorded only while the controller knows the time (NTP).';
  renderDbg();loadDbgStore()}
async function loadDbgLive(){const l=await get('/api/dbg');if(l&&l.ch){DBG.live=l;renderDbgLive()}}
async function loadDbgStore(){const s=await get('/api/storage');$('dbgStore').textContent=s.ok?'Debug history '+kb(stoSum(s,['/dbm','/dbh','/dbe'])):''}
function renderDbgLive(){const l=DBG.live,w=[];
  if(!l.hw.in)w.push('the input expander (PCF8574 at 0x26) does not answer, X1–X8 unknown');
  if(!l.hw.adc)w.push('the ADC (ADS1115 at 0x48) does not answer');
  $('dbgHw').style.display=w.length?'block':'none';$('dbgHw').textContent=w.length?'Board: '+w.join('; ')+'.':'';
  const cards=l.ch.map(c=>{const t=evEl('div','t'),key=`<span class="ev-key" style="background:${dColor(c.src)}"></span> `;
    const head=`<div class="lbl"><span title="${esc(c.name)}">${key}${esc(c.name)}</span><span style="white-space:nowrap"><span class="reg">${DSRC[c.src]}</span>`+
      `<button class="ib" title="Edit" onclick="ddOpen(${c.src})">✎</button><button class="ib" title="Delete" onclick="dbgDel(${c.src})">×</button></span></div>`;
    if(c.src<8)t.innerHTML=head+`<div class="big${c.on?' on':''}">${c.on==null?'--':c.on?'ON':'OFF'}</div>`+
      `<div class="mut">${c.on==null?'unknown':'for '+dur(c.since)}${c.inv?' · inverted':''}</div>`;
    else t.innerHTML=head+`<div class="big">${c.err||c.t==null?'--':c.t.toFixed(1)}<span class="unit">°C</span></div>`+
      `<div class="mut${c.err?' errtxt':''}">${c.err?'Sensor '+esc(c.err)+(c.v!=null?` · ${c.v.toFixed(3)} V`:''):`${c.v.toFixed(3)} V · NTC ${dbgOhm(c.ohm)}`}</div>`;
    return t});
  const free=DSRC.map((_,i)=>i).filter(i=>!l.ch.some(c=>c.src==i)),add=evEl('button','t add',free.length?'+ Add channel':'All inputs are in use');
  add.disabled=!free.length;add.onclick=()=>ddOpen(-1);
  $('dbgCards').replaceChildren(...cards,add);
  if(DD.src>=0&&$('dbgDlg').classList.contains('on'))ddLive()}
function dbgTicks(d){const n=d.pts.length,st=d.step*1000,r=[];
  for(let i=0;i<=n;i++){const t=new Date(d.t0*1000+i*st);if(t.getMinutes())continue;const h=t.getHours();
    if(d.step==60){if(h%3==0)r.push({i,l:h==0&&i?'24:00':String(h).padStart(2,'0')+':00'})}
    else if(h==0)r.push({i,l:t.toLocaleString('en-GB',d.range=='week'?{weekday:'short',day:'numeric'}:{day:'numeric',month:'short'})})}
  if(d.range=='month'){const k=Math.ceil(r.length/8);return r.filter((_,j)=>j%k==0)}
  return r}
function dbgSlotTxt(d,i){const t=d.t0*1000+i*d.step*1000,o=(t,x)=>new Date(t).toLocaleString('en-GB',x),hh={hour:'2-digit',minute:'2-digit'};
  const day=o(t,{weekday:'short',day:'numeric',month:'short'})+', '+o(t,hh);
  return d.step==60?day:day+'–'+o(t+d.step*1000,hh)}
function dbgSt(pct,cnt){if(!cnt&&pct==0)return'OFF';if(!cnt&&pct==100)return'ON';
  return`ON ${pct} %`+(cnt?` · ${cnt} start${cnt>1?'s':''}`:'')}
// channels of the current config that the history has, with their column: values are p[1+2j], p[2+2j]
const dbgCols=d=>dCh().map(c=>({...c,j:d.cols.indexOf(c.src),color:dColor(c.src)})).filter(c=>c.j>=0);
function dbgChart(el,d){
  const P=d.pts,n=P.length,chs=dbgCols(d),vis=chs.filter(c=>!DBG.hide.has(c.src)),A=vis.filter(c=>c.src>=8),D=vis.filter(c=>c.src<8);
  if(!chs.length){evEmpty(el,'Add a channel to see it here');return}
  if(!vis.length){evEmpty(el,'All channels are hidden — click one in the legend');return}
  if(!P.some(p=>p)){evEmpty(el,'No data for this period yet');return}
  const W=960,ml=104,mr=16,mt=12,th=A.length?190:0,lh=18,lg=6,L0=mt+th+(th?20:0),bot=L0+D.length*(lh+lg)-(D.length?lg:0),H=bot+26,iw=W-ml-mr,sw=iw/n;
  const tv=A.map(c=>P.map(p=>p&&p[1+2*c.j]!=null?p[1+2*c.j]/10:null)),all=tv.flat().filter(v=>v!=null);
  const tk=all.length?evTicks(Math.min(...all),Math.max(...all),4):[0,50,100],lo=tk[0],hi=tk[tk.length-1];
  const X=i=>ml+(i+.5)*sw,Y=v=>mt+th-(v-lo)/(hi-lo)*th;
  let s=`<svg viewBox="0 0 ${W} ${H}" role="img" aria-label="Debug channels, ${DBG_TXT[d.range]}">`;
  if(th)for(const v of tk)s+=`<line x1="${ml}" x2="${ml+iw}" y1="${Y(v)}" y2="${Y(v)}" stroke="var(--grid)"/><text x="${ml-8}" y="${Y(v)+4}" text-anchor="end">${v}°</text>`;
  for(const k of dbgTicks(d)){const x=ml+k.i*sw,a=d.step==60?(k.i==0?'start':k.i==n?'end':'middle'):(k.i>n*.93?'end':'start');
    s+=`<line x1="${x}" x2="${x}" y1="${mt}" y2="${bot}" stroke="var(--grid)"/><text x="${a=='start'&&d.step>60?x+4:x}" y="${H-6}" text-anchor="${a}">${k.l}</text>`}
  D.forEach((c,k)=>{const y=L0+k*(lh+lg),idx=1+2*c.j;let i=0;
    s+=`<text x="${ml-8}" y="${y+lh/2+4}" text-anchor="end">${esc(dbgCut(c.name,14))}</text>`;
    while(i<n){if(!P[i]){i++;continue}let j=i;while(j+1<n&&P[j+1])j++;   // lane background where there is data
      s+=`<rect x="${ml+i*sw}" y="${y}" width="${(j-i+1)*sw}" height="${lh}" fill="var(--grid)" opacity=".6"/>`;i=j+1}
    i=0;while(i<n){const v=P[i]?P[i][idx]:0;if(!v){i++;continue}let j=i;while(j+1<n&&P[j+1]&&P[j+1][idx]==v)j++;   // ON share, merged runs
      const h=Math.max(2,lh*v/100);s+=`<rect x="${ml+i*sw}" y="${y+lh-h}" width="${Math.max(1.5,(j-i+1)*sw)}" height="${h}" fill="${c.color}"/>`;i=j+1}});
  A.forEach((c,k)=>{let p='',pen=false;tv[k].forEach((v,i)=>{if(v==null){pen=false;return}p+=(pen?'L':'M')+X(i).toFixed(1)+','+Y(v).toFixed(1);pen=true});
    s+=`<path d="${p}" fill="none" stroke="${c.color}" stroke-width="2" stroke-linejoin="round"/>`});
  const nowI=(d.now-d.t0)/d.step;
  if(nowI>0&&nowI<n)s+=`<line x1="${ml+nowI*sw}" x2="${ml+nowI*sw}" y1="${mt}" y2="${bot}" stroke="var(--text-secondary)" stroke-dasharray="4 4"/>`+
    (nowI>n*.95?`<text x="${ml+nowI*sw-4}" y="${mt+10}" text-anchor="end">now</text>`:`<text x="${ml+nowI*sw+4}" y="${mt+10}">now</text>`);
  s+=`<line class="xh" x1="0" x2="0" y1="${mt}" y2="${bot}" stroke="var(--text-secondary)" visibility="hidden"/>`+
     A.map((c,k)=>`<circle class="dt" data-k="${k}" r="4" fill="${c.color}" stroke="var(--surface-1)" stroke-width="2" visibility="hidden"/>`).join('')+
     `<rect x="${ml}" y="${mt}" width="${iw}" height="${bot-mt}" fill="transparent"/></svg>`;
  el.innerHTML=s;const tip=evEl('div','ev-tip');el.append(tip);
  const svg=el.querySelector('svg'),xh=svg.querySelector('.xh'),dots=[...svg.querySelectorAll('.dt')];
  svg.onpointermove=e=>{const r=svg.getBoundingClientRect(),sx=(e.clientX-r.left)*W/r.width,i=Math.max(0,Math.min(n-1,Math.floor((sx-ml)/sw))),x=X(i),q=P[i];
    xh.setAttribute('x1',x);xh.setAttribute('x2',x);xh.setAttribute('visibility','visible');
    dots.forEach((o,k)=>{const v=tv[k][i];if(v!=null){o.setAttribute('cx',x);o.setAttribute('cy',Y(v));o.setAttribute('visibility','visible')}else o.setAttribute('visibility','hidden')});
    const rows=[evEl('div','h',dbgSlotTxt(d,i))];
    if(!q)rows.push(evTipRow('transparent','No data','—'));
    else{for(const c of A){const a=q[1+2*c.j],m=q[2+2*c.j];
        rows.push(evTipRow(c.color,c.name,a==null?'—':d.step>60?`${(a/10).toFixed(1)} / ${(m/10).toFixed(1)} °C`:(a/10).toFixed(1)+' °C'))}
      for(const c of D)rows.push(evTipRow(c.color,c.name,dbgSt(q[1+2*c.j],q[2+2*c.j]),1));
      if(A.length&&d.step>60)rows.push(evEl('div','h','°C: average / max'))}
    tip.replaceChildren(...rows);evPlaceTip(tip,svg,x,W)};
  svg.onpointerleave=()=>{tip.style.display='none';xh.setAttribute('visibility','hidden');dots.forEach(o=>o.setAttribute('visibility','hidden'))}}
function dbgLegend(d){const chs=d?dbgCols(d):dCh().map(c=>({...c,color:dColor(c.src)}));
  $('dbgLeg').replaceChildren(...chs.map(c=>{const s=evEl('span',DBG.hide.has(c.src)?'off':''),k=evEl('i',c.src<8?'box':'');k.style.background=c.color;
    s.title=DBG.hide.has(c.src)?'Show':'Hide';s.append(k,document.createTextNode(c.name+(c.src<8?' ON':'')));
    s.onclick=()=>{DBG.hide.has(c.src)?DBG.hide.delete(c.src):DBG.hide.add(c.src);localStorage.setItem('dbgHide',JSON.stringify([...DBG.hide]));renderDbg()};return s}))}
function dbgStats(d,c){const P=d.pts,a=1+2*c.j,b=a+1;
  if(c.src<8){let rec=0,on=0,st=0;const hr={};
    P.forEach((p,i)=>{if(!p)return;const s=p[0]*60;rec+=s;on+=p[a]/100*s;st+=p[b];const h=Math.floor((d.t0+i*d.step)/3600);hr[h]=(hr[h]||0)+p[b]});
    return{rec,on,st,mx:Math.max(0,...Object.values(hr))}}
  let lo=null,hi=null,sum=0,w=0;
  for(const p of P){if(!p||p[a]==null)continue;const v=p[a]/10,m=p[b]/10;lo=lo==null?v:Math.min(lo,v);hi=hi==null?m:Math.max(hi,m);sum+=v*p[0];w+=p[0]}
  return{lo,hi,avg:w?sum/w:null}}
function renderDbgStats(d){const chs=dbgCols(d),D=chs.filter(c=>c.src<8),A=chs.filter(c=>c.src>=8),key=c=>`<span class="ev-key" style="background:${c.color}"></span> `;
  $('dbgStSub').textContent=DBG_TXT[d.range];let h='';
  if(D.length){h+='<table><tr><th>Input</th><th>ON</th><th>Run time</th><th>Starts</th><th>Average run</th><th>Max starts / hour</th></tr>';
    for(const c of D){const s=dbgStats(d,c);
      h+=`<tr><td>${key(c)}${esc(c.name)} <span class="reg">${DSRC[c.src]}</span></td><td>${s.rec?Math.round(100*s.on/s.rec)+' %':'—'}</td>`+
        `<td>${s.rec?dbgDur(s.on):'—'}</td><td>${s.rec?s.st:'—'}</td><td>${s.st?dbgDur(s.on/s.st):'—'}</td><td>${s.rec?s.mx:'—'}</td></tr>`}
    h+='</table>'}
  if(A.length){h+=`<table${h?' style="margin-top:10px"':''}><tr><th>Sensor</th><th>Min</th><th>Average</th><th>Max</th></tr>`;
    const f=v=>v==null?'—':v.toFixed(1)+' °C';
    for(const c of A){const s=dbgStats(d,c);h+=`<tr><td>${key(c)}${esc(c.name)} <span class="reg">${DSRC[c.src]}</span></td><td>${f(s.lo)}</td><td>${f(s.avg)}</td><td>${f(s.hi)}</td></tr>`}
    h+='</table>'}
  $('dbgStats').innerHTML=h||'<div class="mut">No channels</div>'}
function renderDbg(){const d=DBG.data;dbgLegend(d);
  if(!d){evEmpty($('dbgChart'),'No data');$('dbgStats').replaceChildren();$('dbgEv').replaceChildren();$('dbgSub').textContent='';return}
  $('dbgSub').textContent=d.step==60?'1-minute values':d.step==600?'10-minute values (bars = share of time ON)':'hourly values (bars = share of time ON)';
  dbgChart($('dbgChart'),d);renderDbgStats(d);renderDbgEv(d)}
function renderDbgEv(d){const ev=(d.ev||[]).filter(e=>!DBG.hide.has(e[1])&&dCh().some(c=>c.src==e[1])),next={},toNow=d.range!='yday';
  $('dbgEvSub').textContent=ev.length?`${ev.length}${(d.ev||[]).length>=200?' newest':''}, ${DBG_TXT[d.range]}`:'';
  let h='<table><tr><th>Time</th><th>Input</th><th>Change</th><th>Lasted</th></tr>';
  if(!ev.length)h+='<tr><td colspan="4" class="mut">No changes in this period</td></tr>';
  for(const e of ev){const nx=next[e[1]],last=nx!=null?dbgSec(nx-e[0]):toNow?'still, '+dbgSec(d.now-e[0]):'—';next[e[1]]=e[0];   // newest first
    h+=`<tr><td>${new Date(e[0]*1000).toLocaleString('en-GB',{weekday:'short',day:'numeric',hour:'2-digit',minute:'2-digit',second:'2-digit'})}</td>`+
      `<td><span class="ev-key" style="background:${dColor(e[1])}"></span> ${esc(dName(e[1]))}</td><td><span class="flag${e[2]?' on':''}">${e[2]?'ON':'OFF'}</span></td><td>${last}</td></tr>`}
  $('dbgEv').innerHTML=h+'</table>'}
$('dbgRange').onclick=e=>{const r=e.target.dataset.r;if(!r)return;DBG.range=r;
  [...$('dbgRange').children].forEach(b=>b.classList.toggle('on',b.dataset.r==r));loadDbg()};
async function dbgClear(){
  if(!confirm('Delete all debug history (inputs, temperatures and changes) on the controller? The channels stay. This cannot be undone.'))return;
  if(done(await call('/api/dbg/clear'),'Debug history cleared'))loadDbg()}
async function dbgDel(src){const c=dCh().find(c=>c.src==src);if(!c)return;
  if(!confirm(`Delete channel "${c.name}" (${DSRC[src]})? Its history stays; add ${DSRC[src]} again to see it.`))return;
  if(done(await call('/api/config',{section:'dbg',op:'del',src}),'Channel deleted')){ddClose();loadDbg()}}
// add / edit dialog; DD.src = channel being edited, -1 = adding
const DD={src:-1};
function ddOpen(src){const c=dCh().find(c=>c.src==src),free=DSRC.map((_,i)=>i).filter(i=>i==src||!dCh().some(c=>c.src==i));
  if(!free.length)return;DD.src=c?src:-1;
  $('ddTitle').textContent=c?`Edit channel — ${DSRC[src]}`:'Add channel';
  $('ddSrc').innerHTML=free.map(i=>`<option value="${i}">${DSRC_TXT[i]}</option>`).join('');$('ddSrc').disabled=!!c;
  $('ddSrc').value=c?src:free[0];$('ddName').value=c?c.name:'';$('ddInv').checked=!!(c&&c.inv);
  const a=c&&c.src>=8?c:{vs:5,rl:+$('ddSrc').value==9?200:10000,r25:10000,beta:3950,ofs:0};
  $('ddVs').value=a.vs;$('ddRl').value=a.rl;$('ddR25').value=a.r25;$('ddBeta').value=a.beta;$('ddOfs').value=a.ofs;
  $('ddDel').style.display=c?'':'none';ddUi();$('dbgDlg').classList.add('on');$('ddName').focus()}
function ddSrcChange(){const s=+$('ddSrc').value,rl=+$('ddRl').value;   // offer the usual resistor for the chosen ADC input
  if(s==9&&rl==10000)$('ddRl').value=200;if(s==8&&rl==200)$('ddRl').value=10000;ddUi()}
function ddUi(){const s=+$('ddSrc').value,an=s>=8;
  document.querySelectorAll('#dbgDlg .ddX').forEach(e=>e.style.display=an?'none':'');
  document.querySelectorAll('#dbgDlg .ddA').forEach(e=>e.style.display=an?'':'none');
  $('ddHeat').style.display=s==9&&+$('ddRl').value<1000?'block':'none';
  $('ddHelp').innerHTML=an?`Wiring: NTC between the 5V terminal and ${DSRC[s]}. The input has a resistor to GND (ADC02 has 200 Ω on the board,
    it is the 4–20 mA input; on ADC01 add your own, e.g. 10 kΩ), so the two make a divider: R<sub>NTC</sub> = R × (supply − V) / V, then °C from Beta.`:
    `${DSRC[s]} is an optocoupler input: ON while the contact is closed, unless inverted.`;
  ddLive()}
function ddLive(){const c=dCh().find(c=>c.src==DD.src);   // live reading with the saved values, while editing an NTC
  $('ddLive').textContent=c&&c.src>=8?(c.err?'Now: sensor '+c.err:`Now: ${c.v.toFixed(3)} V · NTC ${dbgOhm(c.ohm)} → ${c.t.toFixed(1)} °C (saved values)`):''}
function ddClose(){DD.src=-1;$('dbgDlg').classList.remove('on')}
async function ddSave(){const s=+$('ddSrc').value,name=$('ddName').value.trim();
  if(!name){toast('Enter a name');return}
  const q={section:'dbg',op:DD.src>=0?'edit':'add',src:s,name};
  if(s<8)q.inv=+$('ddInv').checked;
  else Object.assign(q,{vs:$('ddVs').value,rl:$('ddRl').value,r25:$('ddR25').value,beta:$('ddBeta').value,ofs:$('ddOfs').value});
  if(done(await call('/api/config',q),DD.src>=0?'Channel saved':'Channel added')){ddClose();loadDbg()}}
setInterval(()=>{if(TAB=='dbg'&&!document.hidden)loadDbgLive()},3000);
setInterval(()=>{if(TAB=='dbg'&&!document.hidden)loadDbg()},60000);
// ---------- basement vent ----------
// /api/bs: st 0 disabled 1 off 2 waiting 3 drying 4 cooling 5 warming 6 blocked 7 manual run; in / out = sensors; cfg = settings
// /api/bs/hist: pts [t, T in, RH in, T out, RH out (x10), fan s, recorded s, state, RH in min, max], only slots with data
const BS={range:'today',data:null,live:null,hum:localStorage.getItem('bsHum')||'rh'};
const BS_TXT={today:'today',yday:'yesterday',week:'last 7 days',month:'last 31 days',year:'last 12 months'};
const BS_CLS={0:'',1:'',2:'',3:'on',4:'on',5:'on',6:'warn',7:'on'};
const BS_IN='var(--series-1)',BS_OUT='var(--series-2)',BS_FAN='var(--series-3)';
const bsAh=(t,rh)=>t==null||rh==null?null:216.7*(rh/100*6.112*Math.exp(17.62*t/(243.12+t)))/(273.15+t);
const bsF=(v,d)=>v==null?'--':v.toFixed(d);
async function loadBs(fill=true){const [l,h]=await Promise.all([get('/api/bs'),get('/api/bs/hist',{range:BS.range})]);
  if(l&&l.cfg){BS.live=l;renderBsLive();if(fill)fillBsCfg()}
  BS.data=h&&h.pts?h:null;$('bsMsg').style.display=BS.data?'none':'block';
  if(!BS.data)$('bsMsg').textContent='History not available: '+(h&&h.err||'error')+'. It is recorded only while the vent is enabled and the controller knows the time (NTP).';
  renderBsCharts();loadBsStore()}
async function loadBsLive(){const l=await get('/api/bs');if(l&&l.cfg){BS.live=l;renderBsLive()}}
async function loadBsStore(){const s=await get('/api/storage');$('bsStore').textContent=s.ok?'Basement history '+kb(stoSum(s,['/bsm','/bsd'])):''}
function bsSenTile(name,s,on,color){const t=evEl('div','t'),ok=s.t!=null&&s.rh!=null;
  t.innerHTML=`<div class="lbl"><span><span class="ev-key" style="background:${color}"></span> ${name}</span><span class="reg">addr ${s.addr}</span></div>`+
    `<div class="big">${ok?s.t.toFixed(1):'--'}<span class="unit">°C</span></div>`+
    (ok?`<div class="mut"><b style="color:var(--ink)">${Math.round(s.rh)} %</b> RH · AH ${s.ah.toFixed(1)} g/m³ · dew point ${bsF(s.dp,1)} °C</div>`
      :`<div class="mut${on?' errtxt':''}">${on?'Sensor: '+esc(s.err||'no value'):'not read while the vent is disabled'}</div>`);
  return t}
function renderBsLive(){const l=BS.live,c=l.cfg,run=l.relay==1;
  const fan=evEl('div','t');
  fan.innerHTML=`<div class="lbl"><span>Fan</span><span class="reg">relay 8</span></div><div class="big${run?' on':''}">${run?'ON':'OFF'}</div>`+
    `<div class="mut">${esc(l.stn)}${l.ago>=0?' · for '+dur(l.ago):''}</div>`;
  const day=evEl('div','t');
  day.innerHTML=`<div class="lbl"><span>Fan today</span></div><div class="big">${dbgDur(l.day*60)}</div>`+
    `<div class="mut">${c.maxDay?'limit '+dbgDur(c.maxDay*60):'no daily limit'}</div>`;
  $('bsCards').replaceChildren(bsSenTile('Basement',l.in,l.on,BS_IN),bsSenTile('Outdoor',l.out,l.on,BS_OUT),fan,day);
  const top=!l.on?'The basement vent is disabled. Switch it on under Goals below.':l.splRelay?'Relay 8 is used by a split AC.':'';
  $('bsMsgTop').style.display=top?'block':'none';$('bsMsgTop').textContent=top;
  $('bsStFlag').className='flag '+(BS_CLS[l.st]||'');$('bsStFlag').textContent=l.stn[0].toUpperCase()+l.stn.slice(1);
  $('bsWhy').textContent=l.st?l.why:'';
  const m=l.run>0?'run':l.mode?'off':'auto';
  [...$('bsMode').children].forEach(b=>{b.classList.toggle('on',b.dataset.m==m);b.disabled=!l.on});
  $('bsRunLbl').textContent=c.runMin;
  $('bsRunTxt').textContent=l.run>0?`by hand, ${dbgDur(l.run)} left`:'';
  $('bsSplWarn').style.display=l.splRelay&&!l.on?'block':'none';
  const sr=(n,s)=>`<tr><td>${n} <span class="reg">${s.addr}</span></td><td>${s.okc}</td><td>${s.errc}</td><td>${s.age>=0?dur(s.age)+' ago':'never'}</td><td class="${s.err?'errtxt':''}">${esc(s.err||'ok')}</td></tr>`;
  $('bsSenTbl').innerHTML=`<table><tr><th>Sensor</th><th>Reads OK</th><th>Errors</th><th>Last value</th><th>State</th></tr>${sr('Basement',l.in)}${sr('Outdoor',l.out)}</table>`}
function fillBsCfg(){const c=BS.live.cfg,v=(id,x)=>$(id).value=x;
  $('bsOn').checked=!!c.on;$('bsDry').checked=!!c.dry;$('bsTempOn').checked=!!c.temp;$('bsHrs').checked=!!c.hrs;
  v('bsRhTgt',c.rhTgt);v('bsRhHyst',c.rhHyst);v('bsDAH',c.dAH);v('bsDHyst',c.dHyst);v('bsTLo',c.tLo);v('bsTHi',c.tHi);v('bsDT',c.dT);
  v('bsTHyst',c.tHyst);v('bsToMin',c.toMin);v('bsHold',c.hold);v('bsMaxDay',c.maxDay);v('bsRunMin',c.runMin);
  v('bsFrom',hm(c.from));v('bsTo',hm(c.to));v('bsAIn',c.aIn);v('bsAOut',c.aOut);v('bsFc',c.fc);v('bsReg',c.reg);bsHrsUi()}
function bsHrsUi(){$('bsFrom').disabled=$('bsTo').disabled=!$('bsHrs').checked}
async function saveBs(){const n=id=>$(id).value,f=id=>$(id).checked?1:0;
  const q={section:'bs',on:f('bsOn'),dry:f('bsDry'),temp:f('bsTempOn'),hrs:f('bsHrs'),rhTgt:n('bsRhTgt'),rhHyst:n('bsRhHyst'),dAH:n('bsDAH'),dHyst:n('bsDHyst'),
    tLo:n('bsTLo'),tHi:n('bsTHi'),dT:n('bsDT'),tHyst:n('bsTHyst'),toMin:n('bsToMin'),hold:n('bsHold'),maxDay:n('bsMaxDay'),runMin:n('bsRunMin'),
    from:toMin(n('bsFrom')),to:toMin(n('bsTo')),aIn:n('bsAIn'),aOut:n('bsAOut'),fc:n('bsFc'),reg:n('bsReg')};
  if(done(await call('/api/config',q),'Basement vent saved'))loadBs()}
$('bsMode').onclick=async e=>{const b=e.target.closest('button');if(!b||b.disabled)return;
  if(done(await call('/api/bs/mode',{m:b.dataset.m}),b.dataset.m=='run'?'Fan on':'Mode: '+b.dataset.m))loadBsLive()};
$('bsRange').onclick=e=>{const r=e.target.dataset.r;if(!r)return;BS.range=r;
  [...$('bsRange').children].forEach(b=>b.classList.toggle('on',b.dataset.r==r));loadBs()};
$('bsHumSel').onclick=e=>{const h=e.target.dataset.h;if(!h)return;BS.hum=h;localStorage.setItem('bsHum',h);renderBsCharts()};
async function bsClear(){
  if(!confirm('Delete all basement history on the controller? The settings stay. This cannot be undone.'))return;
  if(done(await call('/api/bs/clear'),'Basement history cleared'))loadBs()}
// slot grid: index = (t - t0) / step (days for the year, rounded: a day can have 23 or 25 hours)
function bsGrid(d){const n=Math.round((d.t1-d.t0)/d.step),G=Array(n).fill(null);
  for(const p of d.pts){const i=Math.round((p[0]-d.t0)/d.step);if(i>=0&&i<n)G[i]=p}return G}
const bsSlotT=(d,G,i)=>G[i]?G[i][0]:d.t0+i*d.step;
function bsTicks(d,G){const r=[],n=G.length;
  for(let i=0;i<=n;i++){const t=new Date((i<n?bsSlotT(d,G,i):d.t1)*1000),h=t.getHours();
    if(d.range=='year'){if(t.getDate()==1)r.push({i,l:t.toLocaleString('en-GB',{month:'short'})});continue}
    if(t.getMinutes())continue;
    if(d.step==300){if(h%3==0)r.push({i,l:h==0&&i?'24:00':String(h).padStart(2,'0')+':00'})}
    else if(h==0)r.push({i,l:t.toLocaleString('en-GB',d.range=='week'?{weekday:'short',day:'numeric'}:{day:'numeric',month:'short'})})}
  if(d.range=='month'){const k=Math.ceil(r.length/8);return r.filter((_,j)=>j%k==0)}
  return r}
function bsSlotTxt(d,G,i){const t=bsSlotT(d,G,i)*1000,o=(t,x)=>new Date(t).toLocaleString('en-GB',x),hh={hour:'2-digit',minute:'2-digit'};
  if(d.range=='year')return o(t,{weekday:'short',day:'numeric',month:'short',year:'numeric'});
  return o(t,{weekday:'short',day:'numeric',month:'short'})+', '+o(t,hh)+'–'+o(t+d.step*1000,hh)}
// o: series [{name,color,v[],dash}], unit, dec, refs [{v,label}]
// band: shaded columns {k: seconds index, n: recorded seconds index, color, name} (default: the basement fan)
function bsChart(el,d,G,o){const n=G.length,bd=o.band||{k:5,n:6,color:BS_FAN,name:'Fan'};
  const all=o.series.flatMap(s=>s.v).filter(v=>v!=null);
  if(!all.length){evEmpty(el,'No data for this period yet');return}
  for(const r of o.refs||[])all.push(r.v);
  const W=960,H=230,ml=44,mr=16,mt=12,mb=26,iw=W-ml-mr,ih=H-mt-mb,sw=iw/n;
  const tk=evTicks(Math.min(...all),Math.max(...all),4),lo=tk[0],hi=tk[tk.length-1],X=i=>ml+(i+.5)*sw,Y=v=>mt+ih-(v-lo)/(hi-lo)*ih;
  let s=`<svg viewBox="0 0 ${W} ${H}" role="img" aria-label="${o.aria}, ${BS_TXT[d.range]}">`;
  G.forEach((p,i)=>{if(p&&p[bd.k]>0)s+=`<rect x="${ml+i*sw}" y="${mt}" width="${Math.max(1,sw)+.3}" height="${ih}" fill="${bd.color}" opacity="${(.08+.22*Math.min(1,p[bd.k]/p[bd.n])).toFixed(2)}"/>`});
  for(const v of tk)s+=`<line x1="${ml}" x2="${ml+iw}" y1="${Y(v)}" y2="${Y(v)}" stroke="var(--grid)"/><text x="${ml-8}" y="${Y(v)+4}" text-anchor="end">${v}${o.unit}</text>`;
  for(const k of bsTicks(d,G)){const x=ml+k.i*sw,a=d.step==300?(k.i==0?'start':k.i==n?'end':'middle'):(k.i>n*.93?'end':'start');
    s+=`<line x1="${x}" x2="${x}" y1="${mt}" y2="${mt+ih}" stroke="var(--grid)"/><text x="${a=='start'&&d.step>300?x+4:x}" y="${H-6}" text-anchor="${a}">${k.l}</text>`}
  for(const r of o.refs||[])s+=`<line x1="${ml}" x2="${ml+iw}" y1="${Y(r.v)}" y2="${Y(r.v)}" stroke="var(--text-secondary)" stroke-dasharray="5 4"/>`+
    `<text x="${ml+iw-4}" y="${Y(r.v)-5}" text-anchor="end">${r.label}</text>`;
  for(const se of o.series){let p='',pen=false;
    se.v.forEach((v,i)=>{if(v==null){pen=false;return}p+=(pen?'L':'M')+X(i).toFixed(1)+','+Y(v).toFixed(1);pen=true});
    s+=`<path d="${p}" fill="none" stroke="${se.color}" stroke-width="2" stroke-linejoin="round" stroke-linecap="round"${se.dash?' stroke-dasharray="6 4"':''}/>`}
  const nowI=d.range=='year'?-1:(d.now-d.t0)/d.step;
  if(nowI>0&&nowI<n)s+=`<line x1="${ml+nowI*sw}" x2="${ml+nowI*sw}" y1="${mt}" y2="${mt+ih}" stroke="var(--text-secondary)" stroke-dasharray="4 4"/>`;
  s+=`<line class="xh" x1="0" x2="0" y1="${mt}" y2="${mt+ih}" stroke="var(--text-secondary)" visibility="hidden"/>`+
     o.series.map((se,k)=>`<circle class="dt" data-k="${k}" r="4" fill="${se.color}" stroke="var(--surface-1)" stroke-width="2" visibility="hidden"/>`).join('')+
     `<rect x="${ml}" y="${mt}" width="${iw}" height="${ih}" fill="transparent"/></svg>`;
  el.innerHTML=s;const tip=evEl('div','ev-tip');el.append(tip);
  const svg=el.querySelector('svg'),xh=svg.querySelector('.xh'),dots=[...svg.querySelectorAll('.dt')];
  svg.onpointermove=e=>{const r=svg.getBoundingClientRect(),sx=(e.clientX-r.left)*W/r.width,i=Math.max(0,Math.min(n-1,Math.floor((sx-ml)/sw))),x=X(i),q=G[i];
    xh.setAttribute('x1',x);xh.setAttribute('x2',x);xh.setAttribute('visibility','visible');
    dots.forEach((c,k)=>{const v=o.series[k].v[i];if(v!=null){c.setAttribute('cx',x);c.setAttribute('cy',Y(v));c.setAttribute('visibility','visible')}else c.setAttribute('visibility','hidden')});
    const rows=[evEl('div','h',bsSlotTxt(d,G,i))];
    if(!q)rows.push(evTipRow('transparent','No data','—'));
    else{o.series.forEach(se=>{const v=se.v[i];rows.push(evTipRow(se.color,se.name,v==null?'—':v.toFixed(o.dec)+' '+o.unit.trim()))});
      if(o.extra)o.extra(q).forEach(x=>rows.push(x));
      rows.push(evTipRow(bd.color,bd.name,q[bd.k]?dbgDur(q[bd.k])+(q[bd.n]>q[bd.k]?' of '+dbgDur(q[bd.n]):''):'off',1))}
    tip.replaceChildren(...rows);evPlaceTip(tip,svg,x,W)};
  svg.onpointerleave=()=>{tip.style.display='none';xh.setAttribute('visibility','hidden');dots.forEach(c=>c.setAttribute('visibility','hidden'))}}
function renderBsCharts(){const d=BS.data,c=BS.live&&BS.live.cfg;
  [...$('bsHumSel').children].forEach(b=>b.classList.toggle('on',b.dataset.h==BS.hum));
  if(!d){for(const id of ['bsHum','bsTemp'])evEmpty($(id),'No data');$('bsStats').replaceChildren();return}
  const G=bsGrid(d),col=k=>G.map(p=>p&&p[k]!=null?p[k]/10:null),ti=col(1),hi=col(2),to=col(3),ho=col(4);
  const step=d.range=='year'?'daily':d.step==300?'5-minute':d.step==1800?'30-minute':'3-hour';
  $('bsHumSub').textContent=$('bsTempSub').textContent=step+' averages';
  const fanLeg={name:'Fan running',color:BS_FAN,box:1};
  if(BS.hum=='ah'){const ai=G.map((_,i)=>bsAh(ti[i],hi[i])),ao=G.map((_,i)=>bsAh(to[i],ho[i]));
    evLegend('bsHumLeg',[{name:'Basement AH',color:BS_IN},{name:'Outdoor AH',color:BS_OUT},fanLeg]);
    bsChart($('bsHum'),d,G,{aria:'Absolute humidity',unit:' g/m³',dec:1,series:[{name:'Basement',color:BS_IN,v:ai},{name:'Outdoor',color:BS_OUT,v:ao}]})}
  else{evLegend('bsHumLeg',[{name:'Basement RH',color:BS_IN},{name:'Outdoor RH',color:BS_OUT},fanLeg].concat(c&&c.dry?[{name:'Target',color:'var(--text-secondary)',dash:1}]:[]));
    bsChart($('bsHum'),d,G,{aria:'Relative humidity',unit:' %',dec:0,refs:c&&c.dry?[{v:c.rhTgt,label:'target '+c.rhTgt+' %'}]:[],
      series:[{name:'Basement',color:BS_IN,v:hi},{name:'Outdoor',color:BS_OUT,v:ho}],
      extra:q=>d.step>300&&q[8]!=null?[evTipRow('transparent','Basement min / max',`${Math.round(q[8]/10)} / ${Math.round(q[9]/10)} %`)]:[]})}
  evLegend('bsTempLeg',[{name:'Basement',color:BS_IN},{name:'Outdoor',color:BS_OUT},fanLeg].concat(c&&c.temp?[{name:'Range',color:'var(--text-secondary)',dash:1}]:[]));
  bsChart($('bsTemp'),d,G,{aria:'Temperature',unit:'°',dec:1,refs:c&&c.temp?[{v:c.tLo,label:c.tLo+' °C'},{v:c.tHi,label:c.tHi+' °C'}]:[],
    series:[{name:'Basement',color:BS_IN,v:ti},{name:'Outdoor',color:BS_OUT,v:to}]});
  renderBsStats(d)}
function renderBsStats(d){const P=d.pts;$('bsStSub').textContent=BS_TXT[d.range];
  const st=k=>{let lo=null,hi=null,s=0,w=0;for(const p of P){if(p[k]==null)continue;const v=p[k]/10,mn=k==2&&p[8]!=null?p[8]/10:v,mx=k==2&&p[9]!=null?p[9]/10:v;
    lo=lo==null?mn:Math.min(lo,mn);hi=hi==null?mx:Math.max(hi,mx);s+=v*p[6];w+=p[6]}return{lo,hi,avg:w?s/w:null}};
  const row=(n,k,u,dec,color)=>{const x=st(k),f=v=>v==null?'—':v.toFixed(dec)+' '+u;
    return`<tr><td><span class="ev-key" style="background:${color}"></span> ${n}</td><td>${f(x.lo)}</td><td>${f(x.avg)}</td><td>${f(x.hi)}</td></tr>`};
  const run=P.reduce((a,p)=>a+p[5],0),rec=P.reduce((a,p)=>a+p[6],0);
  $('bsStats').innerHTML=`<table><tr><th></th><th>Min</th><th>Average</th><th>Max</th></tr>`+
    row('Basement humidity',2,'%',0,BS_IN)+row('Outdoor humidity',4,'%',0,BS_OUT)+row('Basement temperature',1,'°C',1,BS_IN)+row('Outdoor temperature',3,'°C',1,BS_OUT)+
    `</table><div class="row" style="margin-top:8px">Fan ran <b>${dbgDur(run)}</b> <span class="mut">${rec?Math.round(100*run/rec)+' % of the recorded time':''}</span></div>`}
setInterval(()=>{if(TAB=='bsmt'&&!document.hidden)loadBsLive()},3000);
setInterval(()=>{if(TAB=='bsmt'&&!document.hidden)loadBs(false)},60000);   // keeps the settings being edited

// ---------- heat pump manager (WPM) ----------
// /api/wpm: live values (null = not read), cfg, today, counters, raw registers (r / c = [number, value])
// /api/wpm/hist: pts [t, outdoor, flow, return, return setpoint, hot water, brine out (x10), compressor s, starts, heating s,
//   hot water s, lock / fault s, recorded s, ≈ heat Wh]; days [t, compressor s, starts, max starts / h, outdoor avg, min, max (x10),
//   heating s, hot water s, ≈ heat Wh, ≈ el Wh, recorded s]; ev [start, end (null = still on), 0 lock / 1 fault, code, text]
const HP={i:0,range:'today',data:null,live:null};
const hpName=i=>(S&&S.wpm&&S.wpm[i]&&S.wpm[i].name)||['House HP','Garage HP'][i];
const hpQ=(q={})=>({...q,hp:HP.i});   // every heat pump request names the pump
function hpSelRender(){[...$('hpSel').children].forEach((b,i)=>{const W=S&&S.wpm&&S.wpm[i];
  b.innerHTML=`${W&&W.on?`<span class="dot${!W.ok?' bad':W.flt?' warn':''}" style="display:inline-block;margin-right:6px"></span>`:''}${esc(hpName(i))}`;
  b.classList.toggle('on',i==HP.i)});
  const o=S&&S.wpm&&S.wpm[1-HP.i];$('hpSelNote').textContent=o&&!o.on?`${hpName(1-HP.i)} is not read (switch it on under its Connection)`:''}
function hpPick(i){if(i==HP.i)return;HP.i=i;HP.live=HP.data=null;
  for(const id of HP_CTL_IN){$(id).value='';$(id).dataset.v='';$(id).classList.remove('changed')}
  hpSelRender();loadHp()}
function hpOpen(i){HP.i=i;HP.live=HP.data=null;hpSelRender();show('hp')}
const HP_C={out:'var(--series-1)',flow:'var(--series-2)',ret:'var(--series-3)',dhw:'var(--series-4)',comp:'#1f78c8'};
const HP_MODE=['Summer (heating off)','Auto (winter)','Vacation','Party','2nd heat generator','Cooling'];
const HP_OP=[{name:'Heating',color:'#eb6834'},{name:'Hot water',color:'#2a78d6'},{name:'Lock / fault',color:'#eda100'},{name:'Compressor off',color:'#e6e5e1'}];
const HP_OUT=[['prim','Primary pump M11'],['heat','Heating pump M13'],['dhw','Hot water pump M18'],['hg2','2nd heat generator E10'],['flange','Flange heater E9'],
  ['comp2','Compressor 2'],['circ','Circulation pump M16'],['heat2','Heating pump M15'],['heat3','Heating pump M14'],['pool','Pool pump M19'],
  ['m21o','Mixer M21 opens'],['m21c','Mixer M21 closes'],['m22o','Mixer M22 opens'],['m22c','Mixer M22 closes'],['n9','Room thermostat changeover N9'],
  ['coolPrim','Primary pump cooling M12'],['cool','Cooling pump M17']];
const HP_HRS=[['comp1','Compressor 1'],['comp2','Compressor 2'],['prim','Primary pump M11'],['hg2','2nd heat generator E10'],['heat','Heating pump M13'],
  ['dhw','Hot water pump M18'],['flange','Flange heater E9'],['pool','Pool pump M19']];
const hpF=(v,d=1)=>v==null?'--':v.toFixed(d);
const hpKwh=wh=>wh==null?'—':'≈ '+(wh/1000).toFixed(wh<10000?1:0)+' kWh';
const hpCop=(h,e)=>h==null||!e?'—':'≈ '+(h/e).toFixed(1);
const hpEst=()=>HP.live&&HP.live.cfg.flow>0;
async function loadHp(fill=true){const i=HP.i,[l,h]=await Promise.all([get('/api/wpm',hpQ()),get('/api/wpm/hist',hpQ({range:HP.range}))]);
  if(i!=HP.i)return;   // switched to the other pump meanwhile
  if(l&&l.cfg){HP.live=l;renderHpLive();if(fill)fillHpCfg()}
  HP.data=h&&h.pts?h:null;$('hpMsg').style.display=HP.data?'none':'block';
  if(!HP.data)$('hpMsg').textContent='History not available: '+(h&&h.err||'error')+'. It is recorded only while the WPM answers and the controller knows the time (NTP).';
  renderHpCharts();loadHpStore()}
async function loadHpLive(){const i=HP.i,l=await get('/api/wpm',hpQ());if(i==HP.i&&l&&l.cfg){HP.live=l;renderHpLive()}}
async function loadHpStore(){const s=await get('/api/storage'),p=HP.i?'/2':'/';
  $('hpStore').textContent=s.ok?hpName(HP.i)+' history '+kb(stoSum(s,['m','h','d','e'].map(x=>p+x),'wpm')):''}
function hpTile(name,reg,v,sub,color){const t=evEl('div','t');
  t.innerHTML=`<div class="lbl"><span>${color?`<span class="ev-key" style="background:${color}"></span> `:''}${name}</span><span class="reg">${reg}</span></div>`+
    `<div class="big">${hpF(v)}<span class="unit">°C</span></div><div class="mut">${sub}</div>`;return t}
function renderHpLive(){const l=HP.live,c=l.cfg,t=l.t||{},ok=l.link.ok,o=l.o||{},i=l.i||{},s=l.set||{};
  const top=!l.on?`Reading ${l.name} is off. Switch it on under Connection below.`:
    !ok?`No answer from the WPM (address ${c.addr}): ${l.link.err}. Check the wiring, the LWPM 410 card and the Modem settings on the WPM.`:'';
  $('hpMsgTop').style.display=top?'block':'none';$('hpMsgTop').textContent=top;
  $('hpFault').style.display=l.flt?'block':'none';$('hpFault').textContent=l.flt?`⚠ Fault ${l.flt}: ${l.fltn}`:'';
  const sp=v=>v==null?null:'setpoint '+hpF(v)+' °C';
  $('hpTemps').replaceChildren(hpTile('Outdoor','R27',t.out,'sensor R1',HP_C.out),hpTile('Flow','R31',t.flow,'sensor R9',HP_C.flow),
    hpTile('Return','R29',t.ret,sp(t.retSet)||'sensor R2',HP_C.ret),hpTile('Hot water','R30',t.dhw,sp(t.dhwSet)||'sensor R3',HP_C.dhw),
    hpTile('Water/Brine out','R41',t.src,'heat source outlet R6'));
  $('hpSt').textContent=ok&&l.stn?l.stn[0].toUpperCase()+l.stn.slice(1):'--';
  $('hpSt').className='big'+(o.comp1?' on':'');
  $('hpStSub').textContent=ok&&l.st!=null?`status ${l.st}`+(l.st==10?`, lock reason ${l.lock}`:''):'';
  renderHpCtl(l);
  $('hpMode').textContent=s.mode==null?'--':(HP_MODE[s.mode]||'mode '+s.mode)+(s.mode==2?`, ${s.vac} days`:s.mode==3?`, ${s.party} h`:'');
  $('hpBlock').textContent=i.time1==null?'--':i.time1||i.time2?'active (hot water locked)':'not active';
  $('hpLink').innerHTML=!l.on?'off':ok?flag('answers','on')+` <span class="mut">addr ${c.addr}, ${l.link.ago} s ago</span>`:flag('no answer','err');
  const run=o.comp1==1;
  $('hpComp').className='comp'+(run?' run':'');
  $('hpComp').innerHTML=`${SPL_FAN_SVG}<span>${o.comp1==null?'Compressor --':run?'<b>Compressor running</b>':'Compressor off'}</span>`;
  // the six main outputs always, the rest only while on
  $('hpOuts').innerHTML=HP_OUT.filter((x,k)=>k<5||o[x[0]]==1).map(x=>flag(x[1],o[x[0]]==1?'on':'')).join('');
  $('hpIns').innerHTML=[['evu','Utility lock (EVU)','warn'],['ext','External lock','warn'],['dhwTh','Hot water thermostat','on'],['poolTh','Pool thermostat','on']]
    .filter(x=>x[0]!='poolTh'||i.poolTh==1).map(x=>flag(x[1]+(i[x[0]]==null?' --':''),i[x[0]]==1?x[2]:'')).join('');
  const d=l.today,est=c.flow>0;
  $('hpToday').innerHTML=!d?'<tr><td class="mut">No data yet</td></tr>':
    `<tr><td>Compressor</td><td><b>${dbgDur(d.comp)}</b></td></tr>`+
    `<tr><td>Starts</td><td>${d.starts} <span class="mut">max ${d.maxH} in an hour</span></td></tr>`+
    `<tr><td>Heating / hot water</td><td>${dbgDur(d.heat)} / ${dbgDur(d.dhw)}</td></tr>`+
    (est?`<tr><td>Heat</td><td>${hpKwh(d.kwh*1000)}</td></tr><tr><td>Electricity</td><td>${hpKwh(d.el*1000)}</td></tr><tr><td>COP</td><td>${hpCop(d.kwh,d.el)}</td></tr>`:'');
  $('hpTodayNote').textContent=est?'≈ = estimate, see Estimates below.':'Set the water flow under Estimates to see heat, electricity and COP.';
  const H=l.hours||{},hd=l.hoursD||{},hmo=l.hoursM||{},hv=v=>v==null?'—':v;
  $('hpHours').innerHTML='<tr><th>Run hours</th><th>Total</th><th>Today</th><th>This month</th></tr>'+
    HP_HRS.filter(x=>H[x[0]]!=null&&(H[x[0]]>0||x[0]=='comp1')).map(x=>`<tr><td>${x[1]}</td><td><b style="white-space:nowrap">${H[x[0]]} h</b></td><td>${hv(hd[x[0]])}</td><td>${hv(hmo[x[0]])}</td></tr>`).join('')||
    '<tr><td colspan="4" class="mut">Not read yet (every 5 minutes)</td></tr>';
  const k=l.kwh||{},kz=k.heat==null?'':k.heat||k.dhw||k.pool?`Heat amount from the WPM: heating ${k.heat} kWh, hot water ${k.dhw} kWh`+(k.pool?`, pool ${k.pool} kWh`:''):
    'The WPM reports no heat amounts (no pressure sensors or heat meter), so the estimates below are used.';
  $('hpKwh').textContent=kz;
  $('hpPrice').innerHTML=CFG&&CFG.en?`${CFG.en.ep} UAH/kWh <a href="#" onclick="show('energy');return false">(HRV Energy tab)</a>`:'--';
  const L=l.link;
  $('hpLinkTbl').innerHTML=`<table><tr><th>Reads OK</th><th>Errors</th><th>Last answer</th><th>Last error</th></tr>`+
    `<tr><td>${L.okc}</td><td>${L.errc}</td><td>${L.ago>=0?dur(L.ago)+' ago':'never'}</td><td class="${L.errAgo>=0&&!ok?'errtxt':''}">${L.errAgo>=0?esc(L.err)+', '+dur(L.errAgo)+' ago':'none'}</td></tr></table>`;
  $('hpRawSub').textContent=l.r.length?`${l.r.length} registers, ${l.c.length} coils`+(l.abs.length+l.absC.length?`, ${l.abs.length+l.absC.length} not available`:''):'none yet';
  const s16=v=>v>32767?v-65536:v;
  $('hpRaw').innerHTML=(l.r.length?'<table><tr><th>Register</th><th>Raw</th><th>Signed</th><th>÷10</th></tr>'+
      l.r.map(x=>`<tr><td>R${x[0]}</td><td>${x[1]}</td><td>${s16(x[1])}</td><td>${(s16(x[1])/10).toFixed(1)}</td></tr>`).join('')+'</table>':'')+
    (l.c.length?`<div class="mut" style="margin-top:8px">Coils ON: ${l.c.filter(x=>x[1]).map(x=>x[0]).join(', ')||'none'}</div>`:'')+
    (l.abs.length||l.absC.length?`<div class="mut" style="margin-top:4px">Not available (skipped): ${l.abs.map(x=>'R'+x).concat(l.absC.map(x=>'coil '+x)).join(', ')}</div>`:'')}
function fillHpCfg(){const c=HP.live.cfg,v=(id,x)=>$(id).value=x;
  $('hpOn').checked=!!c.on;v('hpName',c.name);v('hpAddr',c.addr);v('hpFc',c.fc);v('hpOfs',c.ofs);v('hpTs',c.ts);v('hpDs',c.ds);v('hpBlk',c.blk);v('hpPoll',c.poll);v('hpFlow',c.flow);v('hpKw',c.kw);
  fillHpCtl()}
// control inputs: filled from the WPM's values (data-v = value read), highlighted while changed
const HP_CTL_IN=['hpDhwT','hpDhwH','hpShift','hpEnd','hpFix','hpHyst'];
function fillHpCtl(){const k=HP.live.ctl||{};
  for(const id of HP_CTL_IN){const e=$(id),x=k[e.dataset.k];e.value=x==null?'':x;e.dataset.v=e.value;e.classList.remove('changed')}
  if(k.vac)$('hpVac').value=k.vac;else if(!$('hpVac').value)$('hpVac').value=14;
  if(k.party)$('hpParty').value=k.party;else if(!$('hpParty').value)$('hpParty').value=4}
for(const id of HP_CTL_IN)$(id).addEventListener('input',e=>e.target.classList.toggle('changed',e.target.value!==e.target.dataset.v));
function renderHpCtl(l){const k=l.ctl||{},wr=!!k.wr;
  if(wr&&HP_CTL_IN.every(id=>!$(id).dataset.v&&!$(id).classList.contains('changed')))fillHpCtl();   // first values after the link came up
  $('hpCtlOff').style.display=l.on&&!wr?'block':'none';
  $('hpCtl').querySelectorAll('button,input').forEach(e=>e.disabled=!wr);
  [...$('hpModeSeg').children].forEach(b=>b.classList.toggle('on',k.mode!=null&&+b.dataset.m==k.mode));
  const st=k.dhwStop;
  $('hpDhwSt').className='flag'+(st==1?' warn':st==0?' on':'');
  $('hpDhwSt').textContent=st==null?'--':st?'Stopped (blocked all day)':'Running normally';
  $('hpDhwBtn').textContent=st?'Resume hot water':'Stop hot water'}
$('hpModeSeg').onclick=async e=>{const b=e.target.closest('button');if(!b||b.disabled)return;const m=+b.dataset.m,q={mode:m};
  if(m==2)q.vac=$('hpVac').value;if(m==3)q.party=$('hpParty').value;
  const txt=HP_MODE[m]+(m==2?` for ${q.vac} days`:m==3?` for ${q.party} h`:'');
  if(!confirm(`Set ${hpName(HP.i)} to ${txt}?`))return;
  if(done(await call('/api/wpm/set',hpQ(q)),hpName(HP.i)+' mode: '+txt))loadHpLive()};
async function hpDhw(){const stop=!(HP.live.ctl&&HP.live.ctl.dhwStop);
  if(!confirm(hpName(HP.i)+': '+(stop?'stop hot water? The WPM gets a hot water block over the whole day until you resume.':'resume hot water? The saved block times are written back.')))return;
  if(done(await call('/api/wpm/dhw',hpQ({stop:stop?1:0})),stop?'Hot water stopped':'Hot water resumed'))loadHpLive()}
function hpShift(d){const e=$('hpShift');e.value=Math.max(-19,Math.min(19,(+e.value||0)+d));e.classList.toggle('changed',e.value!==e.dataset.v)}
async function hpSetApply(card){const q={},ch=[];
  $(card).querySelectorAll('input[data-k]').forEach(e=>{if(e.value!==e.dataset.v){q[e.dataset.k]=e.value;ch.push(e)}});
  if(!ch.length){toast('Nothing changed');return}
  const j=await call('/api/wpm/set',hpQ(q));
  if(done(j,'Written to '+hpName(HP.i))){await loadHpLive();fillHpCtl()}
  else if(j.res)for(const r of j.res)if(r.ok){const e=ch.find(x=>x.dataset.k==r.k);if(e){e.dataset.v=e.value;e.classList.remove('changed')}}}
async function saveHp(){const n=id=>$(id).value;
  const q={section:'wpm',hp:HP.i,on:$('hpOn').checked?1:0,name:n('hpName').trim(),addr:n('hpAddr'),fc:n('hpFc'),ofs:n('hpOfs'),ts:n('hpTs'),ds:n('hpDs'),blk:n('hpBlk'),poll:n('hpPoll'),flow:n('hpFlow'),kw:n('hpKw')};
  if(done(await call('/api/config',q),q.name+' settings saved')){await poll1();loadHp()}}
$('hpSel').onclick=e=>{const b=e.target.closest('button');if(b)hpPick(+b.dataset.i)};
$('hpRange').onclick=e=>{const r=e.target.dataset.r;if(!r)return;HP.range=r;
  [...$('hpRange').children].forEach(b=>b.classList.toggle('on',b.dataset.r==r));loadHp(false)};
async function hpClear(){
  if(!confirm(`Delete all ${hpName(HP.i)} history on the controller? The settings and the other heat pump's history stay. This cannot be undone.`))return;
  if(done(await call('/api/wpm/clear',hpQ()),hpName(HP.i)+' history cleared'))loadHp(false)}
// operation strip: one column per slot, split by heating / hot water / lock / off seconds; starts as ticks on top
function hpOpChart(el,d,G){const n=G.length;
  if(!G.some(p=>p)){evEmpty(el,'No data for this period yet');return}
  const W=960,H=110,ml=44,mr=16,mt=16,mb=26,iw=W-ml-mr,ih=H-mt-mb,sw=iw/n,maxS=Math.max(1,...G.map(p=>p?p[8]:0));
  let s=`<svg viewBox="0 0 ${W} ${H}" role="img" aria-label="Heat pump operation, ${BS_TXT[d.range]}">`;
  G.forEach((p,i)=>{if(!p)return;const rec=p[12],parts=[p[9],p[10],p[11],Math.max(0,rec-p[9]-p[10]-p[11])];let y=mt;
    parts.forEach((v,k)=>{if(v<=0)return;const h=ih*v/rec;s+=`<rect x="${ml+i*sw}" y="${y.toFixed(1)}" width="${Math.max(1,sw)+.3}" height="${h.toFixed(1)}" fill="${HP_OP[k].color}"/>`;y+=h});
    if(p[8])s+=`<rect x="${ml+i*sw+sw*.2}" y="${mt-3-8*p[8]/maxS}" width="${Math.max(1,sw*.6)}" height="${8*p[8]/maxS}" fill="var(--text-secondary)"/>`});
  for(const k of bsTicks(d,G)){const x=ml+k.i*sw,a=d.step==300?(k.i==0?'start':k.i==n?'end':'middle'):(k.i>n*.93?'end':'start');
    s+=`<line x1="${x}" x2="${x}" y1="${mt}" y2="${mt+ih}" stroke="var(--surface-1)"/><text x="${a=='start'&&d.step>300?x+4:x}" y="${H-6}" text-anchor="${a}">${k.l}</text>`}
  s+=`<text x="${ml-8}" y="${mt+ih/2+4}" text-anchor="end">state</text>`;
  const nowI=(d.now-d.t0)/d.step;
  if(nowI>0&&nowI<n)s+=`<line x1="${ml+nowI*sw}" x2="${ml+nowI*sw}" y1="${mt}" y2="${mt+ih}" stroke="var(--text-secondary)" stroke-dasharray="4 4"/>`;
  s+=`<rect x="${ml}" y="${mt}" width="${iw}" height="${ih}" fill="transparent"/></svg>`;
  el.innerHTML=s;const tip=evEl('div','ev-tip');el.append(tip);const svg=el.querySelector('svg');
  svg.onpointermove=e=>{const r=svg.getBoundingClientRect(),sx=(e.clientX-r.left)*W/r.width,i=Math.max(0,Math.min(n-1,Math.floor((sx-ml)/sw))),q=G[i];
    const rows=[evEl('div','h',bsSlotTxt(d,G,i))];
    if(!q)rows.push(evTipRow('transparent','No data','—'));
    else{[q[9],q[10],q[11]].forEach((v,k)=>{if(v)rows.push(evTipRow(HP_OP[k].color,HP_OP[k].name,dbgDur(v),1))});
      rows.push(evTipRow('transparent','Compressor starts',String(q[8])));
      if(q[13]!=null)rows.push(evTipRow('transparent','Heat',hpKwh(q[13])))}
    tip.replaceChildren(...rows);evPlaceTip(tip,svg,ml+(i+.5)*sw,W)};
  svg.onpointerleave=()=>{tip.style.display='none'}}
function renderHpCharts(){const d=HP.data;
  if(!d){for(const id of ['hpTemp','hpOp'])evEmpty($(id),'No data');$('hpStats').replaceChildren();$('hpEvents').replaceChildren();return}
  const G=bsGrid(d),col=k=>G.map(p=>p&&p[k]!=null?p[k]/10:null);
  const step=d.step==300?'5-minute':d.step==1800?'30-minute':'3-hour';
  $('hpTempSub').textContent=step+' averages';$('hpOpSub').textContent='per '+step.replace('-',' ').replace('minute','min').replace('hour','h')+' slot';
  const comp={k:7,n:12,color:HP_C.comp,name:'Compressor'};
  evLegend('hpTempLeg',[{name:'Outdoor',color:HP_C.out},{name:'Flow',color:HP_C.flow},{name:'Return',color:HP_C.ret},{name:'Return setpoint',color:HP_C.ret,dash:1},
    {name:'Hot water',color:HP_C.dhw},{name:'Compressor running',color:HP_C.comp,box:1}]);
  bsChart($('hpTemp'),d,G,{aria:'Heat pump temperatures',unit:'°',dec:1,band:comp,
    series:[{name:'Outdoor',color:HP_C.out,v:col(1)},{name:'Flow',color:HP_C.flow,v:col(2)},{name:'Return',color:HP_C.ret,v:col(3)},
      {name:'Return setpoint',color:HP_C.ret,v:col(4),dash:1},{name:'Hot water',color:HP_C.dhw,v:col(5)}],
    extra:q=>[evTipRow('transparent','Water/Brine out',q[6]==null?'—':(q[6]/10).toFixed(1)+' °'),evTipRow('transparent','Starts',String(q[8]))]});
  evLegend('hpOpLeg',HP_OP.map(x=>({name:x.name,color:x.color,box:1})).concat([{name:'Starts (ticks on top)',color:'var(--text-secondary)',box:1}]));
  hpOpChart($('hpOp'),d,G);
  renderHpStats(d);renderHpEvents(d)}
function renderHpStats(d){const est=hpEst(),ep=CFG&&CFG.en?+CFG.en.ep:0,D=d.days.slice().reverse();
  $('hpStatSub').textContent=BS_TXT[d.range];
  if(!D.length){$('hpStats').innerHTML='<div class="mut">No data</div>';$('hpEstNote').textContent='';return}
  const day=t=>new Date(t*1000).toLocaleDateString('en-GB',{weekday:'short',day:'numeric',month:'short'}),o=v=>v==null?'—':(v/10).toFixed(1);
  const row=(n,x,bold)=>{const td=bold?'th':'td';return`<tr><${td}>${n}</${td}><td>${dbgDur(x[1])}</td><td>${x[2]}</td><td>${x[3]}</td>`+
    `<td>${o(x[4])} <span class="mut">${o(x[5])} … ${o(x[6])}</span></td><td>${dbgDur(x[7])}</td><td>${dbgDur(x[8])}</td>`+
    (est?`<td>${hpKwh(x[9])}</td><td>${hpKwh(x[10])}</td><td>${hpCop(x[9],x[10])}</td><td>${x[10]&&ep?'≈ '+(x[10]/1000*ep).toFixed(0)+' UAH':'—'}</td>`:'')+'</tr>'};
  let h='<table><tr><th>Day</th><th>Compressor</th><th>Starts</th><th>Max / h</th><th>Outdoor avg (min … max)</th><th>Heating</th><th>Hot water</th>'+
    (est?'<th>Heat</th><th>Electricity</th><th>COP</th><th>Cost</th>':'')+'</tr>';
  for(const x of D)h+=row(day(x[0]),x);
  if(D.length>1){const sum=k=>D.reduce((a,x)=>a+(x[k]||0),0),rec=sum(11),
      avg=D.reduce((a,x)=>a+x[4]*x[11],0)/rec,T=[0,sum(1),sum(2),Math.max(...D.map(x=>x[3])),Math.round(avg),Math.min(...D.map(x=>x[5])),Math.max(...D.map(x=>x[6])),
      sum(7),sum(8),est?sum(9):null,sum(10),rec];
    h+=row('Total',T,1)}
  $('hpStats').innerHTML=h+'</table>';
  $('hpEstNote').textContent=est?`≈ estimates with ${HP.live.cfg.flow} m³/h water flow and ${HP.live.cfg.kw} kW compressor power. Max / h = most compressor starts within one clock hour.`:
    'Max / h = most compressor starts within one clock hour. Set the water flow under Estimates to see heat, electricity and COP.'}
function renderHpEvents(d){const E=d.ev||[];$('hpEvSub').textContent=BS_TXT[d.range];
  const tm=t=>new Date(t*1000).toLocaleString('en-GB',{weekday:'short',day:'numeric',month:'short',hour:'2-digit',minute:'2-digit'});
  $('hpEvents').innerHTML=!E.length?'<div class="mut">None in this period</div>':
    '<table><tr><th>From</th><th>To</th><th>Duration</th><th></th><th>Reason</th></tr>'+E.map(e=>`<tr><td>${tm(e[0])}</td><td>${e[1]?tm(e[1]):'<b>still on</b>'}</td>`+
      `<td>${dbgDur((e[1]||d.now)-e[0])}</td><td>${flag(e[2]?'fault '+e[3]:'lock '+e[3],e[2]?'err':'warn')}</td><td>${esc(e[4])}</td></tr>`).join('')+'</table>'}
setInterval(()=>{if(TAB=='hp'&&!document.hidden)loadHpLive()},5000);
setInterval(()=>{if(TAB=='hp'&&!document.hidden)loadHp(false)},60000);   // keeps the settings being edited

// ---------- telegram ----------
const TGMAX=10;
let TGCH=[],TGREJ=null;   // allowed chats being edited: [id, name], up to TGMAX; last rejected chat
function fillTg(t){if(!t)return;
  $('tgOn').checked=!!t.on;$('tgTok').value='';$('tgTok').placeholder=t.tok?t.tok+' (saved)':'123456789:AA…';$('tgPoll').value=t.poll;
  TGCH=t.chats.map(c=>c.slice());renderTgChats();
  const e=t.ev,ck=(id,v)=>$(id).checked=!!v;
  ck('tgEvLink',e.link);ck('tgEvBoot',e.boot);ck('tgEvSens',e.sens);ck('tgEvWall',e.wall);ck('tgEvFrost',e.frost);ck('tgEvHot',e.hot);
  ck('tgEvByp',e.byp);ck('tgEvSpl',e.spl);ck('tgEvFilt',e.filt);ck('tgEvHealth',e.health);$('tgFiltH').value=e.filtH;$('tgSensMin').value=e.sensMin;$('tgFrostT').value=e.frostT;$('tgHotT').value=e.hotT;$('tgRate').value=e.rate;
  ck('tgEvBsRh',e.bsRh);ck('tgEvBsCold',e.bsCold);ck('tgEvBsLim',e.bsLim);ck('tgEvBsSen',e.bsSen);$('tgBsRhMax').value=e.bsRhMax;$('tgBsRhH').value=e.bsRhH;$('tgBsColdT').value=e.bsColdT;
  ck('tgEvHpFlt',e.hpFlt);ck('tgEvHpPres',e.hpPres);ck('tgEvHpLock',e.hpLock);ck('tgEvHpEvu',e.hpEvu);ck('tgEvHpCyc',e.hpCyc);ck('tgEvHpLink',e.hpLink);$('tgHpCycN').value=e.hpCycN;
  ck('tgRepOn',t.rep.on);$('tgRepAt').value=hm(t.rep.at)}
// Rows: the listed chats plus one empty row for typing an ID by hand (while there is room)
function readTgChats(){const r=[];for(let i=0;$('tgId'+i);i++){const id=$('tgId'+i).value.trim(),nm=$('tgNm'+i).value.trim();
  if(i<TGCH.length||id||nm)r.push([id,nm,+$('tgAl'+i).checked,+$('tgRp'+i).checked])}TGCH=r}
function renderTgChats(){const rows=TGCH.length<TGMAX?TGCH.concat([['','',1,1]]):TGCH;
  let h=`<tr><th>Chat ID</th><th>Name</th><th>Alerts</th><th>Report</th><th class="mut" style="font-weight:normal">${TGCH.length} / ${TGMAX}</th></tr>`;
  rows.forEach((c,i)=>h+=`<tr><td><input type="text" id="tgId${i}" value="${esc(c[0])}" style="width:100px" inputmode="numeric"${i<TGCH.length?'':' placeholder="add by ID"'}></td>`+
    `<td><input type="text" id="tgNm${i}" value="${esc(c[1])}" style="width:80px" maxlength="23"></td>`+
    `<td style="text-align:center"><input type="checkbox" id="tgAl${i}"${c[2]?' checked':''}></td>`+
    `<td style="text-align:center"><input type="checkbox" id="tgRp${i}"${c[3]?' checked':''}></td>`+
    `<td>${i<TGCH.length?`<button class="btn" title="Remove" onclick="tgClear(${i})">×</button>`:''}</td></tr>`);
  $('tgChats').innerHTML=h}
function tgClear(i){readTgChats();TGCH.splice(i,1);renderTgChats()}
function tgAdd(){if(!TGREJ)return;const id=TGREJ.id,name=TGREJ.name;readTgChats();TGCH=TGCH.filter(c=>c[0]||c[1]);
  if(TGCH.some(c=>c[0]==id)){toast('Already in the list');return}
  if(TGCH.length>=TGMAX){toast(`All ${TGMAX} places are used — remove one first`);return}
  TGCH.push([id,name,1,1]);renderTgChats();toast('Added — press Save')}
async function loadTg(){const s=await get('/api/tg');if(!s||s.st==null)return;
  const f=$('tgFlag'),ago=a=>a<0?'never':a<=1?'just now':dur(a)+' ago';
  f.className='flag'+(s.st==2?' on':s.st==3?' err':s.st==1?' warn':'');
  f.textContent=['disabled','not set up','working','error'][s.st];
  $('tgOk').textContent=ago(s.ok);
  $('tgErr').textContent=s.errAgo<0?'none':`${s.err}, ${dur(s.errAgo)} ago`;
  $('tgUpd').textContent=ago(s.upd);
  $('tgSent').textContent=`${s.sent} / ${s.q}`;
  $('tgHeap').textContent=Math.round(s.heap/1024)+' KB';
  $('tgTestBtn').disabled=s.st<2;
  $('tgFiltUsed').textContent=`Running since the last filter change: ${Math.floor(s.filt.h)} h`+(s.filt.at?` (changed ${new Date(s.filt.at*1000).toLocaleDateString()})`:'');
  const r=$('tgRej');r.style.display=s.rej?'block':'none';
  if(s.rej)r.innerHTML=`Rejected a message from <b>${esc(s.rej.name)}</b> (chat ID ${esc(s.rej.id)}), ${dur(s.rej.ago)} ago. `+
    `<button class="btn" onclick="tgAdd()">Add</button>`;TGREJ=s.rej}
async function saveTg(){readTgChats();
  const q={section:'tg',on:$('tgOn').checked?1:0,tok:$('tgTok').value.trim(),poll:$('tgPoll').value,
    link:+$('tgEvLink').checked,boot:+$('tgEvBoot').checked,sens:+$('tgEvSens').checked,sensMin:$('tgSensMin').value,wall:+$('tgEvWall').checked,
    frost:+$('tgEvFrost').checked,frostT:$('tgFrostT').value,hot:+$('tgEvHot').checked,hotT:$('tgHotT').value,
    byp:+$('tgEvByp').checked,spl:+$('tgEvSpl').checked,filt:+$('tgEvFilt').checked,filtH:$('tgFiltH').value,health:+$('tgEvHealth').checked,rate:$('tgRate').value,
    bsRh:+$('tgEvBsRh').checked,bsRhMax:$('tgBsRhMax').value,bsRhH:$('tgBsRhH').value,bsCold:+$('tgEvBsCold').checked,bsColdT:$('tgBsColdT').value,
    bsLim:+$('tgEvBsLim').checked,bsSen:+$('tgEvBsSen').checked,
    hpFlt:+$('tgEvHpFlt').checked,hpPres:+$('tgEvHpPres').checked,hpLock:+$('tgEvHpLock').checked,hpEvu:+$('tgEvHpEvu').checked,
    hpCyc:+$('tgEvHpCyc').checked,hpCycN:$('tgHpCycN').value,hpLink:+$('tgEvHpLink').checked,rep:+$('tgRepOn').checked,at:toMin($('tgRepAt').value)};
  TGCH.forEach((c,i)=>{q['id'+i]=c[0];q['nm'+i]=c[1];q['al'+i]=c[2]?1:0;q['rp'+i]=c[3]?1:0});
  if(done(await call('/api/config',q),'Telegram saved')){await loadConfig();loadTg()}}
async function tgFiltReset(){if(!confirm('Start counting filter hours from zero?'))return;
  if(done(await call('/api/filter/reset'),'Filter hours reset'))loadTg()}
async function tgTest(){if(done(await call('/api/tg/test'),'Test message sent'))loadTg()}
setInterval(()=>{if(TAB=='tg'&&!document.hidden)loadTg()},5000);

loadConfig().then(()=>{poll();if(location.hash)show(location.hash.slice(1))});
</script>
</body></html>
)HTMLPAGE";
