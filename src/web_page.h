// ---------------------------------------------------------------------------
// web_page.h - Pagina unica del portal (en flash, PROGMEM).
//
// Sin recursos externos: la red del equipo no tiene salida a Internet.
// Todo el texto va en castellano y la maqueta es responsive (movil primero).
// Los valores de fabrica NO estan escritos aqui: llegan en /api/status
// (campo "defaults"), que los toma de floodFactoryParams() en flood_core.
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
.dual{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.metric{background:#0d2229;border:1px solid var(--line);border-radius:12px;padding:12px 14px;min-width:0}
.metric span{display:block;color:var(--dim);font-size:12px;text-transform:uppercase;letter-spacing:.6px}
.metric b{display:block;font-size:22px;font-weight:700;margin-top:4px;line-height:1.2}
.metric em{display:block;font-style:normal;color:var(--dim);font-size:12.5px;margin-top:3px}
.metric.wet b{color:var(--accent)}
.metric.dry b{color:#b8f2d0}
.metric.bad b{color:#ffc9c9}
.metric.on b{color:#b8f2d0}
.metric.off b{color:var(--warn)}
.internal{color:var(--dim);font-size:12px;margin:10px 0 0}
.mv{font-size:34px;font-weight:700;letter-spacing:-.5px}
.mv small{font-size:15px;font-weight:500;color:var(--dim);margin-left:4px}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:10px 14px;margin-top:14px}
.grid div{min-width:0}
.grid span{display:block;color:var(--dim);font-size:12px}
.grid b{font-size:15px;font-weight:600}
label{display:block;margin:0 0 14px}
label span{display:block;font-size:13px;color:var(--dim);margin-bottom:5px}
label.modified span{color:var(--warn)}
label.modified input{border-color:var(--warn)}
.tag{display:none;margin-left:6px;padding:1px 7px;border-radius:8px;background:var(--warn);color:#2a1c00;font-size:11px;font-weight:700;vertical-align:middle}
label.modified .tag{display:inline}
.def{display:block;margin-top:4px;font-size:11.5px;color:var(--dim);font-style:normal}
input,select,textarea{width:100%;padding:11px 12px;font:inherit;font-size:16px;color:var(--ink);background:#0d2229;
border:1px solid var(--line);border-radius:10px}
select{-webkit-appearance:none;appearance:none}
textarea{font-family:ui-monospace,SFMono-Regular,Menlo,monospace;font-size:13px}
input:disabled{color:var(--dim)}
input:focus,textarea:focus{outline:none;border-color:var(--accent)}
label.check{display:flex;align-items:center;gap:10px;font-size:14px;color:var(--ink)}
label.check input{width:auto}
.row{display:grid;grid-template-columns:1fr 1fr;gap:12px}
button{font:inherit;border:0;border-radius:10px;padding:12px 14px;background:#26414d;color:var(--ink);
cursor:pointer;-webkit-appearance:none}
button:active{transform:translateY(1px)}
.btns{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px}
.btns.two{grid-template-columns:1fr 1fr}
button.sel{background:var(--accent);color:#04222b;font-weight:700}
button.primary{background:var(--accent);color:#04222b;font-weight:700;width:100%;padding:14px;font-size:16px}
button.danger{background:#5a1a1a;color:#ffc9c9;width:100%}
button.ghost{background:transparent;border:1px solid var(--line);color:var(--dim);width:100%;margin-top:6px}
.hint{color:var(--dim);font-size:12.5px;margin:8px 0 0}
.warn{background:#5a3a10;color:#ffd9a1;border-radius:10px;padding:10px 12px;font-size:13.5px;margin:0 0 12px;display:none}
.warn.show{display:block}
#dirtyBar{align-items:center;justify-content:space-between;gap:10px;margin:0 0 12px}
#dirtyBar.show{display:flex}
#dirtyBar button{width:auto;padding:8px 12px;background:#7a5410;color:#ffe6bd;font-size:13px}
hr{border:0;border-top:1px solid var(--line);margin:16px 0}
#toast{position:fixed;left:50%;bottom:18px;transform:translateX(-50%);background:#1d3a45;
border:1px solid var(--line);color:var(--ink);padding:12px 16px;border-radius:12px;font-size:14px;
max-width:90vw;opacity:0;transition:opacity .2s;pointer-events:none;text-align:center}
#toast.show{opacity:1}
#toast.err{background:#5a1a1a;border-color:#7a2a2a}
@media (max-width:430px){.grid{grid-template-columns:1fr}.row{grid-template-columns:1fr}.btns{grid-template-columns:1fr}.mv{font-size:30px}}
</style>
</head>
<body>
<header>
  <h1>Detector de inundación</h1>
  <p>Sonda capacitiva, relé y bomba · red <b id="ssidHead">—</b> · fw <b id="fwHead">—</b></p>
</header>
<main>

  <div class="warn" id="offlineWarn"></div>

  <section class="card">
    <div class="dual">
      <div class="metric" id="metricSonda">
        <span>Sonda</span><b id="detection">—</b><em id="detectionMv">—</em>
      </div>
      <div class="metric" id="metricBomba">
        <span>Bomba</span><b id="pumpState">—</b><em id="pumpReason">—</em>
      </div>
    </div>
    <p class="internal">estado interno: <b id="internalState">—</b> · motivo: <b id="internalReason">—</b></p>
    <div class="grid">
      <div><span>Bomba</span><b id="pump">—</b></div>
      <div><span>Marcha actual</span><b id="run">—</b></div>
      <div><span>Hasta el fin del ciclo</span><b id="maxon">—</b></div>
      <div><span>Reintento en</span><b id="retry">—</b></div>
      <div><span>Ciclos desde el arranque</span><b id="cycles">—</b></div>
      <div><span>Tiempo total de bomba</span><b id="total">—</b></div>
      <div><span>Encendido desde hace</span><b id="uptime">—</b></div>
      <div><span>Último evento</span><b id="reason">—</b></div>
      <div><span>Móviles conectados</span><b id="clients">—</b></div>
      <div><span>Relé 1</span><b id="relay1State">—</b></div>
      <div><span>Relé 2</span><b id="relay2State">—</b></div>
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
    <b>caducan solos a los 10 minutos</b>, volviendo a Automático.</p>
    <p class="hint">Las tres órdenes actúan sobre <b>todos los relés habilitados</b> a la vez.</p>
  </section>

  <section class="card">
    <h2>Umbrales de la sonda</h2>
    <div class="row">
      <label id="lblWetOnMv"><span>Arranque de bomba (mojado, mV)<b class="tag">modificado</b></span>
        <input type="number" id="wetOnMv" min="0" max="3300" step="1" inputmode="numeric">
        <em class="def" id="defWetOnMv"></em></label>
      <label id="lblDryOffMv"><span>Parada de bomba (seco, mV)<b class="tag">modificado</b></span>
        <input type="number" id="dryOffMv" min="0" max="3300" step="1" inputmode="numeric">
        <em class="def" id="defDryOffMv"></em></label>
    </div>
    <p class="hint">La sonda es inversa: <b>menos mV = más agua</b>. La franja entre los dos
    umbrales (mínimo 100 mV) es la banda de histéresis: evita que la bomba tartamudee cuando la
    lectura queda en un valor intermedio.</p>
    <button class="ghost" id="resetThresholds">Restaurar umbrales de fábrica</button>
  </section>

  <section class="card">
    <h2>Tiempos y límites</h2>
    <div class="row">
      <label id="lblMinOnSec"><span>Mínimo encendida (antirrebote) (s)<b class="tag">modificado</b></span>
        <input type="number" id="minOnSec" min="0" max="300" step="1" inputmode="numeric">
        <em class="def" id="defMinOnSec"></em></label>
      <label id="lblMinOffSec"><span>Mínimo apagada entre acciones (s)<b class="tag">modificado</b></span>
        <input type="number" id="minOffSec" min="0" max="3600" step="1" inputmode="numeric">
        <em class="def" id="defMinOffSec"></em></label>
    </div>
    <div class="row">
      <label id="lblMaxOnSec"><span>Máximo encendida (s)<b class="tag">modificado</b></span>
        <input type="number" id="maxOnSec" min="1" max="3600" step="1" inputmode="numeric">
        <em class="def" id="defMaxOnSec"></em></label>
    </div>
    <label id="lblMaxCycles"><span>Límite de ciclos (0 = sin límite)<b class="tag">modificado</b></span>
      <input type="number" id="maxCycles" min="0" max="10000" step="1" inputmode="numeric">
      <em class="def" id="defMaxCycles"></em></label>
    <p class="hint">El <b>máximo encendida</b> es la duración de una <b>tanda</b>: al llegar, la bomba
    descansa y <b>vuelve a intentarlo</b> si sigue habiendo agua. De fábrica son <b>tandas cortas y
    espaciadas</b> (5 s de bomba cada 5 min, un ciclo de trabajo del ~1,7 %): eso <b>sólo sirve si la
    bomba achica rápido</b>, porque con una bomba lenta el agua puede subir más rápido de lo que baja.</p>
    <p class="hint">El <b>mínimo apagada</b> es el descanso entre tandas (el "si no le ha dado tiempo
    a vaciarse"). El <b>límite de ciclos</b> es el único tope duro: apaga y avisa si tras N tandas el
    agua no baja; 0 lo desactiva.</p>
    <p class="hint">El <b>mínimo encendida</b> es sólo un antirrebote: evita que un parpadeo de la
    lectura corte la bomba recién arrancada. No es una protección y nunca puede mantener la bomba
    encendida más allá del máximo (ese corte se evalúa siempre antes). Si la bomba se queda girando
    en seco, ponlo a <b>0</b> (desactivado).</p>
    <p class="hint">El <b>asentamiento</b> (la espera tras parar antes de volver a mirar la sonda) no
    se configura: son <b>5 s fijos</b>. Con un descanso tan largo no cambia nada visible, pero es lo
    que exige que la sonda lea <b>seco sostenido</b> antes de rearmar tras un bloqueo.</p>
    <button class="ghost" id="resetTimes">Restaurar tiempos de fábrica</button>
  </section>

  <section class="card">
    <h2>Relés</h2>
    <p class="hint" style="margin-top:0">El módulo HL-52S tiene dos canales (IN1 e IN2). Los dos
    relés siguen la <b>misma decisión de control</b>: hay una sola sonda, así que son dos bombas o
    dos contactos en paralelo, no dos circuitos independientes. El relé deshabilitado deja su pin
    como entrada y no se toca.</p>
    <div class="row">
      <label class="check"><input type="checkbox" id="relay1Enabled"> Relé 1 habilitado</label>
      <label class="check"><input type="checkbox" id="relay2Enabled"> Relé 2 habilitado</label>
    </div>
    <div class="row">
      <label><span>Relé 1: pin</span>
        <select id="relay1Pin">
              <option value="4">D4 (GPIO4)</option>
              <option value="5">D5 (GPIO5)</option>
              <option value="13">D13 (GPIO13)</option>
              <option value="14">D14 (GPIO14)</option>
              <option value="16">D16 (GPIO16)</option>
              <option value="17">D17 (GPIO17)</option>
              <option value="18">D18 (GPIO18)</option>
              <option value="19">D19 (GPIO19)</option>
              <option value="21">D21 (GPIO21)</option>
              <option value="22">D22 (GPIO22)</option>
              <option value="23">D23 (GPIO23)</option>
              <option value="25">D25 (GPIO25)</option>
              <option value="26">D26 (GPIO26)</option>
              <option value="27">D27 (GPIO27)</option>
              <option value="32">D32 (GPIO32)</option>
              <option value="33">D33 (GPIO33)</option>
        </select></label>
      <label><span>Relé 1: polaridad</span>
        <select id="relay1ActiveLow">
              <option value="1">Activo a nivel bajo (HL-52S)</option>
              <option value="0">Activo a nivel alto</option>
        </select></label>
    </div>
    <div class="row">
      <label><span>Relé 2: pin</span>
        <select id="relay2Pin">
              <option value="4">D4 (GPIO4)</option>
              <option value="5">D5 (GPIO5)</option>
              <option value="13">D13 (GPIO13)</option>
              <option value="14">D14 (GPIO14)</option>
              <option value="16">D16 (GPIO16)</option>
              <option value="17">D17 (GPIO17)</option>
              <option value="18">D18 (GPIO18)</option>
              <option value="19">D19 (GPIO19)</option>
              <option value="21">D21 (GPIO21)</option>
              <option value="22">D22 (GPIO22)</option>
              <option value="23">D23 (GPIO23)</option>
              <option value="25">D25 (GPIO25)</option>
              <option value="26">D26 (GPIO26)</option>
              <option value="27">D27 (GPIO27)</option>
              <option value="32">D32 (GPIO32)</option>
              <option value="33">D33 (GPIO33)</option>
        </select></label>
      <label><span>Relé 2: polaridad</span>
        <select id="relay2ActiveLow">
              <option value="1">Activo a nivel bajo (HL-52S)</option>
              <option value="0">Activo a nivel alto</option>
        </select></label>
    </div>
    <p class="hint">Los pines se nombran como la <b>serigrafía de la placa</b>; entre paréntesis, el
    número de GPIO. Permitidos: <b>D4, D5, D13, D14, D16, D17, D18, D19, D21, D22, D23, D25, D26,
    D27, D32 y D33</b>. Quedan fuera D6–D11 (flash), D34–D39 (sólo entrada, y ahí está la sonda),
    D0, D2, D12 y D15 (arranque y LED de estado) y D1/D3 (puerto serie). Los dos relés no pueden
    compartir pin. Si el módulo es de otro tipo, cambia la polaridad antes de guardar.</p>
  </section>

  <section class="card">
    <h2>Red WiFi del equipo</h2>
    <label><span>Nombre de la red</span><input type="text" id="ssid" disabled></label>
    <label id="lblApPassword"><span>Contraseña (8–63 caracteres)<b class="tag">modificado</b></span>
      <input type="text" id="apPassword" minlength="8" maxlength="63" autocapitalize="off"
             autocorrect="off" spellcheck="false"></label>
    <p class="hint">Al cambiar la contraseña el equipo reinicia su red: tendrás que volver a
    conectarte desde el móvil y abrir <b>http://192.168.4.1</b>. Si la olvidas, mantén pulsado el
    botón BOOT 5 segundos con el equipo encendido y vuelve a la de fábrica (el puerto serie
    también la imprime).</p>
  </section>

  <div class="warn" id="dirtyBar">Hay cambios sin guardar.
    <button id="discardBtn">Descartar cambios</button></div>
  <button class="primary" id="save">Guardar cambios</button>

  <section class="card" style="margin-top:14px">
    <h2>Calibración en sitio</h2>
    <p class="hint" style="margin-top:0">Lectura actual: <b id="calMv">—</b>. Capturas guardadas:
      SECO <b id="calDryValue">—</b> · MOJADO <b id="calWetValue">—</b> <span id="calState"></span></p>
    <div class="btns two">
      <button id="capDryBtn">Capturar como SECO</button>
      <button id="capWetBtn">Capturar como MOJADO</button>
    </div>
    <p class="hint">Seca la sonda y captura SECO; métela en agua y captura MOJADO. Los umbrales se
    recalculan solos dejando la banda en el centro del tramo medido.</p>
  </section>

  <section class="card">
    <h2>Copias de seguridad</h2>
    <label class="check"><input type="checkbox" id="excluirClave">
      Excluir la contraseña del WiFi del archivo (por defecto se incluye: es tu red local)</label>
    <button class="ghost" id="exportBtn">Exportar configuración (floodrelay-config.json)</button>
    <hr>
    <label><span>Importar: elige un archivo o pega el JSON</span>
      <input type="file" id="fileInput" accept=".json,application/json"></label>
    <textarea id="importText" rows="6" spellcheck="false"
      placeholder='{ "schemaVersion": 3, "params": { "wetOnMv": 777, ... } }'></textarea>
    <button class="ghost" id="importBtn">Revisar y aplicar importación</button>
    <p class="hint">Se valida <b>todo</b> antes de aplicar nada: si un campo no cuadra, no se
    cambia ni uno. Antes de aplicar verás el resumen de lo que cambia.</p>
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
  var NUM_FIELDS = ['wetOnMv','dryOffMv','minOnSec','minOffSec','maxOnSec','maxCycles'];
  var RELAY_SLOTS = [1, 2];
  var RELAY_FIELDS = [];
  RELAY_SLOTS.forEach(function(n){
    RELAY_FIELDS.push('relay' + n + 'Enabled', 'relay' + n + 'Pin', 'relay' + n + 'ActiveLow');
  });
  var EDITABLE = NUM_FIELDS.concat(['apPassword'], RELAY_FIELDS);
  var REQUIRED_IDS = EDITABLE.concat(['detection','detectionMv','pumpState','pumpReason',
    'internalState','internalReason','metricSonda','metricBomba','pump','run','maxon','retry','cycles',
    'total','uptime','reason','clients','relay1State','relay2State','calMv','calDryValue','calWetValue',
    'calState','warn','offlineWarn','dirtyBar','discardBtn','btnAuto','btnOn','btnOff','modeHint',
    'ssid','ssidHead','fwHead','save','resetThresholds','resetTimes','exportBtn','fileInput',
    'importText','importBtn','factoryBtn','excluirClave','toast']);
  var dirty = false, timer = null, status = null, online = false;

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
    timer = setTimeout(function(){ t.className = ''; }, 4200);
  }
  function unitOf(id){ return id.indexOf('Mv') > 0 ? ' mV' : (id === 'maxCycles' ? '' : ' s'); }
  function cap(id){ return id.charAt(0).toUpperCase() + id.slice(1); }

  // Marcas de "modificado": solo LEEN los inputs, nunca escriben su valor, por
  // eso es lo unico de la configuracion que se puede refrescar en cada sondeo.
  function updateMarkers(){
    if (!status) return;
    var defaults = status.defaults;
    NUM_FIELDS.forEach(function(id){
      var def = defaults[id];
      $('def' + cap(id)).textContent = 'por defecto: ' + def + unitOf(id);
      var current = parseInt($(id).value, 10);
      var changed = !isNaN(current) && current !== def;
      $('lbl' + cap(id)).className = changed ? 'modified' : '';
    });
  }

  // Rellena los campos de configuracion desde el servidor. Se llama SOLO al
  // cargar la pagina, tras guardar, tras importar y tras restaurar de fabrica:
  // NUNCA desde el sondeo periodico, que pisaba lo que el usuario escribia
  // (el campo parecia volver al valor anterior a cada tecla).
  function applyConfigToInputs(cfg){
    if (!cfg) return;
    NUM_FIELDS.forEach(function(id){
      if (typeof cfg[id] === 'number') $(id).value = cfg[id];
    });
    if (typeof cfg.apPassword === 'string' && document.activeElement !== $('apPassword')) {
      $('apPassword').value = cfg.apPassword;
    }
    RELAY_SLOTS.forEach(function(n){
      var enabled = $('relay' + n + 'Enabled');
      if (enabled) enabled.checked = cfg['relay' + n + 'Enabled'] === true;
      if (typeof cfg['relay' + n + 'Pin'] === 'number') {
        $('relay' + n + 'Pin').value = String(cfg['relay' + n + 'Pin']);
      }
      $('relay' + n + 'ActiveLow').value = cfg['relay' + n + 'ActiveLow'] === false ? '0' : '1';
    });
    updateMarkers();
  }

  function setDirty(value){
    dirty = value;
    $('dirtyBar').className = 'warn' + (value ? ' show' : '');
  }

  function setOnline(nowOnline, message){
    online = nowOnline;
    var banner = $('offlineWarn');
    banner.textContent = nowOnline ? '' : (message || 'No se pudo leer la configuración del equipo: los campos NO están actualizados y el guardado está bloqueado hasta que vuelva la conexión.');
    banner.className = 'warn' + (nowOnline ? '' : ' show');
    ['save','resetThresholds','resetTimes','importBtn','exportBtn','discardBtn'].forEach(function(id){
      $(id).disabled = !nowOnline;
    });
  }

  // fill=true cuando los datos vienen de una accion explicita (carga, guardar,
  // importar, fabrica): solo entonces se tocan los inputs de configuracion.
  function render(d, fill){
    status = d;
    if (fill) {
      applyConfigToInputs(d.config);
    }
    updateStatusView(d);
    setOnline(true);
  }

  function updateStatusView(d){
    $('ssidHead').textContent = d.device || '—';
    $('fwHead').textContent = d.fw || '—';
    $('ssid').value = d.device || '';
    $('detectionMv').textContent = d.moistureMv + ' mV';
    $('pump').textContent = d.pumpOn ? 'ENCENDIDA' : 'apagada';
    $('run').textContent = d.pumpOn ? fmt(d.runSec) : '—';
    $('maxon').textContent = d.pumpOn ? fmt(d.maxOnRemainingSec) : '—';
    $('retry').textContent = (d.retryInSec > 0) ? fmt(d.retryInSec) : '—';
    $('cycles').textContent = d.cycles;
    $('total').textContent = fmt(d.totalPumpSec);
    $('uptime').textContent = fmt(d.uptimeSec);
    $('reason').textContent = d.reason;
    $('clients').textContent = d.apClients;
    $('calMv').textContent = d.moistureMv + ' mV';
    $('calDryValue').textContent = d.dryCaptureMv ? d.dryCaptureMv + ' mV' : '—';
    $('calWetValue').textContent = d.wetCaptureMv ? d.wetCaptureMv + ' mV' : '—';
    $('calState').textContent = d.calibrated ? '(calibrado en sitio)' : '(valores de fábrica)';

    // Estado de cada relé: los habilitados siguen a la bomba.
    var relays = d.relays || [];
    RELAY_SLOTS.forEach(function(n){
      var relay = relays[n - 1];
      var cell = $('relay' + n + 'State');
      if (!relay) { cell.textContent = '—'; return; }
      if (!relay.enabled) {
        cell.textContent = 'deshabilitado (D' + relay.pin + ')';
      } else {
        cell.textContent = 'D' + relay.pin + ' · ' + (relay.on ? 'cerrado' : 'abierto');
      }
    });

    // Dos cosas independientes: lo que mide la sonda y lo que hace la bomba.
    $('detection').textContent = d.detection;
    var sondaCls = 'metric';
    if (d.detectionCodigo === 1) sondaCls += ' wet';
    else if (d.detectionCodigo === 2) sondaCls += ' bad';
    else sondaCls += ' dry';
    $('metricSonda').className = sondaCls;

    $('pumpState').textContent = d.pumpOn ? 'ENCENDIDA' : 'APAGADA';
    $('pumpReason').textContent = d.pumpReasonTexto;
    $('metricBomba').className = 'metric ' + (d.pumpOn ? 'on' : 'off');
    $('internalState').textContent = d.state;
    $('internalReason').textContent = d.reason;

    var warn = $('warn'), msg = '';
    if (d.stateCode === 5) msg = 'Lectura inválida: la sonda está desconectada o el cable está roto. La bomba queda apagada hasta que la lectura vuelva al rango normal.';
    else if (d.stateCode === 3) msg = 'Corte de seguridad: la bomba ha estado encendida el máximo permitido. Hasta que la sonda lea seco no vuelve a arrancar.';
    else if (d.stateCode === 4) msg = 'Límite de ciclos alcanzado: el agua no baja con ' + d.cycles + ' arranques. Revisa la bomba o la fuga.';
    warn.textContent = msg;
    warn.className = 'warn' + (msg ? ' show' : '');

    $('btnAuto').className = d.modeCode === 0 ? 'sel' : '';
    $('btnOn').className = d.modeCode === 1 ? 'sel' : '';
    $('btnOff').className = d.modeCode === 2 ? 'sel' : '';
    $('modeHint').innerHTML = (d.modeCode === 0)
      ? 'Automático: manda la sonda. Los forzados son para probar y <b>caducan solos a los 10 minutos</b>.'
      : '<b>' + d.mode + '</b>: vuelve a Automático en ' + fmt(d.forceRemainingSec) + '.';

  }

  function fetchStatus(){
    return fetch('/api/status', {cache:'no-store'}).then(function(r){
      if (!r.ok) throw new Error('HTTP ' + r.status);
      return r.json();
    });
  }

  // Recarga desde el servidor y REPUEBLA los campos: solo tras una accion del
  // usuario que cambia la configuracion.
  function refreshNow(){
    return fetchStatus().then(function(d){ render(d, true); }).catch(function(){
      setOnline(false);
      return null;
    });
  }

  // Sondeo periodico: solo telemetria. No toca ningun input de configuracion.
  function poll(){
    fetchStatus()
      .then(function(d){ render(d, false); })
      .catch(function(){
        setOnline(false);
        $('detection').textContent = 'SIN DATOS';
        $('pumpState').textContent = 'SIN DATOS';
        $('metricSonda').className = 'metric bad';
        $('metricBomba').className = 'metric bad';
      })
      .then(function(){ setTimeout(poll, 1000); });
  }

  EDITABLE.forEach(function(id){
    var el = $(id);
    var mark = function(){ setDirty(true); updateMarkers(); };
    el.addEventListener('input', mark);
    el.addEventListener('change', mark);
  });

  $('discardBtn').onclick = function(){
    if (!status) return;
    applyConfigToInputs(status.config);
    setDirty(false);
    toast('Cambios descartados: los campos vuelven a lo guardado en el equipo');
  };

  // Los valores se envian tal cual estan escritos: no se recortan ni se
  // corrigen mientras se escribe. El servidor valida y rechaza lo que no vale.
  function currentDoc(overrides){
    var params = {};
    NUM_FIELDS.forEach(function(id){ params[id] = parseInt($(id).value, 10); });
    params.apPassword = $('apPassword').value;
    RELAY_SLOTS.forEach(function(n){
      params['relay' + n + 'Enabled'] = $('relay' + n + 'Enabled').checked;
      params['relay' + n + 'Pin'] = parseInt($('relay' + n + 'Pin').value, 10);
      params['relay' + n + 'ActiveLow'] = $('relay' + n + 'ActiveLow').value !== '0';
    });
    if (overrides) {
      Object.keys(overrides).forEach(function(k){ params[k] = overrides[k]; });
    }
    return {
      schemaVersion: 3,
      device: status ? status.device : '',
      firmware: status ? status.fw : '',
      params: params
    };
  }

  function putDoc(doc, dryRun){
    var url = '/api/config' + (dryRun ? '?dryRun=1' : '');
    return fetch(url, {method:'PUT', cache:'no-store',
        headers:{'Content-Type':'application/json'}, body: JSON.stringify(doc)})
      .then(function(r){ return r.json(); })
      .catch(function(){ return {ok:false, error:'Sin conexión con el equipo'}; });
  }

  function summary(changes){
    return changes.map(function(c){
      if (c.kind === 6) return '• ' + c.label + ': cambia (el WiFi se reinicia)';
      if (c.kind === 7) return '• ' + c.label + ': capturas nuevas';
      if (c.kind === 8 || c.kind === 9) return '• ' + c.label + ': cambia su configuración';
      var unit = c.unit ? ' ' + c.unit : '';
      return '• ' + c.label + ': ' + c.from + unit + ' → ' + c.to + unit;
    }).join('\n');
  }

  function applyDoc(doc, intro){
    return putDoc(doc, true).then(function(check){
      if (!check.ok) { toast(check.error || 'La configuración no es válida', true); return; }
      if (!check.changes.length) { toast('No hay nada que cambiar'); return; }
      var text = intro + '\n\n' + summary(check.changes);
      if (check.legacySettle) text += '\n\nNota: el archivo es de la versión anterior; el asentamiento ya no es configurable (se aplica 5 s fijo). Se ignora ese campo.';
      if (check.passwordChanged) text += '\n\nOjo: cambia la contraseña del WiFi, tendrás que reconectar el móvil.';
      if (!window.confirm(text)) return;
      return putDoc(doc, false).then(function(res){
        if (!res.ok) { toast(res.error || 'No se pudo aplicar', true); return; }
        setDirty(false);
        // Se repuebla desde el servidor, no desde lo que creemos haber enviado.
        return refreshNow().then(function(){
          toast(res.passwordChanged
            ? 'Guardado. La red WiFi se reinicia: reconéctate con la nueva contraseña.'
            : 'Guardado (' + res.applied + ' cambios)');
        });
      });
    });
  }

  $('save').onclick = function(){
    applyDoc(currentDoc(), '¿Guardar estos valores?');
  };

  $('resetThresholds').onclick = function(){
    if (!status) return;
    var d = status.defaults;
    applyDoc(currentDoc({wetOnMv: d.wetOnMv, dryOffMv: d.dryOffMv}),
             '¿Restaurar los umbrales de fábrica?');
  };

  $('resetTimes').onclick = function(){
    if (!status) return;
    var d = status.defaults;
    applyDoc(currentDoc({minOnSec: d.minOnSec, minOffSec: d.minOffSec, maxOnSec: d.maxOnSec,
                         maxCycles: d.maxCycles}),
             '¿Restaurar los tiempos y límites de fábrica?');
  };

  $('exportBtn').onclick = function(){
    var url = '/api/config' + ($('excluirClave').checked ? '?redact=1' : '');
    fetch(url, {cache:'no-store'})
      .then(function(r){ return r.text(); })
      .then(function(text){
        var blob = new Blob([text], {type:'application/json'});
        var a = document.createElement('a');
        a.href = URL.createObjectURL(blob);
        a.download = 'floodrelay-config.json';
        document.body.appendChild(a);
        a.click();
        setTimeout(function(){ URL.revokeObjectURL(a.href); a.remove(); }, 2000);
        toast('Archivo exportado');
      })
      .catch(function(){ toast('Sin conexión con el equipo', true); });
  };

  $('fileInput').onchange = function(ev){
    var file = ev.target.files && ev.target.files[0];
    if (!file) return;
    var reader = new FileReader();
    reader.onload = function(){ $('importText').value = reader.result; toast('Archivo cargado: revisa y aplica'); };
    reader.onerror = function(){ toast('No se pudo leer el archivo', true); };
    reader.readAsText(file);
  };

  $('importBtn').onclick = function(){
    var text = $('importText').value.trim();
    if (!text) { toast('Elige un archivo o pega el JSON', true); return; }
    var doc;
    try { doc = JSON.parse(text); } catch (e) { toast('El texto no es JSON válido', true); return; }
    applyDoc(doc, '¿Aplicar esta configuración importada?');
  };

  $('btnAuto').onclick = function(){ post('/api/mode?mode=auto', 'Modo automático'); };
  $('btnOn').onclick = function(){ post('/api/mode?mode=on', 'Bomba forzada: caduca en 10 min'); };
  $('btnOff').onclick = function(){ post('/api/mode?mode=off', 'Bomba forzada a apagado: caduca en 10 min'); };
  $('capDryBtn').onclick = function(){ post('/api/calibrate?point=dry', 'Captura SECO solicitada'); };
  $('capWetBtn').onclick = function(){ post('/api/calibrate?point=wet', 'Captura MOJADO solicitada'); };
  $('factoryBtn').onclick = function(){
    if (!window.confirm('¿Restaurar valores de fábrica? Se borran la calibración y los umbrales/tiempos configurados (los relés vuelven a GPIO26 y GPIO25). La contraseña del WiFi no cambia.')) return;
    post('/api/factory', 'Valores de fábrica restaurados');
    setTimeout(function(){ refreshNow(); }, 1500);
  };

  function post(url, okMessage){
    fetch(url, {method:'POST', cache:'no-store'})
      .then(function(r){ return r.json(); })
      .then(function(d){ toast(d.ok ? okMessage : (d.error || 'No se pudo'), !d.ok); })
      .catch(function(){ toast('Sin conexión con el equipo', true); });
  }

  var missing = REQUIRED_IDS.filter(function(id){ return !$(id); });
  if (missing.length) {
    setOnline(false, 'Página incompatible con el firmware (faltan ' + missing.join(', ') +
      '). Reinicia el equipo o recarga la página.');
  } else {
    setOnline(false, 'Leyendo la configuración del equipo…');
  }

  refreshNow();
  poll();
})();
</script>
</body>
</html>
)HTML";
