'use strict';
(() => {
  const endpoint = '/api/analog_calibration';
  const el = id => document.getElementById(id);
  const fields = [...document.querySelectorAll('[data-profile]')].map(input => input.id);
  const switches = ['precision', 'compensate', 'matrixEnabled'];
  const channels = ['Red', 'Green', 'Blue', 'Warm white', 'Cool white'];
  const names = ['Playback color', 'RGB reference', 'White LED pair', ...channels,
    'Shadow ramp', 'Alternating RGB / white', 'White share sweep', 'Scene fade'];
  // Linear input, matching the addon's testColors before encode().
  const references = {
    Neutral:[1,1,1], Warm:[1,.22,.04], Cool:[.06,.2,1],
    Red:[1,0,0], Green:[0,1,0], Blue:[0,0,1],
    'Near neutral':[1,.91,.86], 'Skin · light':[.89,.49,.33], 'Skin · deep':[.26,.105,.067],
    Candlelight:[1,.27,.025], Sunset:[1,.11,.018], Moonlight:[.22,.44,1],
    'Dark red':[.02,.0005,0], 'Dark blue':[.0005,.002,.02], Black:[0,0,0]
  };
  let saved, enabled = false, active = false, dirty = false, busy = false;
  let comparing = false, low = false, pattern = 3, color = 'Neutral', inFlight = null, debounce = 0;
  const raw = () => pattern >= 3 && pattern <= 7;
  const level = () => low ? Number(el('low').value) / 65535 :
    Number(el('test-level').value) / 100 * Number(el('balance').value);
  const identity = [1,0,0,0,1,0,0,0,1];
  function numbers(id, labels, min, max, step) {
    return labels.map(label => {
      const wrapper = document.createElement('label'), input = document.createElement('input');
      wrapper.textContent = label;
      Object.assign(input, {type:'number', min, max, step, required:true});
      wrapper.append(input);
      el(id).append(wrapper);
      return input;
    });
  }
  const onsets = numbers('onsets', channels, 0, 655, 1);
  const matrix = numbers('matrix', [...'RGB'].flatMap(out => [...'RGB'].map(i => i + ' → ' + out)), -2, 2, 'any');
  for (let i = 10; i <= 20; ++i) el('fadeMs').add(new Option(i + ' ms', i));
  for (const label of Object.keys(references)) {
    const b = document.createElement('button');
    b.type = 'button'; b.dataset.color = label; b.textContent = label;
    el('references').append(b);
  }

  function message(text, kind = '') { el('status').textContent = text; el('status').className = kind; }
  function profile() {
    const p = {};
    for (const key of fields) p[key] = Number(el(key).value) / 100;
    for (const key of switches) p[key] = el(key).checked;
    p.fadeMs = Number(el('fadeMs').value);
    p.onset = onsets.map(i => Number(i.value));
    p.matrix = matrix.map(i => Number(i.value));
    return p;
  }
  function loadProfile(p) {
    for (const key of fields) el(key).value = p[key] * 100;
    for (const key of switches) el(key).checked = p[key];
    el('fadeMs').value = p.fadeMs;
    onsets.forEach((i,n) => i.value = p.onset[n]);
    matrix.forEach((i,n) => i.value = p.matrix[n]);
  }
  function updateStatus() {
    const p = profile(), shown = comparing ? saved : p;
    const changed = Object.keys(p).some(k => typeof p[k] === 'number' ?
      Math.abs(p[k]-saved[k]) > 0.000001 : JSON.stringify(p[k]) !== JSON.stringify(saved[k]));
    el('draft-status').textContent = changed ? 'Unsaved changes' : (enabled ? 'Saved profile loaded' : 'New draft · not yet activated');
    el('profile-status').textContent = enabled ? 'Guided calibration is active. Changes stay in the draft until you save.' :
      'The previous color engine is active. Saving this guide activates guided calibration for this lamp.';
    for (const k of [...fields, 'test-level']) el(k + '-value').textContent = Number(el(k).value) + '%';
    el('fadeMs-value').textContent = p.fadeMs ? p.fadeMs + ' ms' : 'Off';
    el('pwm-label').textContent = (active ? shown : saved).precision ? '9.8 kHz · 13-bit PWM' : '19.5 kHz · 12-bit PWM';
    el('pattern-name').textContent = (pattern === 0 ? color : pattern === 11 ? 'Fade · ' + color : names[pattern]) +
      (low ? ' · raw' : '');
    el('dark-start').textContent = 'Start ' + (raw() ? channels[pattern-3].toLowerCase() : 'channel') + ' at zero';
    el('low-value').textContent = el('low').value + ' / 65535';
    el('recorded').textContent = raw() ? channels[pattern-3] + ' recorded in draft · ' + p.onset[pattern-3] : '';
    for (const key of ['low','minus','plus','record','dark-stop']) el(key).disabled = !low;
    for (const i of document.querySelectorAll('[data-level],#test-level,#balance')) i.disabled = low;
    el('effective-level').textContent = low ? 'Raw level ' + el('low').value :
      'Test peak ' + Number((100 * Math.min(level(),pattern === 8 ? .03 : 1)).toFixed(4)) + '%';
    el('preview').textContent = active ? 'Test running' : 'Start selected test';
    el('preview').disabled = active || busy;
    el('stop').disabled = !active || busy;
    el('saved').disabled = !enabled || raw();
    el('draft').disabled = raw();
    el('saved').setAttribute('aria-pressed', String(comparing));
    el('draft').setAttribute('aria-pressed', String(!comparing && !raw()));
    el('compare-note').textContent = raw() ? 'Raw channels bypass color correction.' : !enabled ?
      'Save a guided profile to enable comparisons.' : comparing ? 'Showing saved values. Your draft is intact.' : 'Testing the draft. Saving always uses the draft.';
    for (const b of document.querySelectorAll('[data-pattern]')) b.setAttribute('aria-pressed', String(Number(b.dataset.pattern) === pattern));
    for (const b of document.querySelectorAll('[data-color]')) b.setAttribute('aria-pressed', String(pattern === 0 && b.dataset.color === color));
  }
  async function post(params) {
    const response = await fetch(endpoint, {method:'POST', body:new URLSearchParams(params), keepalive:true, signal:AbortSignal.timeout(5000)});
    if (!response.ok) throw new Error((await response.text()) || 'Device returned ' + response.status);
    return response.json();
  }
  function previewParams() {
    const playback = pattern === 0 || pattern === 11;
    const scale = playback ? level() : 1;
    const [r,g,b] = references[color].map(v => Math.round(65535 * (v * scale) ** (1 / 2.2)));
    return {action:'preview', profile:JSON.stringify(comparing ? saved : profile()), pattern,
      level:playback ? 1 : level(), r, g, b};
  }
  function valid() {
    return !document.querySelector('#workspace input:invalid');
  }
  async function flushPreview() {
    if (inFlight || !active || busy) return;
    inFlight = (async () => {
      while (active && dirty) {
        dirty = false;
        if (!valid()) { message('Check the highlighted numbers before testing.', 'error'); return; }
        await post(previewParams());
        if (active) message('Testing ' + el('pattern-name').textContent + (raw() ? '' : comparing ? ' · saved' : ' · draft'), 'live');
      }
    })();
    try { await inFlight; }
    catch (error) { active = false; message('Preview failed. ' + error.message + ' The test expires within 15 seconds.', 'error'); }
    finally { inFlight = null; updateStatus(); }
  }
  function refresh() {
    updateStatus();
    if (!active) return;
    dirty = true;
    clearTimeout(debounce);
    debounce = setTimeout(flushPreview, 75);
  }
  function edit() { comparing = false; refresh(); }
  function selectPattern(value, start = false) {
    pattern = value;
    if (!raw()) low = false;
    else { comparing = false; el('low').value = 0; }
    if (start) active = true;
    refresh();
  }
  function step(index) {
    document.querySelectorAll('[data-panel]').forEach(panel => { panel.hidden = Number(panel.dataset.panel) !== index; });
    document.querySelectorAll('[data-step]').forEach(button => {
      if (Number(button.dataset.step) === index) button.setAttribute('aria-current', 'step');
      else button.removeAttribute('aria-current');
    });
    selectPattern([3, 1, 2, 0][index]);
  }
  async function finish(action) {
    if (busy) return;
    if (action === 'save' && !valid()) {
      message('Check the lamp balance and experimental values before saving.', 'error');
      document.querySelector('#workspace input:invalid').reportValidity();
      return;
    }
    busy = true; active = false; dirty = false; clearTimeout(debounce);
    el('workspace').disabled = true;
    const values = profile();
    try {
      if (inFlight) await inFlight.catch(() => {});
      await post(action === 'save' ? {action, profile:JSON.stringify(values)} : {action:'stop'});
      if (action === 'save') { saved = values; enabled = true; }
      if (action === 'cancel') loadProfile(saved);
      comparing = false;
      message(action === 'save' ? 'Calibration saved. Normal operation restored.' :
        action === 'cancel' ? 'Draft discarded. Saved settings restored.' : 'Test stopped. Normal operation restored.');
    } catch (error) { message(error.message + ' Your draft is still on this page.', 'error'); }
    finally { busy = false; el('workspace').disabled = false; updateStatus(); }
  }
  document.querySelectorAll('[data-step]').forEach(b => b.onclick = () => step(Number(b.dataset.step)));
  document.querySelectorAll('[data-next]').forEach(b => b.onclick = () => step(Number(b.dataset.next)));
  document.querySelectorAll('[data-pattern]').forEach(b => b.onclick = () => selectPattern(Number(b.dataset.pattern), true));
  document.querySelectorAll('[data-color]').forEach(b => b.onclick = () => { color = b.dataset.color; selectPattern(0,true); });
  document.querySelectorAll('[data-level]').forEach(b => b.onclick = () => { el('test-level').value = b.dataset.level; refresh(); });
  for (const i of document.querySelectorAll('#workspace input, #fadeMs')) {
    i.oninput = (i.id === 'test-level' || i.id === 'balance' || i.id === 'low') ? refresh : edit;
  }
  el('preview').onclick = () => { active = true; refresh(); };
  el('stop').onclick = () => finish('stop');
  el('cancel').onclick = () => finish('cancel');
  el('save').onclick = () => finish('save');
  el('saved').onclick = () => { comparing = true; active = true; refresh(); };
  el('draft').onclick = () => { comparing = false; active = true; refresh(); };
  el('ramp').onclick = () => selectPattern(8,true);
  el('dark-start').onclick = () => { low = true; el('low').value = 0; active = true; refresh(); };
  el('minus').onclick = () => { el('low').stepDown(); refresh(); };
  el('plus').onclick = () => { el('low').stepUp(); refresh(); };
  el('record').onclick = () => { onsets[pattern-3].value = el('low').value; edit(); };
  el('dark-stop').onclick = () => { low = false; refresh(); };
  el('clear-levels').onclick = () => { onsets.forEach(i => i.value = 0); el('compensate').checked = false; edit(); };
  el('identity').onclick = () => { matrix.forEach((i,n) => i.value = identity[n]); el('matrixEnabled').checked = false; edit(); };
  setInterval(() => { if (active && !busy) { dirty = true; flushPreview(); } }, 4000);
  window.addEventListener('pagehide', () => {
    if (active) { active = false; navigator.sendBeacon(endpoint, new URLSearchParams({action:'stop'})); }
  });
  (async () => {
    try {
      const response = await fetch(endpoint);
      if (!response.ok) throw new Error('Could not load calibration (' + response.status + ')');
      const data = await response.json();
      if (!data.supported) throw new Error('Select Analog RGBCCT in Device settings, save, then reopen this guide.');
      el('device-name').textContent = data.deviceName + ' / AN-PENTA-PLUS';
      saved = data.profile; enabled = data.enabled;
      loadProfile(saved); updateStatus();
      el('workspace').disabled = false;
      message('Ready. Start a test when you are beside this lamp.');
    } catch (error) { message(error.message, 'error'); }
  })();
})();
