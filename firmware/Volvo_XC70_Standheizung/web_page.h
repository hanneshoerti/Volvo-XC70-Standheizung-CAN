#pragma once
// Weboberflaeche (eine Seite, fragt alle 2 s /api/status ab)
static const char INDEX_HTML[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="de"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>XC70 Standheizung</title>
<style>
body{font-family:system-ui,sans-serif;margin:0;background:#111;color:#eee}
main{max-width:560px;margin:auto;padding:12px}
h1{font-size:1.2em;margin:4px 0 12px}h2{font-size:1em;margin:0 0 8px;color:#9cf}
.card{background:#1d1d1d;border-radius:10px;padding:12px;margin-bottom:12px}
.big{font-size:1.6em;font-weight:600}.on{color:#f93}.off{color:#8a8}.unk{color:#aaa}
button{font-size:1em;padding:12px 16px;border:0;border-radius:8px;margin:4px 4px 0 0;color:#fff;background:#444}
.start{background:#c50}.stop{background:#357}
table{width:100%;border-collapse:collapse}td{padding:3px 0;vertical-align:top}td:first-child{color:#aaa;width:45%}
label{display:block;margin:8px 0 2px;color:#aaa}input[type=text],input[type=password],input[type=number]{width:100%;box-sizing:border-box;padding:8px;background:#222;color:#eee;border:1px solid #444;border-radius:6px}
#log{font-family:monospace;font-size:.85em;max-height:260px;overflow:auto;white-space:pre-wrap}
small{color:#888}.warn{color:#f66}
</style></head><body><main>
<h1>XC70 Standheizung <small id="fw"></small></h1>
<div class="card">
 <div>Heizung: <span id="heat" class="big unk">?</span></div>
 <div><small id="heatInfo"></small></div>
 <div style="margin-top:8px"><button class="start" onclick="heater(1)">Start</button><button class="stop" onclick="heater(0)">Stopp</button></div>
 <div id="msg" class="warn"></div>
</div>
<div class="card"><h2>Status</h2><table>
<tr><td>Letzter Befehl</td><td id="res">-</td></tr>
<tr><td>Laufzeitgrenze</td><td id="lim">-</td></tr>
<tr><td>Batterie</td><td id="vbat">-</td></tr>
<tr><td>CAN-Bus</td><td id="bus">-</td></tr>
<tr><td>WLAN noch</td><td id="wifi">-</td></tr>
<tr><td>Laufzeit ESP</td><td id="up">-</td></tr>
<tr><td>Schlaf</td><td id="sleep">-</td></tr>
<tr><td>Letzter Neustart</td><td id="rst">-</td></tr>
</table>
<button onclick="post('/api/wifi')">WLAN 30 min an lassen</button>
<button onclick="post('/api/blink')">Test: Blinker</button>
</div>
<div class="card"><h2>Ereignisse</h2><div id="log"></div></div>
<div class="card"><h2>Einstellungen</h2>
<form id="set" onsubmit="return saveSet()">
<label><input type="checkbox" name="lamp"> 2x Lampentaste am Schluessel schaltet die Heizung</label>
<label>Laufzeitbegrenzung fuer eigene Starts (min, 0 = aus)</label><input type="number" name="maxRun" min="0" max="180">
<label>WLAN bei Busaktivitaet, Nachlauf (min, 0 = nur nach Einstecken / Knopf)</label><input type="number" name="wifiBus" min="0" max="120">
<label><input type="checkbox" name="vbatEn"> Spannungsmessung ist verdrahtet (GPIO36)</label>
<label>Mindestspannung fuer Start (V)</label><input type="number" step="0.1" name="vStart">
<label>Abschalten unter (V, 60 s lang)</label><input type="number" step="0.1" name="vRun">
<label>Kalibrieren: jetzt gemessene Spannung (V, leer = unveraendert)</label><input type="number" step="0.01" name="vRef">
<label>WLAN-Name (Access Point)</label><input type="text" name="apSsid">
<label>WLAN-Passwort (min. 8 Zeichen, leer = unveraendert)</label><input type="password" name="apPass">
<label>Optional: Heim-WLAN / Hotspot</label><input type="text" name="staSsid">
<label>Passwort Heim-WLAN (leer = unveraendert)</label><input type="password" name="staPass">
<button type="submit">Speichern</button> <span id="setMsg"></span>
</form></div>
<div class="card"><h2>Firmware-Update</h2>
<input type="file" id="fwfile" accept=".bin"> <button onclick="upload()">Hochladen</button>
<div id="upMsg"></div>
<button onclick="if(confirm('Neu starten?'))post('/api/reboot')">Neustart</button>
</div>
</main><script>
const $=id=>document.getElementById(id);
const fmt=s=>s<0?'-':s<120?s+' s':s<7200?Math.round(s/60)+' min':(s/3600).toFixed(1)+' h';
function post(u,body){return fetch(u,{method:'POST',body:body}).then(r=>r.json()).then(j=>{$('msg').textContent=j.msg||'';return j}).catch(e=>{$('msg').textContent='Keine Verbindung'})}
function heater(on){post('/api/heater?on='+on)}
function load(){fetch('/api/status').then(r=>r.json()).then(s=>{
 $('fw').textContent='v'+s.fw;
 const h=$('heat');h.textContent=s.heat;h.className='big '+(s.heatCls);
 $('heatInfo').textContent=(s.st470>=0?'470 Byte 7 = '+s.st470.toString(16).toUpperCase().padStart(2,'0')+', vor '+fmt(s.st470Age):'Noch kein Status vom Auto')+' · Schalter denkt: '+(s.guess?'laeuft':'aus')+' ('+s.why+')';
 $('res').textContent=s.result+(s.cmdAgo>=0?' · vor '+fmt(s.cmdAgo):'');
 $('lim').textContent=s.limLeft>=0?'stoppt in '+fmt(s.limLeft):(s.maxRun?s.maxRun+' min (nicht aktiv)':'aus');
 $('vbat').innerHTML=s.vbat==null?'nicht gemessen':s.vbat.toFixed(2)+' V'+(s.vbatLow?' <span class=warn>zu niedrig fuer Start</span>':'');
 $('bus').textContent=(s.bus?'wach':'schlaeft')+(s.canOk?'':' · CAN-Fehler!')+' · RX '+s.rx+' · TX '+s.tx+(s.txFail?' ('+s.txFail+' fehlgeschl.)':'');
 $('wifi').textContent=fmt(s.wifiLeft)+(s.sta?' · Heim-WLAN '+s.sta:'');
 $('up').textContent=fmt(s.up);
 $('sleep').textContent=s.sleeps+'x geschlafen, '+s.sleepPct+' % der Zeit';
 $('rst').textContent=s.reset;
 $('log').textContent=s.log.map(e=>'vor '+fmt(e.a).padEnd(7)+' '+e.m).join('\n');
}).catch(()=>{})}
function loadSet(){fetch('/api/settings').then(r=>r.json()).then(s=>{const f=$('set');
 for(const k in s){const e=f.elements[k];if(!e)continue;if(e.type=='checkbox')e.checked=s[k];else e.value=s[k]}})}
function saveSet(){const f=$('set'),fd=new FormData();
 for(const e of f.elements){if(!e.name)continue;if(e.type=='checkbox')fd.append(e.name,e.checked?1:0);else fd.append(e.name,e.value)}
 post('/api/settings',fd).then(j=>{$('setMsg').textContent=j&&j.ok?'gespeichert'+(j.reboot?' - WLAN-Aenderung gilt nach Neustart':''):'Fehler';loadSet()});return false}
function upload(){const f=$('fwfile').files[0];if(!f)return;const x=new XMLHttpRequest(),fd=new FormData();fd.append('fw',f);
 x.upload.onprogress=e=>{$('upMsg').textContent='Upload '+Math.round(e.loaded*100/e.total)+' %'};
 x.onload=()=>{$('upMsg').textContent=x.responseText+' - Seite in 15 s neu laden'};x.onerror=()=>{$('upMsg').textContent='Upload fehlgeschlagen'};
 x.open('POST','/update');x.send(fd)}
load();loadSet();setInterval(load,2000);
</script></body></html>)HTML";
