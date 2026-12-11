'use strict';
const api = window.petSettings;
const fields = document.querySelector('#settings-fields');
const status = document.querySelector('#save-status');
const through = document.querySelector('#click-through');
const makeSwitch = (el, key) => {
  const sw = new window.LixingComponents.Switch(el, {
    checked: false,
    onChange: nextChecked => {
      if (!ready || isOutstanding(key)) {
        sw.setChecked(Boolean(committed?.[key]));
        return;
      }
      sw.setChecked(Boolean(committed?.[key]));
      stageValue(key, nextChecked);
      flushStaged();
    }
  });
  return { el, sw };
};
const throughCtrl = makeSwitch(through, 'clickThrough');
const throughSwitch = throughCtrl.sw;
const audioCtrl = makeSwitch(document.querySelector('#audio-enabled'), 'audioEnabled');
const startupCtrl = makeSwitch(document.querySelector('#launch-startup'), 'launchOnStartup');
const recoverButton = document.querySelector('#recover');
const doneButton = document.querySelector('#done');
const keys = ['opacity', 'size', 'clickThrough', 'playbackRate', 'audioEnabled', 'launchOnStartup'];
const numeric = {
  opacity: { min: 0, max: 100, name: '不透明度', suffix: '%' },
  size: { min: 96, max: 2048, name: '大小', suffix: ' px' },
  playbackRate: { min: .5, max: 2, step: .05, name: '整体速度', suffix: '×' }
};
for (const [key, item] of Object.entries(numeric)) {
  item.range = document.querySelector(`#${key}-range`);
  item.input = document.querySelector(`#${key}-number`);
  item.output = document.querySelector(`#${key}-output`);
  item.error = document.querySelector(`#${key}-error`);
}
const theme = matchMedia('(prefers-color-scheme: dark)');
const syncTheme = () => { document.documentElement.dataset.theme = theme.matches ? 'dark' : 'light'; };
syncTheme();
theme.addEventListener('change', syncTheme);

let model = null, committed = null, ready = false, disposed = false;
let closing = false, recovering = false, running = false, active = null;
let flushTimer = null, operationError = '', unsubscribe = null, unsubscribeClose = null, earlyChange = null;
const versions = { opacity: 0, size: 0, clickThrough: 0, playbackRate: 0, audioEnabled: 0, launchOnStartup: 0 };
const staged = new Map(), failed = new Map(), errors = new Map(), rangeActive = new Set();
const queue = [];
const owns = (object, key) => Object.prototype.hasOwnProperty.call(object, key);

