// ---------------------------------------------------------------------------
// web_page.h - Pagina unica del portal (en flash, PROGMEM).
//
// Sin recursos externos: la red del equipo no tiene salida a Internet.
// Todo el texto va en castellano y la maqueta es responsive (movil primero).
// ---------------------------------------------------------------------------
#pragma once

static const char FLOOD_INDEX_HTML[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="theme-color" content="#0b3b4d">
<title>Detector de inundación</title>
<style>
:root{--bg:#0d1b21;--card:#152a33;--ink:#eaf4f6;--dim:#8fa9b3;--line:#22424e;
--ok:#2fbf71;--warn:#f0a92b;--bad:#e05252;--accent:#37b6d3}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.45 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,Helvetica,Arial,sans-serif}
header{padding:18px 16px 10px;background:linear-gradient(160deg,#0b3b4d,#12303c)}
header h1{margin:0;font-size:19px;font-weight:600;letter-spacing:.2px}
header p{margin:4px 0 0;color:var(--dim);font-size:13px}
main{max-width:760px;margin:0 auto;padding:14px 14px 40px}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:16px;margin:0 0 14px}
.card h2{margin:0 0 12px;font-size:15px;font-weight:600;color:#bcd6de;text-transform:uppercase;letter-spacing:.6px}
.badge{display:inline-block;padding:10px 16px;border-radius:12px;font-size:20px;font-weight:700;background:#23414d}
.badge.on{background:#0f5132;color:#b8f2d0}
.badge.lock{background:#5a3a10;color:#ffd9a1}
.badge.bad{background:#5a1a1a;color:#ffc9c9}
.mv{font-size:34px;font-weight:700;letter-spacing:-.5px}
.mv small{font-size:15px;font-weight:500;color:var(--dim);margin-left:4px}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:10px 14px;margin-top:14px}
.grid div{min-width:0}
.grid span{display:block;color:var(--dim);font-size:12px}
.grid b{font-size:15px;font-weight:600}
label{display:block;margin:0 0 12px}
label span{display:block;font-size:13px;color:var(--dim);margin-bottom:5px}
input{width:100%;padding:11px 12px;font-size:16px;color:var(--ink);background:#0d2229;
border:1px solid var(--line);border-radius:10px}
input:disabled{color:var(--dim)}
input:focus{outline:none;border-color:var(--accent)}
.row{display:grid;grid-template-columns:1fr 1fr;gap:12px}
button{font:inherit;border:0;border-radius:10px;padding:12px 14px;background:#26414d;color:var(--ink);
cursor:pointer;-webkit-appearance:none}
button:active{transform:translateY(1px)}
.btns{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px}
.btns.two{grid-template-columns:1fr 1fr}
button.sel{background:var(--accent);color:#04222b;font-weight:700}
button.primary{background:var(--accent);color:#04222b;font-weight:700;width:100%;padding:14px;font-size:16px}
button.danger{background:#5a1a1a;color:#ffc9c9;width:100%}
.hint{color:var(--dim);font-size:12.5px;margin:8px 0 0}
.warn{background:#5a3a10;color:#ffd9a1;border-radius:10px;padding:10px 12px;font-size:13.5px;margin:0 0 12px;display:none}
.warn.show{display:block}
#toast{position:fixed;left:50%;bottom:18px;transform:translateX(-50%);background:#1d3a45;
border:1px solid var(--line);color:var(--ink);padding:12px 16px;border-radius:12px;font-size:14px;
max-width:90vw;opacity:0;transition:opacity .2s;pointer-events:none;text-align:center}
#toast.show{opacity:1}
#toast.err{background:#5a1a1a;border-color:#7a2a2a}
@media (max-width:430px){.grid{grid-template-columns:1fr}.row{grid-template-columns:1fr}.mv{font-size:30px}}
</style>
</head>
<body>
<header>
  <h1>Detector de inundación</h1>
  <p>Sonda capacitiva, relé y bomba · red <b id="ssidHead">—</b></p>
</header>
<main>

  <section class="card">
    <div class="badge" id="stateBadge">Conectando…</div>
    <div class="mv" style="margin-top:12px"><span id="mv">—</span><small>mV</small></div>
    <div class="grid">
      <div><span>Bomba</span><b id="pump">—</b></div>
      <div><span>Marcha actual</span><b id="run">—</b></div>
      <div><span>Hasta el corte de seguridad</span><b id="maxon">—</b></div>
      <div><span>Ciclos desde el arranque</span><b id="cycles">—</b></div>
      <div><span>Tiempo total de bomba</span><b id="total">—</b></div>
      <div><span>Encendido desde hace</span><b id="uptime">—</b></div>
      <div><span>Último evento</span><b id="reason">—</b></div>
      <div><span>Móviles conectados</span><b id="clients">—</b></div>
    </div>
  </section>

  <section class="card">
    <div class="warn" id="warn"></div>
    <h2>Modo de la bomba</h2>
    <div class="btns">
      <button data-mode="auto" id="btnAuto">Automático</button>
      <button data-mode="on" id="btnOn">Forzar encendido</button>
      <button data-mode="off" id="btnOff">Forzar apagado</button>
    </div>
    <p class="hint" id="modeHint">Automático: manda la sonda. Los forzados son para probar y
    <b>caducan solos a los 10 minutos</b>, volviendo a Automático: nunca se queda la bomba
    encendida porque se cierre el móvil.</p>
  </section>

  <form id="cfg" autocomplete="off">
    <section class="card">
      <h2>Umbrales de la sonda</h2>
      <div class="row">
        <label><span>Arranque de bomba (mojado, mV)</span>
          <input type="number" id="wetOnMv" min="0" max="3300" step="1" inputmode="numeric"></label>
        <label><span>Parada de bomba (seco, mV)</span>
          <input type="number" id="dryOffMv" min="0" max="3300" step="1" inputmode="numeric"></label>
      </div>
      <p class="hint">La sonda es inversa: <b>menos mV = más agua</b>. La franja entre los dos
      umbrales (mínimo 100 mV de ancho) se llama banda de histéresis y es lo que evita que la
      bomba se ponga a tartamudear cuando la lectura queda en un valor intermedio.</p>
    </section>

    <section class="card">
      <h2>Tiempos y límites</h2>
      <div class="row">
        <label><span>Mínimo encendida (s)</span>
          <input type="number" id="minOnSec" min="2" max="300" step="1" inputmode="numeric"></label>
        <label><span>Mínimo apagada entre acciones (s)</span>
          <input type="number" id="minOffSec" min="0" max="3600" step="1" inputmode="numeric"></label>
      </div>
      <div class="row">
        <label><span>Máximo encendida (s)</span>
          <input type="number" id="maxOnSec" min="10" max="3600" step="1" inputmode="numeric"></label>
        <label><span>Espera tras parar (s)</span>
          <input type="number" id="settleSec" min="0" max="60" step="1" inputmode="numeric"></label>
      </div>
      <label><span>Límite de ciclos (0 = sin límite)</span>
        <input type="number" id="maxCycles" min="0" max="10000" step="1" inputmode="numeric"></label>
      <p class="hint">El <b>máximo encendida</b> es la protección de marcha en seco: si la sonda
      sigue mojada, la bomba se corta igualmente. El <b>mínimo apagada</b> es el "si no le ha dado
      tiempo a vaciarse": impide re-arrancar antes de tiempo. El <b>límite de ciclos</b> apaga y
      avisa si tras N arranques el agua no baja; 0 lo desactiva.</p>
    </section>

    <section class="card">
      <h2>Red WiFi del equipo</h2>
      <label><span>Nombre de la red</span><input type="text" id="ssid" disabled></label>
      <label><span>Contraseña (8–63 caracteres)</span>
        <input type="text" id="apPassword" minlength="8" maxlength="63" autocapitalize="off"
               autocorrect="off" spellcheck="false"></label>
      <p class="hint">Al cambiar la contraseña el equipo reinicia su red: tendrás que volver a
      conectarte desde el móvil con la nueva clave y abrir <b>http://192.168.4.1</b>.</p>
    </section>

    <button class="primary" type="submit" id="save">Guardar cambios</button>
  </form>

  <section class="card" style="margin-top:14px">
    <h2>Calibración en sitio</h2>
    <p class="hint" style="margin-top:0">Lectura actual: <b id="calMv">—</b>. Capturas guardadas:
      SECO <b id="capDry">—</b> · MOJADO <b id="capWet">—</b> <span id="calState"></span></p>
    <div class="btns two">
      <button id="capDryBtn">Capturar como SECO</button>
      <button id="capWetBtn">Capturar como MOJADO</button>
    </div>
    <p class="hint">Seca la sonda y captura SECO; métela en agua (hasta donde vaya a estar en
    servicio) y captura MOJADO. Los umbrales se recalculan solos dejando la banda en el centro
    del tramo medido.</p>
  </section>

  <section class="card">
    <h2>Valores de fábrica</h2>
    <p class="hint" style="margin-top:0">Borra la calibración y devuelve umbrales y tiempos a los
    valores de fábrica. <b>No cambia la contraseña del WiFi</b>.</p>
    <button class="danger" id="factoryBtn">Restaurar valores de fábrica</button>
  </section>

</main>
<div id="toast"></div>
<script>
(function(){
  var $ = function(id){ return document.getElementById(id); };
  var dirty = false, timer = null;

  function fmt(sec){
    sec = Math.max(0, Math.round(sec));
    if (sec < 60) return sec + ' s';
    var m = Math.floor(sec/60), s = sec%60;
    if (m < 60) return m + ' min' + (s ? ' ' + s + ' s' : '');
    var h = Math.floor(m/60); m = m%60;
    return h + ' h' + (m ? ' ' + m + ' min' : '');
  }
  function toast(msg, err){
    var t = $('toast');
    t.textContent = msg;
    t.className = 'show' + (err ? ' err' : '');
    clearTimeout(timer);
    timer = setTimeout(function(){ t.className = ''; }, 3600);
  }
  function post(url){
    return fetch(url, {method:'POST', cache:'no-store'})
      .then(function(r){ return r.json(); })
      .catch(function(){ return {ok:false, error:'Sin conexión con el equipo'}; });
  }
  function render(d){
    $('ssidHead').textContent = d.ssid || '—';
    $('ssid').value = d.ssid || '';
    $('mv').textContent = d.mv;
    $('pump').textContent = d.pumpOn ? 'ENCENDIDA' : 'apagada';
    $('run').textContent = d.pumpOn ? fmt(d.runSec) : '—';
    $('maxon').textContent = d.pumpOn ? fmt(d.maxOnRemainingSec) : '—';
    $('cycles').textContent = d.cycles;
    $('total').textContent = fmt(d.totalPumpSec);
    $('uptime').textContent = fmt(d.uptimeSec);
    $('reason').textContent = d.reason;
    $('clients').textContent = d.apClients;
    $('calMv').textContent = d.mv + ' mV';
    $('calDry').textContent = d.dryCaptureMv ? d.dryCaptureMv + ' mV' : '—';
    $('capWet').textContent = d.wetCaptureMv ? d.wetCaptureMv + ' mV' : '—';
    $('calState').textContent = d.calibrated ? '(calibrado en sitio)' : '(valores de fábrica)';

    var badge = $('stateBadge'), cls = '';
    badge.textContent = d.state;
    if (d.pumpOn) cls = 'on';
    if (d.stateCode === 3 || d.stateCode === 4) cls = 'lock';
    if (d.stateCode === 5) cls = 'bad';
    badge.className = 'badge ' + cls;

    var warn = $('warn'), msg = '';
    if (d.stateCode === 5) msg = 'Lectura inválida: la sonda está desconectada o el cable está roto. La bomba queda apagada hasta que la lectura vuelva al rango normal.';
    else if (d.stateCode === 3) msg = 'Corte de seguridad: la bomba ha estado encendida el máximo permitido. Hasta que la sonda lea seco no vuelve a arrancar. Revisa que la bomba tenga agua.';
    else if (d.stateCode === 4) msg = 'Límite de ciclos alcanzado: el agua no baja con ' + d.cycles + ' arranques. Revisa la bomba o la fuga; no se vuelve a arrancar hasta leer seco.';
    warn.textContent = msg;
    warn.className = 'warn' + (msg ? ' show' : '');

    $('btnAuto').className = d.modeCode === 0 ? 'sel' : '';
    $('btnOn').className = d.modeCode === 1 ? 'sel' : '';
    $('btnOff').className = d.modeCode === 2 ? 'sel' : '';
    if (d.modeCode === 0) {
      $('modeHint').innerHTML = 'Automático: manda la sonda. Los forzados son para probar y <b>caducan solos a los 10 minutos</b>.';
    } else {
      $('modeHint').innerHTML = '<b>' + d.mode + '</b>: vuelve a Automático en ' +
        fmt(d.forceRemainingSec) + '.';
    }

    if (!dirty) {
      $('wetOnMv').value = d.config.wetOnMv;
      $('dryOffMv').value = d.config.dryOffMv;
      $('minOnSec').value = d.config.minOnSec;
      $('minOffSec').value = d.config.minOffSec;
      $('maxOnSec').value = d.config.maxOnSec;
      $('settleSec').value = d.config.settleSec;
      $('maxCycles').value = d.config.maxCycles;
      if (document.activeElement !== $('apPassword')) $('apPassword').value = d.config.apPassword;
    }
  }
  function poll(){
    fetch('/api/status', {cache:'no-store'})
      .then(function(r){ return r.json(); })
      .then(render)
      .catch(function(){
        $('stateBadge').textContent = 'Sin conexión';
        $('stateBadge').className = 'badge bad';
      })
      .then(function(){ setTimeout(poll, 1000); });
  }

  ['wetOnMv','dryOffMv','minOnSec','minOffSec','maxOnSec','settleSec','maxCycles','apPassword']
    .forEach(function(id){ $(id).addEventListener('input', function(){ dirty = true; }); });

  $('cfg').addEventListener('submit', function(ev){
    ev.preventDefault();
    var body = new URLSearchParams({
      wetOnMv: $('wetOnMv').value, dryOffMv: $('dryOffMv').value,
      minOnSec: $('minOnSec').value, minOffSec: $('minOffSec').value,
      maxOnSec: $('maxOnSec').value, settleSec: $('settleSec').value,
      maxCycles: $('maxCycles').value, apPassword: $('apPassword').value
    });
    fetch('/api/config', {method:'POST', cache:'no-store',
        headers:{'Content-Type':'application/x-www-form-urlencoded'}, body: body.toString()})
      .then(function(r){ return r.json(); })
      .then(function(d){
        if (d.ok) {
          dirty = false;
          toast(d.passwordChanged ? 'Guardado. La red WiFi se reinicia: reconéctate con la nueva contraseña.' : 'Guardado', false);
        } else {
          toast(d.error || 'No se pudo guardar', true);
        }
      })
      .catch(function(){ toast('Sin conexión con el equipo', true); });
  });

  $('btnAuto').onclick = function(){ post('/api/mode?mode=auto').then(function(d){ toast(d.ok ? 'Modo automático' : d.error, !d.ok); }); };
  $('btnOn').onclick = function(){ post('/api/mode?mode=on').then(function(d){ toast(d.ok ? 'Bomba forzada: caduca en 10 min' : d.error, !d.ok); }); };
  $('btnOff').onclick = function(){ post('/api/mode?mode=off').then(function(d){ toast(d.ok ? 'Bomba forzada a apagado: caduca en 10 min' : d.error, !d.ok); }); };
  $('capDryBtn').onclick = function(){ post('/api/calibrate?point=dry').then(function(d){ toast(d.ok ? 'Captura SECO solicitada' : d.error, !d.ok); }); };
  $('capWetBtn').onclick = function(){ post('/api/calibrate?point=wet').then(function(d){ toast(d.ok ? 'Captura MOJADO solicitada' : d.error, !d.ok); }); };
  $('factoryBtn').onclick = function(){
    if (!confirm('¿Restaurar valores de fábrica? Se borran la calibración y los umbrales/tiempos configurados. La contraseña del WiFi no cambia.')) return;
    post('/api/factory').then(function(d){ toast(d.ok ? 'Valores de fábrica restaurados' : d.error, !d.ok); });
  };

  poll();
})();
</script>
</body>
</html>
)HTML";