function normalized(value) {
  if (!value || !Number.isInteger(value.size) || value.size < 96 || value.size > 2048 ||
      !Number.isInteger(value.opacity) || value.opacity < 0 || value.opacity > 100 ||
      typeof value.clickThrough !== 'boolean' || !Number.isFinite(value.playbackRate) || value.playbackRate < .5 || value.playbackRate > 2 ||
      Math.abs(value.playbackRate*20-Math.round(value.playbackRate*20))>1e-7) throw new Error('宿主返回的设置不完整');
  return { size: value.size, opacity: value.opacity, clickThrough: value.clickThrough, playbackRate: value.playbackRate,
    audioEnabled: owns(value, 'audioEnabled') ? Boolean(value.audioEnabled) : true,
    launchOnStartup: owns(value, 'launchOnStartup') ? Boolean(value.launchOnStartup) : false,
    sizeMin: 96, sizeMax: 2048 };
}
function isOutstanding(key, acknowledgement = null) {
  return staged.has(key) || queue.some(op => op.kind === 'update' && owns(op.patch, key)) ||
    (active && active !== acknowledgement && active.kind === 'update' && owns(active.patch, key));
}
function paintField(key, value, replaceText = false) {
  model[key] = value;
  if (key === 'clickThrough' || key === 'audioEnabled' || key === 'launchOnStartup') return;
  const item = numeric[key];
  const formatted=key==='playbackRate'?value.toFixed(2):String(value);
  item.range.value = String(value);
  item.range.setAttribute('aria-valuetext', formatted + item.suffix);
  item.output.value = formatted + item.suffix;
  if (replaceText || (document.activeElement !== item.input && !errors.has(key))) item.input.value = formatted;
}
function fieldError(key, message) {
  const item = numeric[key];
  if (message) errors.set(key, message); else errors.delete(key);
  item.error.textContent = message || '';
  item.input.setAttribute('aria-invalid', message ? 'true' : 'false');
}
function acceptRemote(value, acknowledgement = null, forceKeys = []) {
  const next = normalized(value);
  committed = next;
  if (!ready) { earlyChange = next; return; }
  for (const key of keys) {
    if (forceKeys.includes(key)) {
      if (numeric[key]) fieldError(key, '');
      failed.delete(key);
      paintField(key, next[key], true);
      continue;
    }
    if (isOutstanding(key, acknowledgement) || recovering || rangeActive.has(key) || errors.has(key) || failed.has(key)) continue;
    if (acknowledgement && acknowledgement.kind === 'update' && owns(acknowledgement.patch, key) &&
        versions[key] !== acknowledgement.versions[key]) continue;
    paintField(key, next[key]);
  }
}
function paintStatus() {
  fields.disabled = !ready || recovering || closing;
  for (const [k, ctrl] of [['clickThrough', throughCtrl], ['audioEnabled', audioCtrl], ['launchOnStartup', startupCtrl]]) {
    const busy = Boolean(isOutstanding(k));
    ctrl.sw.setChecked(Boolean(committed?.[k]));
    ctrl.el.setAttribute('aria-busy', String(busy));
    ctrl.el.setAttribute('aria-disabled', String(busy));
  }
  recoverButton.disabled = !ready || recovering || closing;
  doneButton.disabled = closing || recovering;
  recoverButton.textContent = recovering ? '正在恢复…' : '恢复可操作';
  recoverButton.setAttribute('aria-busy', recovering ? 'true' : 'false');
  doneButton.textContent = closing ? '正在保存…' : '完成';
  doneButton.setAttribute('aria-busy', closing ? 'true' : 'false');
  let message, isError = false;
  if (!ready) message = operationError || '正在读取设置…';
  else if (recovering) message = '正在恢复桌宠的位置与操作…';
  else if (errors.size) { message = '请修正标出的数值。'; isError = true; }
  else if (failed.size || operationError) { message = operationError || '保存未完成，点“完成”可重试。'; isError = true; }
  else if (running || queue.length || staged.size || closing) message = '正在保存…';
  else message = '已自动保存';
  if (!ready && operationError) isError = true;
  if (status.textContent !== message) status.textContent = message;
  status.dataset.error = String(isError);
}
function discardUnsent(key) {
  staged.delete(key);
  for (let index = queue.length - 1; index >= 0; index--) {
    const op = queue[index];
    if (op.kind !== 'update' || !owns(op.patch, key)) continue;
    delete op.patch[key]; delete op.versions[key];
    if (!Object.keys(op.patch).length) queue.splice(index, 1);
  }
}
function stageValue(key, value, replaceText = false) {
  if (!ready || recovering || closing || disposed) return;
  const hadError = errors.has(key);
  if (numeric[key]) fieldError(key, '');
  if (!hadError && model[key] === value && !failed.has(key) &&
      (isOutstanding(key) || committed[key] === value)) {
    if (replaceText) paintField(key, value, true);
    return;
  }
  versions[key]++;
  discardUnsent(key); failed.delete(key); operationError = '';
  paintField(key, value, replaceText);
  staged.set(key, { value, version: versions[key] });
  // 固定120ms窗口内合并最新值；连续拖动也会持续预览，不等到松手才保存。
  if (flushTimer === null) flushTimer = setTimeout(flushStaged, 120);
  paintStatus();
}
function readNumber(key) {
  if (!ready || recovering || closing || disposed) return true;
  const item = numeric[key], raw = item.input.value.trim();
  let message = '';
  if (!raw) message = `请输入${item.name}。`;
  else if (item.step ? (!/^[+-]?(?:\d+(?:\.\d*)?|\.\d+)$/.test(raw)||!Number.isFinite(Number(raw))) : (!/^[+-]?\d+$/.test(raw)||!Number.isSafeInteger(Number(raw)))) message = item.step ? '请输入有效倍速。' : '请输入整数。';
  else if (Number(raw) < item.min || Number(raw) > item.max) message = item.step ? `请输入 ${item.min}–${item.max} 之间的倍速。` : `请输入 ${item.min}–${item.max} 之间的整数。`;
  else if (item.step && Math.abs(Number(raw)/item.step-Math.round(Number(raw)/item.step))>1e-7) message = '请按0.05倍调整，例如1.00、1.25、1.50。';
  if (message) {
    versions[key]++; discardUnsent(key); failed.delete(key);
    fieldError(key, message); paintStatus(); return false;
  }
  stageValue(key, item.step?Number((Math.round(Number(raw)/item.step)*item.step).toFixed(2)):Number(raw));
  return true;
}
function flushStaged() {
  clearTimeout(flushTimer); flushTimer = null;
  if (staged.size) {
    const op = { kind: 'update', patch: {}, versions: {} };
    for (const [key, entry] of staged) { op.patch[key] = entry.value; op.versions[key] = entry.version; }
    staged.clear(); queue.push(op);
  }
  void drain();
}
async function drain() {
  if (running || disposed) return;
  running = true; paintStatus();
  try {
    while (queue.length && !disposed) {
      const op = queue.shift(); active = op;
      if (op.kind === 'close') {
        if (failed.size || errors.size) { closing = false; paintStatus(); continue; }
        api.close(); continue;
      }
      try {
        if (op.kind === 'recover') {
          const next = await api.recover();
          if (disposed) return;
          recovering = false; operationError = '';
          acceptRemote(next, op, ['opacity', 'clickThrough']);
        } else {
          const next = await api.update(op.patch);
          if (disposed) return;
          for (const key of Object.keys(op.patch)) {
            if (versions[key] === op.versions[key]) failed.delete(key);
          }
          acceptRemote(next, op);
          if (!failed.size) operationError = '';
        }
      } catch (error) {
        if (disposed) return;
        if (op.kind === 'recover') {
          recovering = false; operationError = '恢复未完成：' + error.message;
        } else {
          for (const key of Object.keys(op.patch)) {
            if (versions[key] === op.versions[key]) failed.set(key, { value: op.patch[key], version: op.versions[key] });
          }
          if (failed.size) operationError = '保存未完成，点“完成”可重试：' + error.message;
        }
      } finally { active = null; paintStatus(); }
    }
  } finally { active = null; running = false; paintStatus(); }
}
function retryFailed() {
  if (!failed.size) return;
  for (const [key, entry] of failed) {
    if (!errors.has(key) && versions[key] === entry.version) staged.set(key, entry);
  }
}
function finish() {
  if (closing || recovering) return;
  if (!ready) { api.close(); return; }
  let invalidKey=null;
  for(const key of Object.keys(numeric))if(!readNumber(key)&&invalidKey===null)invalidKey=key;
  if(invalidKey!==null){numeric[invalidKey].input.focus();return;}
  retryFailed(); closing = true; flushStaged(); queue.push({ kind: 'close' });
  void drain(); paintStatus();
}
function recover() {
  if (!ready || recovering || closing) return;
  recovering = true; operationError = '';
  // 已输入的合法设置先保存；恢复只覆盖不透明度/穿透。
  flushStaged(); queue.push({ kind: 'recover' }); void drain(); paintStatus();
}

for (const [key, item] of Object.entries(numeric)) {
  item.range.addEventListener('pointerdown', () => rangeActive.add(key));
  item.range.addEventListener('input', () => stageValue(key, Number(item.range.value), true));
  item.range.addEventListener('change', () => { rangeActive.delete(key); flushStaged(); });
  item.range.addEventListener('blur', () => { rangeActive.delete(key); flushStaged(); });
  item.input.addEventListener('input', event => { if (!event.isComposing) readNumber(key); });
  item.input.addEventListener('compositionend', () => readNumber(key));
  item.input.addEventListener('blur', () => { readNumber(key); flushStaged(); });
  item.input.addEventListener('keydown', event => {
    if (event.key === 'Enter' && !event.isComposing) { event.preventDefault(); finish(); }
  });
}
window.addEventListener('pointerup', () => { rangeActive.clear(); flushStaged(); });
window.addEventListener('pointercancel', () => { rangeActive.clear(); flushStaged(); });
document.querySelector('#source-speed').addEventListener('click',()=>{stageValue('playbackRate',1,true);flushStaged();});
recoverButton.addEventListener('click', recover);
doneButton.addEventListener('click', finish);
document.querySelector('#settings-form').addEventListener('submit', event => { event.preventDefault(); finish(); });
window.addEventListener('beforeunload', () => { flushStaged(); });
window.addEventListener('unload', () => {
  disposed = true; clearTimeout(flushTimer); throughSwitch.destroy(); audioCtrl.sw.destroy(); startupCtrl.sw.destroy(); unsubscribe?.(); unsubscribeClose?.(); theme.removeEventListener('change', syncTheme);
});
async function boot() {
  unsubscribeClose = api.onCloseRequest(finish);
  unsubscribe = api.onChange(value => {
    try { acceptRemote(value); if (ready) paintStatus(); }
    catch (error) { operationError = error.message; paintStatus(); }
  });
  const initial = normalized(await api.initial());
  model = { ...(earlyChange || initial) }; committed = { ...model }; ready = true;
  for (const key of keys) paintField(key, model[key], true);
  paintStatus();
  api.ready();
}
boot().catch(error => { operationError = '设置暂时无法读取：' + error.message; paintStatus(); if(api)api.failed(operationError); });
