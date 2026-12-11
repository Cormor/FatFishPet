/* Generated from definitions.json sha256=4cc996149b0c55b79099fccb8345bcba9979b485ec976af18c65d6b80dde3eeb and src/web/runtime.js */
(() => {
"use strict";
const componentVersion = "0.3.0";
const componentDigest = "4cc996149b0c55b79099fccb8345bcba9979b485ec976af18c65d6b80dde3eeb";
const componentDefinitions = {"schema":1,"designVersion":"3.0.0","focus":{"width":3,"offset":3,"role":"focus","selectedRole":"focusOnSelection"},"components":{"C01":{"parts":["bar","title","minimize","maximize","restore","close"],"geometry":{"height":"target.default","buttonWidth":"space.12","titleInset":"space.4","icon":"icon.min"},"states":{"default":{"fill":"surface","edge":"border","text":"text"},"inactive":{"text":"textMuted"},"closeHover":{"fill":"danger","text":"onDanger"}},"interaction":{"effect":"requestWindowCommand","keys":{"activate":["Enter","Space"]},"hostOwnsWindowState":true,"dragRegionExcludesCommands":true},"motion":{"bar":"instant"}},"C02":{"parts":["icon","label"],"geometry":{"height":"target.default","radius":"radius.md","border":1,"paddingInline":"space.4","paddingBlock":"space.2","gap":"space.2","icon":"icon.default","persistentEdge":3,"underlineOffsetEm":0.16,"pressedInset":1},"states":{"default":{"fill":"surface","text":"text","edge":"borderControl","hover":"controlHover","pressed":"controlPressed","focus":"focus"},"disabled":{"fill":"disabledFill","text":"disabledText","edge":"disabledEdge"}},"interaction":{"keys":{"activate":["Enter","Space"]},"effect":"invokeOnce","toggleEffect":"requestOppositeOnce","statePriority":["disabled","pressed","hover","default"],"focusIndependent":true},"variants":{"primary":{"fill":"accentFill","text":"onAccentFill","edge":"accentEdge","hover":"primaryHover","pressed":"primaryPressed","focus":"onAccentFill"},"quiet":{"fill":"transparent","text":"text","edge":"transparent","hover":"controlHover","pressed":"controlPressed","focus":"focus"},"danger":{"fill":"surface","text":"danger","edge":"danger","hover":"controlHover","pressed":"controlPressed","pointerFill":"danger","pointerText":"onDanger","focus":"focus"},"selected":{"fill":"selection","text":"onSelection","edge":"accentEdge","hover":"selectionHover","pressed":"selectionPressed","focus":"focusOnSelection"}},"motion":{"icon":"instant"}},"C03":{"parts":["indicator","label","content"],"geometry":{"height":"target.default","radius":"radius.md","border":1,"paddingInline":"space.3","paddingBlock":"space.2","gap":"space.2","indicator":"icon.min"},"states":{"default":{"fill":"surface","text":"text","edge":"borderControl","hover":"controlHover","pressed":"controlPressed","focus":"focus"},"disabled":{"fill":"disabledFill","text":"disabledText","edge":"disabledEdge"}},"interaction":{"keys":{"activate":["Enter","Space"]},"effect":"toggleExpanded","focusOnClose":"trigger"},"motion":{"indicator":"control","content":"panel"}},"C04":{"parts":["trigger","indicator","sidebar"],"geometry":{"width":"target.default","height":88,"padding":"space.2","radius":"radius.md","border":1,"indicator":"icon.min"},"states":{"default":{"fill":"surface","edge":"borderControl","text":"text"}},"interaction":{"effect":"toggleSidebar","keys":{"activate":["Enter","Space"]},"focusOnClose":"trigger","sides":["left","right"]},"motion":{"indicator":"control","sidebar":"panel"}},"C05":{"parts":["label","input","hint","error"],"geometry":{"height":"target.default","radius":"radius.md","border":1,"paddingInline":"space.3","paddingBlock":"space.2","gap":"space.2"},"states":{"default":{"fill":"surface","text":"text","edge":"borderControl","hover":"controlHover","pressed":"controlPressed","focus":"focus"},"invalid":{"edge":"danger"},"disabled":{"fill":"disabledFill","text":"disabledText","edge":"disabledEdge"}},"interaction":{"effect":"editText","preserveDraft":true},"motion":{"label":"instant"}},"C06":{"parts":["label","select","indicator","optionGroup"],"geometry":{"height":"target.default","paddingInline":"space.3","paddingBlock":"space.2","gap":"space.2","indicator":"icon.min","endInset":36,"radius":"radius.md","border":1},"states":{"default":{"fill":"surface","edge":"borderControl","text":"text"}},"interaction":{"effect":"selectNativeOption","nativeKeyboard":true,"preserveCancel":true},"motion":{"label":"instant"}},"C07":{"parts":["label","track","thumb","value"],"geometry":{"height":"target.default","track":"space.1","thumb":"icon.default","thumbBorder":2,"compactHeight":32,"touchHeight":"target.comfortable"},"states":{"default":{"track":"borderControl","thumb":"surfaceRaised","thumbEdge":"accentEdge"},"hover":{"thumb":"controlHover"},"pressed":{"thumb":"controlPressed"},"disabled":{"track":"disabledEdge","thumb":"disabledFill"}},"interaction":{"keys":{"step":["ArrowLeft","ArrowRight","ArrowUp","ArrowDown"],"boundary":["Home","End"]},"effect":"updateValueDirectly"},"motion":{"label":"instant"}},"C08":{"parts":["edge","icon","message","action"],"geometry":{"radius":"radius.md","border":1,"toneEdge":3,"paddingInline":"space.3","paddingBlock":"space.2","gap":"space.2"},"states":{"info":{"edge":"info"},"success":{"edge":"success"},"warning":{"edge":"warning"},"danger":{"edge":"danger"},"default":{"fill":"surface","text":"text","border":"border"}},"motion":{"edge":"instant"}},"C09":{"parts":["currentMark","icon","label"],"geometry":{"height":"target.default","radius":"radius.md","border":1,"paddingInline":"space.3","paddingBlock":"space.2","gap":"space.1","contentGap":"space.2","marker":3,"icon":"icon.default"},"states":{"default":{"fill":"transparent","text":"text","edge":"transparent","hover":"controlHover","pressed":"controlPressed","focus":"focus"},"current":{"fill":"selection","text":"onSelection","edge":"transparent","hover":"selectionHover","pressed":"selectionPressed","focus":"focusOnSelection","marker":"onSelection"},"disabled":{"fill":"disabledFill","text":"disabledText","edge":"disabledEdge","marker":"disabledText"}},"interaction":{"keys":{"activate":["Enter","Space"]},"effect":"navigate","currentSeparateFromFocus":true},"motion":{"currentMark":"instant"}},"C10":{"parts":["title","content","actions","popover"],"geometry":{"radius":"radius.lg","border":1,"padding":"space.4"},"states":{"default":{"fill":"surface","text":"text","edge":"border"},"raised":{"fill":"surfaceRaised","text":"text","edge":"border"}},"motion":{"popover":"panel"}},"C11":{"parts":["icon","label","focusRing"],"geometry":{"icon":"icon.default","indicator":"icon.min","height":"target.default","focusWidth":3,"focusOffset":3},"states":{"focus":{"edge":"focus"}},"interaction":{"effect":"exposeOneNamedAction","keys":{"activate":["Enter","Space"]},"decorativeIconHidden":true},"motion":{"icon":"instant"}},"C12":{"parts":["trigger","value","indicator","popup","option","optionLabel","selectedMark"],"geometry":{"height":"target.default","radius":"radius.md","border":1,"paddingInline":"space.3","paddingBlock":"space.2","gap":"space.2","indicator":"icon.min","popupPadding":"space.2","popupRadius":"radius.lg","visibleRows":6,"anchorGap":"space.1","workMargin":"space.4","innerFocus":2},"states":{"default":{"fill":"surface","text":"text","edge":"borderControl","hover":"controlHover","pressed":"controlPressed","focus":"focus"},"popup":{"fill":"surfaceRaised","edge":"border"},"option":{"fill":"transparent","text":"text","edge":"transparent","hover":"controlHover","pressed":"controlPressed"},"selected":{"fill":"selection","text":"onSelection","edge":"accentEdge","hover":"selectionHover","pressed":"selectionPressed","focus":"focusOnSelection"},"active":{"edge":"focus","fill":"surface"},"selectedActive":{"edge":"focusOnSelection"},"disabled":{"fill":"disabledFill","text":"disabledText","edge":"disabledEdge"}},"interaction":{"keys":{"activate":["Enter","Space"],"open":["ArrowDown","ArrowUp","F4"],"move":["ArrowDown","ArrowUp"],"boundary":["Home","End"],"page":["PageUp","PageDown"],"cancel":["Escape"],"leave":["Tab"]},"prefixMilliseconds":500,"cancelKeepsValue":true,"selectionSeparateFromActivity":true,"skipDisabled":true,"commit":"activeOptionOnce","focusOnCancel":"trigger","focusOnTab":"continueTraversal","triggerPointerEffect":"toggleOnRelease","outsidePressEffect":"dismissAndPassThrough"},"motion":{"indicator":"control","popup":"panel"}},"C13":{"parts":["list","term","value","unit"],"geometry":{"labelEm":0.875,"valueEm":1,"gap":"space.2","rowGap":"space.3"},"states":{"default":{"term":"textMuted","value":"text"}},"interaction":{"effect":"presentKeyValue","preserveZero":true,"wrapLongValues":true},"motion":{"list":"instant"}},"C14":{"parts":["entry","icon","title","description"],"geometry":{"height":"target.default","paddingBlock":"space.3","paddingInline":"space.4","icon":"icon.default","indicator":"icon.min","radius":"radius.md","border":1},"states":{"default":{"fill":"surface","edge":"borderControl","text":"text"}},"interaction":{"effect":"navigateOrInvoke","keys":{"activate":["Enter","Space"]},"secondaryActionOutside":true},"motion":{"entry":"instant"}},"C15":{"parts":["heading","title","description","actions"],"geometry":{"title":24,"description":14,"gap":"space.2","actionGap":"space.4","bodyGap":"space.6"},"states":{"default":{"title":"text","description":"textMuted"}},"interaction":{"effect":"identifyPage","wrapActions":true},"motion":{"heading":"instant"}},"C16":{"parts":["form","status","submit","revert"],"geometry":{"gap":"space.2","editorGap":"space.4","height":"target.default"},"states":{"default":{"text":"text"},"error":{"text":"danger"},"pending":{"text":"textMuted"}},"interaction":{"effect":"submitOrRevertDraft","keys":{"activate":["Enter","Space"]},"preventDuplicateSubmit":true,"preserveFailedDraft":true},"motion":{"form":"instant"}},"C17":{"parts":["trigger","menu","item","separator"],"geometry":{"height":"target.default","paddingInline":"space.3","panelPadding":"space.2","panelRadius":"radius.lg"},"states":{"default":{"fill":"surface","text":"text","edge":"border"},"disabled":{"fill":"disabledFill","text":"disabledText","edge":"disabledEdge"}},"interaction":{"keys":{"move":["ArrowUp","ArrowDown"],"activate":["Enter","Space"],"cancel":["Escape"],"submenus":["ArrowLeft","ArrowRight"]},"focusOnCancel":"trigger","nativeMenu":true},"motion":{"menu":"panel"}},"C18":{"parts":["mark","label"],"geometry":{"height":"target.default","marker":18,"markerRadius":"radius.sm","gap":"space.2"},"states":{"default":{"fill":"surface","edge":"borderControl","text":"text"},"selected":{"fill":"choiceFill","edge":"accentEdge","mark":"onChoiceFill"},"mixed":{"fill":"choiceFill","edge":"accentEdge","mark":"onChoiceFill"},"disabled":{"fill":"disabledFill","text":"disabledText","edge":"disabledEdge"}},"interaction":{"keys":{"toggle":["Space"]},"effect":"toggleChecked"},"motion":{"mark":"control"}},"C19":{"parts":["label","track","knob"],"geometry":{"height":"target.default","trackWidthEm":2.25,"trackHeightEm":1.25,"knobEm":0.75,"border":1,"radius":"radius.pill"},"states":{"default":{"edge":"borderControl","knob":"text"},"on":{"edge":"accentEdge","fill":"choiceFill","knob":"onChoiceFill"},"disabled":{"fill":"disabledFill","text":"disabledText","edge":"disabledEdge"}},"interaction":{"keys":{"toggle":["Enter","Space"]},"effect":"toggleChecked","appliesImmediately":true},"motion":{"knob":"control"}},"C20":{"parts":["mark","label"],"geometry":{"height":"target.default","radius":"radius.md","border":1,"paddingInline":"space.3","paddingBlock":"space.2","gap":"space.2","mark":18,"dot":10,"focusOffset":2},"states":{"default":{"fill":"transparent","text":"text","edge":"borderControl","hover":"controlHover","pressed":"controlPressed","focus":"focus","markFill":"surface","markEdge":"borderControl"},"selected":{"fill":"selection","text":"onSelection","edge":"accentEdge","hover":"selectionHover","pressed":"selectionPressed","focus":"focusOnSelection","markFill":"surface","markEdge":"accentEdge","dotFill":"choiceFill","dotEdge":"onChoiceFill"},"disabled":{"fill":"disabledFill","text":"disabledText","edge":"disabledEdge","markFill":"disabledFill","markEdge":"disabledEdge","dotFill":"disabledText","dotEdge":"disabledText"}},"interaction":{"keys":{"move":["ArrowLeft","ArrowRight","ArrowUp","ArrowDown"],"activate":["Enter","Space"]},"effect":"selectValue"},"motion":{"mark":"control"}},"C21":{"parts":["label","editor","suggestionTrigger","hint","error","popup"],"geometry":{"height":"target.default","radius":"radius.md","border":1,"paddingInline":"space.3","paddingBlock":"space.2","gap":"space.2","triggerWidth":"target.default"},"states":{"default":{"fill":"surface","text":"text","edge":"borderControl","hover":"controlHover","pressed":"controlPressed","focus":"focus"},"invalid":{"edge":"danger"},"disabled":{"fill":"disabledFill","text":"disabledText","edge":"disabledEdge"}},"interaction":{"keys":{"open":["F4","ArrowDown","ArrowUp"],"commit":["Enter"],"restore":["Escape"]},"popup":"C12","preserveDraftUntilCommit":true},"motion":{"popup":"panel"}},"C22":{"parts":["label","field","swatch","popup","day"],"geometry":{"height":"target.default","paddingInline":"space.3","radius":"radius.md","border":1,"swatchWidth":80},"states":{"default":{"fill":"surface","edge":"borderControl","text":"text"},"selected":{"fill":"selection","text":"onSelection","edge":"accentEdge"}},"interaction":{"effect":"chooseDateTimeOrColor","keys":{"grid":["ArrowLeft","ArrowRight","ArrowUp","ArrowDown"],"cancel":["Escape"]},"preserveValueOnCancel":true,"distinguishTodayAndSelection":true},"motion":{"label":"instant"}},"C23":{"parts":["label","editor","decrement","increment","unit","error"],"geometry":{"height":"target.default","gap":"space.2","paddingInline":"space.3","radius":"radius.md","border":1},"states":{"default":{"fill":"surface","edge":"borderControl","text":"text"},"invalid":{"edge":"danger"},"disabled":{"fill":"disabledFill","edge":"disabledEdge","text":"disabledText"}},"interaction":{"effect":"stepBoundedNumber","keys":{"step":["ArrowUp","ArrowDown"],"activate":["Enter","Space"]},"preserveInvalidDraft":true,"repeatOnHold":true},"motion":{"label":"instant"}},"C24":{"parts":["zone","picker","files","remove","status"],"geometry":{"height":"target.default","padding":"space.4","radius":"radius.lg","border":1},"states":{"default":{"fill":"surface","edge":"border","text":"text"},"dragOver":{"fill":"selection","edge":"accentEdge","text":"onSelection"}},"interaction":{"effect":"receiveFiles","keys":{"activate":["Enter","Space"]},"nativePicker":true,"acceptIsHint":true},"motion":{"zone":"instant"}},"C25":{"parts":["tab","label","selectedMark","panel"],"geometry":{"height":"target.default","radius":"radius.md","border":1,"paddingInline":"space.3","paddingBlock":"space.2","gap":"space.1","selectedEdge":3,"panelGap":"space.3"},"states":{"default":{"fill":"transparent","text":"text"},"selected":{"edge":"accentEdge","text":"text"},"disabled":{"fill":"disabledFill","text":"disabledText","edge":"disabledEdge"}},"interaction":{"keys":{"move":["ArrowLeft","ArrowRight","ArrowUp","ArrowDown"],"boundary":["Home","End"],"activate":["Enter","Space"]},"effect":"selectPanel","focusIndependent":true},"motion":{"selectedMark":"control"}},"C26":{"parts":["navigation","list","link","current","separator"],"geometry":{"height":"target.default","gap":"space.2","radius":"radius.md"},"states":{"default":{"text":"link"},"current":{"text":"text"}},"interaction":{"effect":"navigatePathOrPage","keys":{"navigate":["Enter"]},"current":"page"},"motion":{"navigation":"instant"}},"C27":{"parts":["tree","item","branch","indicator","summary","content"],"geometry":{"height":"target.default","indent":"space.4","paddingInline":"space.3","paddingBlock":"space.2","indicator":"icon.min","radius":"radius.md","border":1},"states":{"default":{"text":"text","edge":"transparent"},"selected":{"fill":"selection","text":"onSelection","edge":"accentEdge"}},"interaction":{"effect":"browseHierarchy","keys":{"move":["ArrowUp","ArrowDown"],"boundary":["Home","End"],"branch":["ArrowLeft","ArrowRight"],"activate":["Enter","Space"]},"focusIndependent":true,"accordion":{"single":true,"scrollOnExpand":"nearest"}},"motion":{"indicator":"control","branch":"panel","content":"panel"}},"C28":{"parts":["collection","item","title","details","actions"],"geometry":{"gap":"space.3","cardMinWidth":240,"padding":"space.4","radius":"radius.lg","border":1},"states":{"default":{"fill":"surface","edge":"border","text":"text"}},"interaction":{"effect":"browseCollection","linkAndActionsSeparate":true,"reflowToSingleColumn":true},"motion":{"collection":"instant"}},"C29":{"parts":["scrim","panel","title","content","actions"],"geometry":{"maxWidth":480,"workMargin":"space.4","padding":"space.6","radius":"radius.lg","border":1},"states":{"default":{"fill":"surfaceRaised","edge":"border","text":"text"},"modal":{"fill":"scrim"}},"interaction":{"effect":"resolveOrDismiss","keys":{"traverse":["Tab"],"cancel":["Escape"]},"trapModalFocus":true,"restoreFocus":true,"drawerSides":["right","bottom"]},"motion":{"panel":"panel","scrim":"panel"}},"C30":{"parts":["trigger","tooltip"],"geometry":{"maxWidth":256,"gap":8,"paddingBlock":"space.1","paddingInline":"space.2","radius":"radius.sm","border":1},"states":{"default":{"fill":"surfaceRaised","edge":"border","text":"text"}},"interaction":{"effect":"describeTrigger","keys":{"dismiss":["Escape"]},"singleton":true,"hoverDelayMilliseconds":450,"hoverable":true,"focusStaysOnTrigger":true},"motion":{"tooltip":"control"}},"C31":{"parts":["status","message","dismiss"],"geometry":{"radius":"radius.md","border":1,"toneEdge":3,"paddingInline":"space.3","paddingBlock":"space.2","gap":"space.2"},"states":{"info":{"edge":"info"},"success":{"edge":"success"},"warning":{"edge":"warning"},"danger":{"edge":"danger"},"default":{"fill":"surface","text":"text","border":"border"}},"interaction":{"effect":"announceResult","persistentWhenActionRequired":true,"nativeTransientMessage":true},"motion":{"status":"panel"}},"C32":{"parts":["label","track","fill"],"geometry":{"height":"space.2","border":1,"radius":"radius.pill"},"states":{"default":{"track":"dataTrack","fill":"progressFill","edge":"borderControl"}},"interaction":{"effect":"displayTaskProgress","indeterminateWhenTotalUnknown":true},"motion":{"fill":"control"}},"C33":{"parts":["steps","step","number","label"],"geometry":{"numberEm":1.5,"gap":"space.2","stepGap":"space.4","border":1,"radius":"radius.pill"},"states":{"default":{"fill":"surface","edge":"borderControl","text":"text"},"current":{"fill":"selection","text":"onSelection","edge":"accentEdge"}},"interaction":{"effect":"indicateOrNavigateStep","current":"step","focusNewStep":true},"motion":{"steps":"instant"}},"C34":{"parts":["heading","row","cell"],"geometry":{"paddingInline":"space.3","paddingBlock":"space.2","divider":1,"hoverEdge":1,"pressedEdge":2,"focusInset":3,"markerInset":7,"marker":3,"markerGap":"space.2"},"states":{"default":{"fill":"surface","text":"text","divider":"border","hover":"controlHover","pressed":"controlPressed","interactionEdge":"borderControl","focus":"focus","pressedFocus":"accentEdge"},"heading":{"fill":"surfaceRaised","text":"text"},"selected":{"fill":"selection","text":"onSelection","edge":"accentEdge","hover":"selectionHover","pressed":"selectionPressed","focus":"focusOnSelection","interactionEdge":"onSelection","marker":"onSelection","pressedFocus":"focusOnSelection"}},"interaction":{"effect":"compareRows","numericAlignment":"end"},"motion":{"heading":"instant"}},"C35":{"parts":["chip","avatar","label","remove"],"geometry":{"paddingBlock":"space.1","paddingInline":"space.2","textEm":0.875,"avatarEm":2,"height":"target.default","border":1,"radius":"radius.pill"},"states":{"default":{"fill":"surfaceRaised","edge":"border","text":"text"}},"interaction":{"effect":"identifyOrRemove","keys":{"activate":["Enter","Space"]},"restoreFocusAfterRemove":true},"motion":{"chip":"instant"}},"C36":{"parts":["divider","scroll","primary","separator","secondary"],"geometry":{"divider":1,"dividerGap":"space.3","gap":"space.2","handle":"target.default","line":2},"states":{"default":{"edge":"borderControl"},"focus":{"edge":"focus"}},"interaction":{"effect":"resizePrimaryPane","keys":{"step":["ArrowLeft","ArrowRight","ArrowUp","ArrowDown"],"boundary":["Home","End"]},"directManipulation":true,"clickAlternative":true},"motion":{"divider":"instant"}},"C37":{"parts":["readout","value","unit","freshness"],"geometry":{"paddingBlock":"space.2","paddingInline":"space.3","gap":"space.1","valueEm":2,"unitEm":0.875,"border":1,"radius":"radius.md"},"states":{"default":{"fill":"surface","edge":"borderControl","text":"text"},"stale":{"text":"textMuted"}},"interaction":{"effect":"displayLiveMeasurement","noFramewiseAnnouncements":true},"motion":{"readout":"instant"}},"C38":{"parts":["label","track","fill","value"],"geometry":{"heightEm":1,"border":1,"radius":"radius.pill"},"states":{"default":{"track":"dataTrack","fill":"meterFill","edge":"borderControl"},"warning":{"fill":"warning"},"danger":{"fill":"danger"}},"interaction":{"effect":"displayMeasuredValue","missingDistinctFromZero":true},"motion":{"label":"instant"}},"C39":{"parts":["list","item","handle","up","down","live"],"geometry":{"gap":"space.2","padding":"space.2","height":"target.default","icon":"icon.default","border":1,"radius":"radius.md","dropEdge":2},"states":{"default":{"fill":"surface","edge":"border","text":"text"},"dropTarget":{"edge":"accentEdge"}},"interaction":{"effect":"moveItemByIdentity","keys":{"move":["ArrowUp","ArrowDown"],"cancel":["Escape"]},"clickAlternative":true,"preserveFocus":true},"motion":{"handle":"instant","item":"panel"}},"C40":{"parts":["dialog","editor","results","command","empty"],"geometry":{"maxWidth":480,"padding":"space.6","gap":"space.2","height":"target.default","radius":"radius.lg","border":1},"states":{"default":{"fill":"surfaceRaised","edge":"border","text":"text"},"active":{"fill":"selection","text":"onSelection","edge":"accentEdge"}},"interaction":{"effect":"filterAndInvokeCommand","keys":{"move":["ArrowUp","ArrowDown"],"boundary":["Home","End"],"execute":["Enter"],"cancel":["Escape"]},"modal":"C29","visibleEntry":true},"motion":{"dialog":"panel"}}}};
const motionTokens = {"model":"damped-spring","spring":{"control":{"mass":1,"stiffness":900,"dampingRatio":1},"panel":{"mass":1,"stiffness":400,"dampingRatio":1},"expressive":{"mass":1,"stiffness":225,"dampingRatio":0.85}},"rest":{"displacement":0.001,"speed":0.001},"reduced":"Set target immediately and clear velocity; react to preference changes during motion"};
function createMotion(view, matchMedia) {
  const module = {exports: {}};
  const {performance} = view;
  const requestAnimationFrame = view.requestAnimationFrame.bind(view);
  const cancelAnimationFrame = view.cancelAnimationFrame.bind(view);
/* Physical spring reference. Time: seconds; x and velocity: consistent units. */
(function (root) {
  'use strict';
  function step(state, target, p, dt) {
    if (![state.x, state.v, target, dt, p.mass, p.stiffness, p.dampingRatio].every(Number.isFinite) ||
        dt < 0 || p.mass <= 0 || p.stiffness <= 0 || p.dampingRatio <= 0) throw new RangeError('Invalid spring state');
    const w = Math.sqrt(p.stiffness / p.mass), z = p.dampingRatio;
    const y = state.x - target, v = state.v;
    let next, velocity;
    if (Math.abs(z - 1) < 1e-8) {
      const e = Math.exp(-w * dt), b = v + w * y;
      next = (y + b * dt) * e;
      velocity = (v - w * b * dt) * e;
    } else if (z < 1) {
      const a = z * w, d = w * Math.sqrt(1 - z * z), e = Math.exp(-a * dt);
      const b = (v + a * y) / d, c = Math.cos(d * dt), s = Math.sin(d * dt);
      next = e * (y * c + b * s);
      velocity = e * ((-a * y + d * b) * c + (-a * b - d * y) * s);
    } else {
      const q = Math.sqrt(z * z - 1), r1 = -w / (z + q), r2 = -w * (z + q);
      const a = (v - r2 * y) / (r1 - r2), b = y - a;
      next = a * Math.exp(r1 * dt) + b * Math.exp(r2 * dt);
      velocity = r1 * a * Math.exp(r1 * dt) + r2 * b * Math.exp(r2 * dt);
    }
    return {x: target + next, v: velocity};
  }
  function animate(p, render, {initial = 0, rest = {displacement: .001, speed: .001}} = {}) {
    // Validate before scheduling; invalid parameters must never leave a live loop.
    step({x: initial, v: 0}, initial, p, 0);
    if (![rest.displacement, rest.speed].every(v => Number.isFinite(v) && v > 0)) throw new RangeError('Invalid rest threshold');
    const media = matchMedia('(prefers-reduced-motion: reduce)');
    let state = {x: initial, v: 0}, target = initial, frame = null, last = performance.now(), disposed = false;
    const paint = () => render(state.x);
    function stop() { if (frame !== null) cancelAnimationFrame(frame); frame = null; }
    function snap() { stop(); state = {x: target, v: 0}; paint(); }
    function advance(now) { state = step(state, target, p, Math.max(0, now - last) / 1000); last = now; }
    function tick(now) {
      frame = null;
      advance(now);
      if (Math.abs(state.x - target) <= rest.displacement && Math.abs(state.v) <= rest.speed) snap();
      else { paint(); frame = requestAnimationFrame(tick); }
    }
    function preference() { if (media.matches) snap(); }
    media.addEventListener('change', preference);
    paint();
    return {
      to(value, releaseVelocity) {
        if (disposed) return;
        if (!Number.isFinite(value) || (releaseVelocity !== undefined && !Number.isFinite(releaseVelocity))) throw new RangeError('Invalid target or velocity');
        const now = performance.now();
        if (frame !== null) advance(now);
        target = value;
        if (releaseVelocity !== undefined) state.v = releaseVelocity;
        last = now;
        if (media.matches) snap();
        else if (frame === null) frame = requestAnimationFrame(tick);
      },
      dispose() { stop(); media.removeEventListener('change', preference); disposed = true; },
      get state() { return {...state}; }
    };
  }
  const api = {step, animate};
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.LixingMotion = api;
})(globalThis);
  return module.exports;
}
// Host adapter for the generated shared component contract.
(() => {
  "use strict";
  const documents = new WeakMap();
  const inputTracked = new WeakSet();
  const reducedDocuments = new WeakSet();
  const contract = componentDefinitions.components.C12;
  const rules = contract.interaction;
  const accordionRules = componentDefinitions.components.C27.interaction.accordion;
  const tooltipContract = componentDefinitions.components.C30;
  function part(name, node) {
    if (!contract.parts.includes(name)) throw new Error(`Unmapped C12 part: ${name}`);
    node.dataset.lxPart = name;
    return node;
  }

  const keyFor = (event) => event.key === " " ? "Space" : event.key;
  const chevron = '<svg class="lx-icon lx-chevron" viewBox="0 0 16 16" aria-hidden="true"><path d="m4 6 4 4 4-4"/></svg>';
  const mark = '<svg class="lx-icon" viewBox="0 0 16 16" aria-hidden="true"><path d="m3 8 3 3 7-7"/></svg>';

  const elements = (root, selector) => [...root.querySelectorAll(selector)];
  const aria = (node, name, value) => node.setAttribute(`aria-${name}`, String(value));
  const disabled = node => node.matches(':disabled,[aria-disabled="true"]');
  const clamp = (value, min, max) => Math.max(min, Math.min(max, value));
  const composing = event => event.isComposing || event.keyCode === 229;
  const focus = node => node?.focus({preventScroll: true});
  function reveal(list, row) {
    const bounds = list.getBoundingClientRect();
    const item = row.getBoundingClientRect();
    if (item.top < bounds.top) list.scrollTop -= bounds.top - item.top;
    else if (item.bottom > bounds.bottom) list.scrollTop += item.bottom - bounds.bottom;
  }
  const focusable = 'a[href],button,input,select,textarea,summary,[tabindex],[contenteditable="true"]';
  const stops = root => elements(root, focusable).filter(node =>
    node.tabIndex >= 0 && !disabled(node) && !node.closest('[hidden],[inert]') && node.getClientRects().length);
  const element = (doc, tag, className = "", text = "") => {
    const node = doc.createElement(tag);
    node.className = className;
    node.textContent = text;
    if (tag === "button") node.type = "button";
    return node;
  };
  let nextId = 0;
  function identify(node, purpose) {
    if (!node.id) {
      do { node.id = `lx-${purpose}-${++nextId}`; } while (node.ownerDocument.getElementById(node.id) && node.ownerDocument.getElementById(node.id) !== node);
    }
    return node.id;
  }
  function name(node, label) {
    if (label) aria(node, "label", label);
  }
  function indicator(node) {
    let icon = node.querySelector(".lx-chevron");
    if (!icon) {
      node.insertAdjacentHTML("afterbegin", chevron);
      icon = node.firstElementChild;
    }
    return icon;
  }

  function trackInput(doc) {
    if (inputTracked.has(doc)) return;
    inputTracked.add(doc);
    const set = value => { doc.documentElement.dataset.lxInput = value; };
    doc.addEventListener("pointerdown", () => {
      set("pointer");
      const state = documents.get(doc);
      state?.pendingTooltip?.close();
      state?.activeTooltip?.close();
    }, true);
    const keys = new Set(["Tab", "ArrowUp", "ArrowDown", "ArrowLeft", "ArrowRight",
      "Home", "End", "PageUp", "PageDown", "Enter", "Space", "F4", "F10"]);
    doc.addEventListener("keydown", event => {
      if (composing(event)) return;
      if (keys.has(keyFor(event))) set("keyboard");
      if (event.key === "Escape") documents.get(doc)?.pendingTooltip?.close();
    }, true);
  }

  function documentState(doc) {
    let state = documents.get(doc);
    if (state) return state;
    trackInput(doc);
    const view = doc.defaultView;
    const media = view.matchMedia("(prefers-reduced-motion: reduce)");
    const preference = new view.EventTarget();
    Object.defineProperty(preference, "matches", {get: () => media.matches || reducedDocuments.has(doc)});
    const notify = () => preference.dispatchEvent(new view.Event("change"));
    const items = new Set();
    const dialogs = [];
    const lifetime = new view.AbortController();
    const listen = (node, type, callback, capture = false) =>
      node.addEventListener(type, callback, {capture, signal: lifetime.signal});
    const owns = (item, target) => item.contains?.(target) ??
      (item.el.contains(target) || item.list.contains(target));
    const owners = target => {
      const chain = new Set();
      for (let point = target, parent; point; point = parent.el) {
        parent = [...items].reverse().find(item => item.opened && !chain.has(item) && owns(item, point));
        if (!parent) break;
        chain.add(parent);
      }
      return chain;
    };
    const outside = event => {
      const chain = owners(event.target);
      for (const item of [...items].reverse()) {
        if (item.opened && !chain.has(item)) item.close(false);
      }
    };
    const position = () => {
      for (const item of items) if (item.opened) item.position();
    };
    listen(doc, "pointerdown", outside);
    listen(doc, "keydown", event => {
      if (event.key !== "Escape" || event.defaultPrevented || composing(event)) return;
      const top = [...items].reverse().find(item => item.opened);
      if (!top) return;
      event.preventDefault();
      top.escape ? top.escape() : top.close();
    });
    listen(view, "resize", position);
    listen(view, "scroll", position, true);
    listen(media, "change", notify);
    state = {
      items, dialogs, modalExit: null, activeTooltip: null, pendingTooltip: null,
      motion: createMotion(view, () => preference), users: 0,
      get input() { return doc.documentElement.dataset.lxInput; },
      get reduced() { return preference.matches; },
      notify,
      raise(item) { items.delete(item); items.add(item); },
      closeChildren(item) {
        for (const child of [...items].reverse()) {
          if (child !== item && child.opened && owners(child.el).has(item)) child.close(false);
        }
      },
      release() {
        if (--state.users) return;
        lifetime.abort();
        documents.delete(doc);
      },
    };
    documents.set(doc, state);
    return state;
  }

  class Control {
    constructor(node) {
      this.doc = node.ownerDocument;
      this.view = this.doc.defaultView;
      this.listeners = new this.view.AbortController();
      this.state = documentState(this.doc);
      this.state.users++;
      this.motions = new Set();
    }
    on(node, type, fn, options) {
      node.addEventListener(type, fn, {...options, signal: this.listeners.signal});
    }
    spring(id, part, initial, paint) {
      const role = componentDefinitions.components[id].motion[part];
      const animation = role === "instant"
        ? {to: paint, dispose() {}}
        : this.state.motion.animate(motionTokens.spring[role], paint, {initial, rest: motionTokens.rest});
      if (role === "instant") paint(initial);
      this.motions.add(animation);
      return animation;
    }
    stop(animation) {
      animation.dispose();
      this.motions.delete(animation);
    }
    destroy() {
      if (this.listeners.signal.aborted) return;
      this.listeners.abort();
      for (const animation of this.motions) animation.dispose();
      this.motions.clear();
      this.state.items.delete(this);
      this.state.release();
    }
  }

  // A departing surface is presentation only: the original becomes unavailable immediately.
  function visualCopy(node) {
    const copy = node.cloneNode(true);
    for (const child of [copy, ...elements(copy, "[id],[name],[autofocus],[required],[form]")]) {
      for (const attr of ["id", "name", "autofocus", "required", "form"]) child.removeAttribute(attr);
    }
    copy.classList.add("lx-exit-visual");
    copy.inert = true;
    aria(copy, "hidden", true);
    copy.hidden = false;
    copy.removeAttribute("popover");
    return copy;
  }

  const exitSheets = new WeakMap();
  const liveStyle = /^(?:animation|transition|view-transition|scroll-timeline|view-timeline)(?:-|$)/;
  const surfacePlacement = /^(?:inset|margin)(?:-|$)|^(?:position|top|right|bottom|left|width|height|inline-size|block-size|opacity|translate|scale)$/;
  const snapshotChanges = (original, copy, placementOwned = false) => {
    const changes = [];
    for (const property of original) {
      if (property.startsWith("--") || property === "pointer-events" || property === "user-select"
        || liveStyle.test(property) || (placementOwned && surfacePlacement.test(property))) continue;
      const value = original.getPropertyValue(property);
      if (value && value !== copy.getPropertyValue(property)) changes.push([property, value]);
    }
    return changes;
  };
  const writeStyles = (style, entries, priority = "") => {
    for (const [property, value] of entries) style.setProperty(property, value, priority);
  };

  function mirrorSurface(source, copy, {visualRoot = copy, generatedRows = false} = {}) {
    // Choice rows are generated by the library and keep their classes and state in the
    // same portal. Only the surface box and scroll need capture on this hot path.
    const originals = generatedRows ? [source] : [source, ...elements(source, "*")];
    const visuals = generatedRows ? [copy] : [copy, ...elements(copy, "*")];
    const doc = source.ownerDocument;
    const view = doc.defaultView;
    const bounds = source.getBoundingClientRect();
    const updates = [];
    const pseudoRules = [];
    for (const [index, node] of originals.entries()) {
      const visual = visuals[index];
      const {top, left, right, bottom, width, height} = node.getBoundingClientRect();
      // IDs and form attributes are intentionally absent on the inert copy. Capture only
      // differences that can affect the visible surface, before writing any of them.
      if (index && !node.getClientRects().length) {
        if (visual.getClientRects().length && view.getComputedStyle(node).display === "none") {
          updates.push({node, visual, styles: [["display", "none"]]});
        }
        continue;
      }
      if (index && width && height && (bottom <= bounds.top || right <= bounds.left
        || top >= bounds.bottom || left >= bounds.right)) continue;
      const originalStyle = view.getComputedStyle(node);
      const copyStyle = view.getComputedStyle(visual);
      const styles = snapshotChanges(originalStyle, copyStyle, index === 0);
      for (const pseudo of ["::before", "::after"]) {
        const originalPseudo = view.getComputedStyle(node, pseudo);
        const copyPseudo = view.getComputedStyle(visual, pseudo);
        if (originalPseudo.content === "none" && copyPseudo.content === "none") continue;
        const changes = snapshotChanges(originalPseudo, copyPseudo);
        if (changes.length) pseudoRules.push({visual, pseudo, changes});
      }
      updates.push({node, visual, styles, top: node.scrollTop, left: node.scrollLeft});
    }
    for (const {node, visual, styles} of updates) {
      writeStyles(visual.style, styles);
      if (node.tagName === "SELECT") {
        for (const [index, option] of [...node.options].entries()) visual.options[index].selected = option.selected;
      } else if (node.tagName === "CANVAS" && node.width && node.height) {
        visual.getContext("2d")?.drawImage(node, 0, 0);
      }
    }
    if (pseudoRules.length && "adoptedStyleSheets" in doc) {
      const sheet = new view.CSSStyleSheet();
      for (const {visual, pseudo, changes} of pseudoRules) {
        visual.dataset.lxExitPseudo ??= String(++nextId);
        const index = sheet.insertRule(`[data-lx-exit-pseudo="${visual.dataset.lxExitPseudo}"]${pseudo} {}`, sheet.cssRules.length);
        writeStyles(sheet.cssRules[index].style, changes, "important");
      }
      doc.adoptedStyleSheets = [...doc.adoptedStyleSheets, sheet];
      exitSheets.set(visualRoot, sheet);
    }
    for (const {visual, top, left} of updates) {
      if (top) visual.scrollTop = top;
      if (left) visual.scrollLeft = left;
    }
  }

  class SurfaceMotion {
    constructor(owner, node, id, part, paint, initial = 0) {
      this.owner = owner;
      this.node = node;
      this.paint = paint;
      this.value = this.target = initial;
      this.animation = owner.spring(id, part, initial, value => {
        this.value = value;
        const shown = this.target ? this.node : this.copy;
        if (shown) paint(shown, clamp(value, 0, 1), value === this.target);
        if (!this.target && value === 0) this.clear();
      });
    }
    show(value, copy) {
      const target = Number(value);
      if (target === this.target) return;
      this.clear();
      this.target = target;
      if (copy) this.copy = copy();
      const shown = value ? this.node : this.copy;
      if (shown) this.paint(shown, clamp(this.value, 0, 1), false);
      this.animation.to(target);
    }
    clear() {
      if (this.copy) {
        const sheet = exitSheets.get(this.copy);
        if (sheet) this.owner.doc.adoptedStyleSheets = this.owner.doc.adoptedStyleSheets.filter(item => item !== sheet);
        this.copy.remove();
      }
      this.copy = null;
    }
    dispose() {
      this.clear();
      this.owner.stop(this.animation);
    }
  }

  function floatMotion(owner, node, id, part, offset = 12) {
    return new SurfaceMotion(owner, node, id, part, (shown, progress, settled) => {
      shown.style.opacity = settled ? "" : String(progress);
      const direction = shown.dataset.lxPlacement === "above" ? 1 : -1;
      shown.style.translate = settled ? "" : `0 ${(1 - progress) * direction * offset}px`;
    });
  }

  function scopeFrom(node, anchor) {
    for (const axis of ["theme", "palette", "a11y", "density"]) {
      const scope = anchor.closest(`[data-${axis}]`);
      if (scope) node.dataset[axis] = scope.dataset[axis];
      else delete node.dataset[axis];
    }
  }

  function place(node, anchor, {gap = 4, margin = 16, width, desiredHeight, side = false} = {}) {
    const view = node.ownerDocument.defaultView;
    const rect = anchor.getBoundingClientRect();
    const viewportWidth = view.document.documentElement.clientWidth || view.innerWidth;
    const viewportHeight = view.document.documentElement.clientHeight || view.innerHeight;
    const availableWidth = Math.max(1, viewportWidth - 2 * margin);
    const availableHeight = Math.max(1, viewportHeight - 2 * margin);
    node.style.setProperty("--lx-floating-width", `${availableWidth}px`);
    node.style.setProperty("--lx-listbox-width", width ? `${Math.min(width, availableWidth)}px` : "");
    node.style.setProperty("--lx-listbox-space", `${availableHeight}px`);
    node.style.setProperty("--lx-floating-space", `${availableHeight}px`);
    const measuredWidth = node.offsetWidth;
    const desired = desiredHeight ?? node.offsetHeight;
    const below = Math.max(0, viewportHeight - rect.bottom - margin - gap);
    const above = Math.max(0, rect.top - margin - gap);
    const upward = !side && below < desired && above > below;
    const space = side ? availableHeight : Math.max(1, Math.min(availableHeight, upward ? above : below));
    const top = side ? rect.top : upward ? rect.top - gap - Math.min(space, desired) : rect.bottom + gap;
    let left = rect.left;
    if (side) left = rect.right + gap + measuredWidth <= viewportWidth - margin ? rect.right + gap : rect.left - gap - measuredWidth;
    else if (view.getComputedStyle(anchor).direction === "rtl") left = rect.right - measuredWidth;
    node.dataset.lxPlacement = upward ? "above" : "below";
    node.style.setProperty("--lx-listbox-space", `${Math.min(space, desired) || 1}px`);
    node.style.setProperty("--lx-floating-space", `${space}px`);
    node.style.left = `${clamp(left, margin, Math.max(margin, viewportWidth - measuredWidth - margin))}px`;
    node.style.top = `${clamp(top, margin, Math.max(margin, viewportHeight - Math.min(space, desired) - margin))}px`;
  }

  function portal(anchor) {
    return anchor.closest("dialog[open]") ?? anchor.ownerDocument.body;
  }

  function exitFloating(owner, node, motion) {
    motion.show(false, owner.state.reduced ? null : () => {
      const copy = visualCopy(node);
      const {width, height} = owner.view.getComputedStyle(node);
      Object.assign(copy.style, {width, height});
      node.after(copy);
      mirrorSurface(node, copy, {generatedRows: owner instanceof Select || owner instanceof Combobox});
      return copy;
    });
    node.hidden = true;
  }

  function cssMetric(style, key) {
    return Number.parseFloat(style.getPropertyValue(`--lx-c12-g-${key}`));
  }

  class Select extends Control {
    constructor(container, {label, options = [], value, onChange}) {
      super(container);
      this.el = container;
      this.onChange = onChange;
      this.active = -1;
      this.opened = false;
      this.composing = false;
      this.prefix = "";
      this.prefixAt = 0;

      this.button = part("trigger", this.doc.createElement("button"));
      this.button.type = "button";
      this.button.className = "lx-combobox";
      this.button.dataset.lxComponent = "C12";
      this.button.setAttribute("role", "combobox");
      name(this.button, label);
      this.button.setAttribute("aria-haspopup", "listbox");
      this.button.setAttribute("aria-expanded", "false");
      this.button.innerHTML = '<span class="lx-combobox__value"></span>' + chevron;
      this.valueNode = part("value", this.button.firstElementChild);
      part("indicator", this.button.lastElementChild);

      this.list = part("popup", this.doc.createElement("div"));
      this.id = identify(this.list, "choice");
      aria(this.button, "controls", this.id);
      this.list.className = "lx-listbox";
      this.list.setAttribute("role", "listbox");
      name(this.list, label);
      this.list.hidden = true;
      this.doc.body.append(this.list);
      this.el.replaceChildren(this.button);
      this.connectLabel(label);
      const arrow = this.button.lastElementChild;
      this.arrow = this.spring("C12", "indicator", 0, value => {
        arrow.style.transform = `rotate(${value * 180}deg)`;
      });
      this.popup = floatMotion(this, this.list, "C12", "popup");

      this.button.onclick = () => this.opened ? this.close() : this.open();
      this.button.onkeydown = event => this.key(event);
      this.button.oncompositionstart = () => {
        this.composing = true;
        this.prefix = "";
      };
      this.button.oncompositionend = event => {
        this.composing = false;
        if (event.data) this.typePrefix(event.data);
      };
      this.list.onpointerdown = event => { if (this.rowIndex(event) !== -1) event.preventDefault(); };
      this.list.onclick = event => {
        const index = this.rowIndex(event);
        if (index !== -1) this.choose(index);
      };
      this.list.onpointermove = event => {
        const index = this.rowIndex(event);
        if (index !== -1 && !this.options[index].disabled && index !== this.active) {
          this.active = index;
          this.renderActivity();
        }
      };
      this.state.items.add(this);
      this.update(options, value);
    }

    connectLabel(label) {
      const field = this.el.closest(".lx-field");
      if (!field) return;
      if (field.tagName === "LABEL" && field.htmlFor && field.htmlFor !== this.el.id) return;
      const labels = elements(field, "label").filter(node => node.closest(".lx-field") === field);
      const title = (field.tagName === "LABEL" ? field : null)
        ?? labels.find(node => node.htmlFor && node.htmlFor === this.el.id)
        ?? labels.find(node => !node.htmlFor && (node.contains(this.el)
          || node.parentElement === field && !node.querySelector(focusable)))
        ?? [...field.children].find(node => node.matches("span:not(.lx-field__hint,.lx-field__error)"));
      if (!title) return;
      this.fieldLabel = title;
      title.setAttribute("data-lx-select-label", "");
      if (!label) {
        aria(this.button, "label", title.textContent.trim());
        aria(this.list, "label", title.textContent.trim());
      }
      if (title.tagName === "LABEL") {
        this.originalLabelFor = title.getAttribute("for");
        title.htmlFor = identify(this.button, "select");
      } else {
        this.on(title, "click", () => {
          if (disabled(this.button)) return;
          focus(this.button);
          this.button.click();
        });
      }
    }

    contains(target) {
      return this.el.contains(target) || this.list.contains(target) || this.fieldLabel?.contains(target);
    }

    rowIndex(event) {
      const row = event.target.closest("[data-index]");
      return row && this.list.contains(row) ? Number(row.dataset.index) : -1;
    }

    update(options = this.options, value = this.value) {
      const activeValue = this.options?.[this.active]?.value;
      const previous = this.options?.find(option => option.value === this.value);
      const current = options.find(option => option.value === value);
      const label = current?.label ?? (value === this.value ? previous?.label ?? this.currentLabel : undefined);
      this.options = options;
      this.value = value;
      this.currentLabel = label;
      this.valueNode.textContent = label ?? "请选择";
      this.button.title = label ?? "";
      this.list.replaceChildren(...options.map((option, index) => this.optionRow(option, index)));
      if (this.opened) {
        const enabled = this.available();
        if (!enabled.length || this.button.disabled) {
          this.close(false);
          return;
        }
        const previousIndex = options.findIndex(option => option.value === activeValue && !option.disabled);
        this.active = previousIndex !== -1 ? previousIndex : this.initialIndex(enabled);
        this.position();
        this.renderActivity();
      }
    }

    optionRow(option, index) {
      const row = part("option", this.doc.createElement("div"));
      row.id = `${this.id}-${index}`;
      row.className = "lx-option";
      row.dataset.index = index;
      row.setAttribute("role", "option");
      row.setAttribute("aria-selected", String(option.value === this.value));
      row.setAttribute("aria-disabled", String(Boolean(option.disabled)));
      const text = part("optionLabel", this.doc.createElement("span"));
      text.className = "lx-option__label";
      text.textContent = option.label;
      const selection = part("selectedMark", this.doc.createElement("span"));
      selection.className = "lx-option__mark";
      selection.setAttribute("aria-hidden", "true");
      selection.innerHTML = mark;
      const children = {optionLabel: text, selectedMark: selection};
      row.append(...contract.parts.filter(name => name in children).map(name => children[name]));
      return row;
    }

    position() {
      const style = this.view.getComputedStyle(this.button);
      const rowHeight = Number.parseFloat(style.getPropertyValue("--lx-control-height")) || 44;
      const padding = cssMetric(style, "popup-padding") || 8;
      scopeFrom(this.list, this.button);
      this.list.style.font = style.font;
      this.list.style.setProperty("--lx-control-height", `${rowHeight}px`);
      const layer = style.getPropertyValue("--lx-listbox-layer").trim();
      this.list.style.setProperty("--lx-listbox-layer", layer);
      place(this.list, this.button, {
        margin: cssMetric(style, "work-margin") || 16,
        gap: cssMetric(style, "anchor-gap") || 4,
        width: Math.max(this.button.getBoundingClientRect().width, 240),
        desiredHeight: Math.min(this.options.length, contract.geometry.visibleRows) * rowHeight + 2 * padding + 2,
      });
    }

    available() {
      return this.options.flatMap((option, index) => option.disabled ? [] : [index]);
    }

    initialIndex(enabled, preferLast = false) {
      const selected = this.options.findIndex(option => option.value === this.value && !option.disabled);
      return selected !== -1 ? selected : preferLast ? enabled.at(-1) : enabled[0];
    }

    open(preferLast = false) {
      const enabled = this.available();
      if (this.listeners.signal.aborted || disabled(this.button) || !enabled.length || this.opened) return;
      for (const item of this.state.items) if (item instanceof Select && item !== this && item.opened) item.close(false);
      this.opened = true;
      this.state.raise(this);
      portal(this.button).append(this.list);
      this.active = this.initialIndex(enabled, preferLast);
      this.list.hidden = false;
      this.button.setAttribute("aria-expanded", "true");
      this.position();
      this.renderActivity();
      this.arrow.to(1);
      this.popup.show(true);
    }

    close(restoreFocus = true) {
      if (!this.opened) return;
      this.opened = false;
      this.prefix = "";
      this.prefixAt = 0;
      this.active = -1;
      exitFloating(this, this.list, this.popup);
      this.arrow.to(0);
      this.button.setAttribute("aria-expanded", "false");
      this.button.removeAttribute("aria-activedescendant");
      for (const row of this.list.children) row.removeAttribute("data-active");
      if (restoreFocus) focus(this.button);
    }

    renderActivity() {
      for (const row of this.list.children) row.dataset.active = String(Number(row.dataset.index) === this.active);
      const row = this.list.children[this.active];
      if (row) {
        this.button.setAttribute("aria-activedescendant", row.id);
        reveal(this.list, row);
      }
    }

    choose(index) {
      const option = this.options[index];
      if (!this.opened || !option || option.disabled || disabled(this.button)) return;
      this.close();
      this.update(this.options, option.value);
      this.onChange?.(option.value);
    }

    typePrefix(text) {
      const now = this.view.performance.now();
      const prefix = (now - this.prefixAt <= rules.prefixMilliseconds ? this.prefix : "") + text.toLocaleLowerCase();
      if (!this.opened) this.open();
      if (!this.opened) return;
      this.prefix = prefix;
      this.prefixAt = now;
      const index = this.options.findIndex(option => !option.disabled && option.label.trimStart().toLocaleLowerCase().startsWith(prefix));
      if (index !== -1) {
        this.active = index;
        this.renderActivity();
      }
    }

    key(event) {
      if (event.isComposing || this.composing || event.keyCode === 229) return;
      const key = keyFor(event);
      const keys = rules.keys;
      if (keys.leave.includes(key)) {
        this.close(false);
        return;
      }
      const operation = Object.keys(keys).find(name => keys[name].includes(key));
      if (operation === "cancel" && !this.opened) return;
      if (!operation && (event.ctrlKey || event.metaKey || event.altKey || [...key].length !== 1)) return;
      event.preventDefault();
      event.stopPropagation();
      if (operation === "cancel") this.close(rules.focusOnCancel === "trigger");
      else if (operation === "activate") this.opened ? this.choose(this.active) : this.open();
      else if (operation === "boundary" || operation === "move" || operation === "open" || operation === "page") {
        if (!this.opened) {
          this.open(key === "ArrowUp" || key === "End");
          if (!this.opened || keys.open.includes(key)) return;
        }
        if (key === "F4") { this.close(); return; }
        const enabled = this.available();
        const old = enabled.indexOf(this.active);
        const step = key === "ArrowUp" || key === "PageUp" ? -1 : 1;
        const delta = operation === "page" ? step * contract.geometry.visibleRows : step;
        this.active = operation === "boundary" ? (key === "Home" ? enabled[0] : enabled.at(-1))
          : enabled[Math.min(enabled.length - 1, Math.max(0, old + delta))];
        this.renderActivity();
      } else this.typePrefix(key);
    }

    destroy() {
      this.close(false);
      this.popup.clear();
      this.fieldLabel?.removeAttribute("data-lx-select-label");
      if (this.fieldLabel?.tagName === "LABEL" && this.fieldLabel.htmlFor === this.button.id) {
        if (this.originalLabelFor === null) this.fieldLabel.removeAttribute("for");
        else this.fieldLabel.setAttribute("for", this.originalLabelFor);
      }
      this.button.onclick = this.button.onkeydown = this.button.oncompositionstart = this.button.oncompositionend = null;
      this.list.onclick = this.list.onpointerdown = this.list.onpointermove = null;
      this.button.remove();
      this.list.remove();
      super.destroy();
    }
  }

  class WindowBar extends Control {
    constructor(root, {onCommand, maximized = false, focused = true, labels = {}} = {}) {
      super(root);
      this.root = root;
      root.classList.add("lx-window-bar");
      this.buttons = elements(root, "[data-window-command]");
      this.maximize = this.buttons.find(button => button.dataset.windowCommand === "maximize");
      const names = {minimize: "最小化", maximize: "最大化", restore: "还原", close: "关闭", ...labels};
      this.labels = names;
      for (const button of this.buttons) {
        const command = button.dataset.windowCommand;
        button.type = "button";
        button.classList.add("lx-window-button");
        if (command === "close") button.classList.add("lx-window-button--close");
        name(button, names[command]);
        this.on(button, "click", () => {
          if (!disabled(button)) onCommand?.(command === "maximize" && this.maximized ? "restore" : command);
        });
      }
      this.update({maximized, focused});
      this.on(this.view, "blur", () => this.update({focused: false}));
      this.on(this.view, "focus", () => this.update({focused: true}));
    }
    update({maximized = this.maximized, focused = this.focused} = {}) {
      this.maximized = maximized;
      this.focused = focused;
      this.root.dataset.windowFocused = String(focused);
      if (this.maximize) {
        this.maximize.dataset.maximized = String(maximized);
        const label = this.labels[maximized ? "restore" : "maximize"];
        name(this.maximize, label);
        this.maximize.title = label;
        const single = this.maximize.querySelector('[data-window-icon="maximize"]');
        const double = this.maximize.querySelector('[data-window-icon="restore"]');
        if (single && double) {
          single.toggleAttribute("hidden", maximized);
          double.toggleAttribute("hidden", !maximized);
        }
        else if (!single && !double) this.maximize.textContent = maximized ? "❐" : "□";
      }
    }
  }

  function foldMotion(owner, content, id, part, horizontal, expanded, onExpanded) {
    const size = horizontal ? "inlineSize" : "blockSize";
    const saved = {size: content.style[size], overflow: content.style.overflow};
    const motion = new SurfaceMotion(owner, content, id, part, (node, progress, settled) => {
      node.style[size] = settled ? saved.size : `${motion.extent * progress}px`;
      node.style.overflow = settled ? saved.overflow : "clip";
      if (settled && progress === 1) onExpanded?.();
    }, Number(expanded));
    motion.measure = () => {
      const current = content.style[size];
      content.style[size] = saved.size;
      const rect = content.getBoundingClientRect();
      content.style[size] = current;
      motion.extent = horizontal ? rect.width : rect.height;
    };
    motion.reset = () => {
      motion.clear();
      content.style[size] = saved.size;
      content.style.overflow = saved.overflow;
    };
    return motion;
  }

  class Disclosure extends Control {
    constructor(button, content, {component = "C03", horizontal = false, side, label, beforeExpand} = {}) {
      super(button);
      this.button = button;
      this.content = content;
      this.expanded = !content.hidden;
      this.label = label;
      this.beforeExpand = beforeExpand;
      if (button.tagName === "BUTTON" && !button.hasAttribute("type")) button.type = "button";
      this.rotation = component === "C04" ? (side === "right" ? [90, -90] : [-90, 90]) : [-90, 0];
      button.classList.add(component === "C04" ? "lx-collapse-rail" : "lx-disclosure");
      button.dataset.lxComponent = component;
      if (side) button.dataset.side = side;
      content.dataset.lxFold = "";
      aria(button, "controls", identify(content, "disclosure"));
      const icon = indicator(button);
      this.arrow = this.spring(component, "indicator", Number(this.expanded), progress => {
        const [from, to] = this.rotation;
        icon.style.transform = `rotate(${from + progress * (to - from)}deg)`;
      });
      this.fold = foldMotion(this, content, component, component === "C04" ? "sidebar" : "content", horizontal, this.expanded, () => {
        if (!this.scrollPending) return;
        this.scrollPending = false;
        content.scrollIntoView({block: accordionRules.scrollOnExpand, behavior: this.state.reduced ? "auto" : "smooth"});
      });
      this.sync();
      this.on(button, "click", () => { if (!disabled(button)) this.setExpanded(this.content.hidden); });
    }
    sync() {
      aria(this.button, "expanded", this.expanded);
      if (this.label) name(this.button, `${this.expanded ? "收起" : "展开"}${this.label}`);
    }
    setExpanded(expanded) {
      expanded = Boolean(expanded);
      if (this.expanded === expanded && this.content.hidden === !expanded || this.listeners.signal.aborted) return;
      if (expanded) this.beforeExpand?.();
      this.expanded = expanded;
      this.sync();
      this.arrow.to(Number(expanded));
      if (expanded) {
        this.fold.clear();
        this.content.hidden = false;
      } else if (this.content.contains(this.doc.activeElement)) focus(this.button);
      this.fold.measure();
      this.scrollPending = expanded && this.button.dataset.lxComponent !== "C04";
      this.fold.show(expanded, !expanded && !this.state.reduced ? () => {
        const copy = visualCopy(this.content);
        this.content.after(copy);
        return copy;
      } : null);
      this.content.hidden = !expanded;
    }
    destroy() { this.fold.reset(); super.destroy(); }
  }

  class Accordion {
    constructor(root, {single = accordionRules.single} = {}) {
      this.items = [];
      let open = false;
      for (const item of root.querySelectorAll(":scope > [data-accordion-item]")) {
        const button = item.querySelector("[data-accordion-trigger]");
        const content = item.querySelector(":scope > [data-accordion-content]");
        if (!button || !content) continue;
        if (single && open) content.hidden = true;
        const disclosure = new Disclosure(button, content, {
          component: "C27",
          beforeExpand: single ? () => {
            for (const other of this.items) if (other !== disclosure) other.setExpanded(false);
          } : undefined,
        });
        this.items.push(disclosure);
        open ||= disclosure.expanded;
      }
    }
    destroy() { for (const item of this.items) item.destroy(); }
  }

  class CollapseRail extends Disclosure {
    constructor(button, sidebar, {side = "left", label = "侧栏"} = {}) {
      super(button, sidebar, {component: "C04", horizontal: true, side, label});
    }
  }

  function disclosure(button, content) {
    const control = new Disclosure(button, content);
    return () => control.destroy();
  }

  class Popover extends Control {
    constructor(trigger, panel, {label, focusOnOpen = true} = {}) {
      super(trigger);
      this.el = trigger;
      this.list = panel;
      this.focusOnOpen = focusOnOpen;
      this.opened = false;
      this.home = this.doc.createComment("lx-popover");
      panel.before(this.home);
      panel.classList.add("lx-popover", "lx-floating");
      panel.hidden = true;
      panel.removeAttribute("popover");
      name(panel, label);
      if (label || panel.hasAttribute("aria-label") || panel.hasAttribute("aria-labelledby")) panel.setAttribute("role", "region");
      aria(trigger, "controls", identify(panel, "popover"));
      aria(trigger, "expanded", false);
      this.motion = floatMotion(this, panel, "C10", "popover");
      this.on(trigger, "click", () => this.opened ? this.close() : this.open());
      this.on(panel, "click", event => {
        if (event.target.closest("[data-popover-close]")) this.close();
      });
    }
    position() { scopeFrom(this.list, this.el); place(this.list, this.el); }
    open() {
      if (this.opened || disabled(this.el) || this.listeners.signal.aborted) return;
      this.opened = true;
      this.state.raise(this);
      portal(this.el).append(this.list);
      this.list.hidden = false;
      aria(this.el, "expanded", true);
      this.position();
      this.motion.show(true);
      if (this.focusOnOpen) {
        this.list.tabIndex = -1;
        focus(stops(this.list)[0] ?? this.list);
      }
    }
    close(restoreFocus = true) {
      if (!this.opened) return;
      this.state.closeChildren(this);
      this.opened = false;
      aria(this.el, "expanded", false);
      if (restoreFocus) focus(this.el);
      exitFloating(this, this.list, this.motion);
      this.home.after(this.list);
    }
    destroy() { this.close(false); this.motion.clear(); this.home.remove(); super.destroy(); }
  }

  class Menu extends Control {
    constructor(trigger, panel, {label, onAction} = {}) {
      super(trigger);
      this.el = trigger;
      this.list = panel;
      this.onAction = onAction;
      this.opened = false;
      this.levels = [];
      this.panels = new Map();
      this.install(trigger, panel, false);
      name(panel, label);
      this.on(trigger, "click", () => this.opened ? this.close() : this.open());
      this.on(trigger, "keydown", event => {
        if (event.key !== "ArrowDown" && event.key !== "ArrowUp") return;
        event.preventDefault();
        this.open(event.key === "ArrowUp");
      });
    }
    install(trigger, panel, side) {
      const home = this.doc.createComment("lx-menu");
      panel.before(home);
      panel.classList.add("lx-menu-panel", "lx-floating");
      panel.setAttribute("role", "menu");
      if (!panel.hasAttribute("aria-label") && !panel.hasAttribute("aria-labelledby")) {
        aria(panel, "labelledby", identify(trigger, "menu-trigger"));
      }
      panel.hidden = true;
      aria(trigger, "haspopup", "menu");
      aria(trigger, "expanded", false);
      aria(trigger, "controls", identify(panel, "menu"));
      const info = {trigger, panel, side, home, motion: floatMotion(this, panel, "C17", "menu")};
      this.panels.set(trigger, info);
      for (const item of this.entries(info)) {
        item.classList.add("lx-button");
        if (item.tagName === "BUTTON") item.type = "button";
        if (!item.hasAttribute("role")) item.setAttribute("role", "menuitem");
        if (item.matches('[role="menuitemcheckbox"],[role="menuitemradio"]') && !item.hasAttribute("aria-checked")) aria(item, "checked", false);
        item.tabIndex = -1;
        const submenu = item.dataset.submenu && this.doc.getElementById(item.dataset.submenu);
        if (submenu && ![...this.panels.values()].some(entry => entry.panel === submenu)) this.install(item, submenu, true);
      }
      this.on(panel, "click", event => {
        const item = event.target.closest("[data-menu-item]");
        if (item && this.entries(info).includes(item)) this.activate(info, item);
      });
      this.on(panel, "keydown", event => this.key(info, event));
    }
    entries(info) {
      return elements(info.panel, "[data-menu-item]").filter(item => item.closest('[role="menu"]') === info.panel);
    }
    contains(target) {
      return this.el.contains(target) || this.levels.some(({panel}) => panel.contains(target));
    }
    position() {
      for (const {panel, trigger, side} of this.levels) {
        scopeFrom(panel, trigger);
        place(panel, trigger, {side});
      }
    }
    show(info, last = false) {
      const items = this.entries(info).filter(item => !disabled(item));
      if (!items.length) return false;
      this.levels.push(info);
      portal(this.el).append(info.panel);
      info.panel.hidden = false;
      aria(info.trigger, "expanded", true);
      this.position();
      info.motion.show(true);
      focus(last ? items.at(-1) : items[0]);
      return true;
    }
    open(last = false) {
      if (this.opened || disabled(this.el) || this.listeners.signal.aborted) return;
      this.opened = this.show(this.panels.get(this.el), last);
      if (this.opened) this.state.raise(this);
    }
    hideFrom(index) {
      for (const info of this.levels.splice(index).reverse()) {
        aria(info.trigger, "expanded", false);
        exitFloating(this, info.panel, info.motion);
        info.home.after(info.panel);
      }
    }
    close(restoreFocus = true) {
      if (!this.opened) return;
      this.state.closeChildren(this);
      this.opened = false;
      if (restoreFocus) focus(this.el);
      this.hideFrom(0);
    }
    escape() {
      if (this.levels.length < 2) { this.close(); return; }
      const {trigger} = this.levels.at(-1);
      focus(trigger);
      this.hideFrom(this.levels.length - 1);
    }
    activate(info, item) {
      if (!this.opened || !this.levels.includes(info) || disabled(item)) return;
      const submenu = this.panels.get(item);
      if (submenu) {
        const next = this.levels.indexOf(info) + 1;
        this.hideFrom(next);
        this.show(submenu);
        return;
      }
      let checked;
      if (item.getAttribute("role") === "menuitemcheckbox") {
        checked = item.getAttribute("aria-checked") !== "true";
        aria(item, "checked", checked);
      } else if (item.getAttribute("role") === "menuitemradio") {
        for (const sibling of this.entries(info)) {
          if (sibling.getAttribute("role") === "menuitemradio" && sibling.parentElement === item.parentElement) aria(sibling, "checked", sibling === item);
        }
        checked = true;
      }
      this.close();
      this.onAction?.(item.dataset.menuItem, {item, checked});
    }
    key(info, event) {
      if (composing(event) || !this.opened) return;
      const items = this.entries(info).filter(item => !disabled(item));
      const at = items.indexOf(this.doc.activeElement);
      const item = items[at];
      const key = event.key;
      if (key === "Tab") {
        // Restore the anchor before the browser performs its normal Tab traversal.
        this.close();
        return;
      }
      if (!["ArrowDown", "ArrowUp", "Home", "End", "ArrowRight", "ArrowLeft", "Escape", "Enter", " "].includes(key)) {
        if ([...key].length === 1 && !event.ctrlKey && !event.metaKey && !event.altKey) {
          const rotated = [...items.slice(at + 1), ...items.slice(0, at + 1)];
          const next = rotated.find(entry => entry.textContent.trim().toLowerCase().startsWith(key.toLowerCase()));
          if (next) { event.preventDefault(); focus(next); }
        }
        return;
      }
      event.preventDefault();
      event.stopPropagation();
      if (key === "Escape" || key === "ArrowLeft" && info.side) this.escape();
      else if (key === "ArrowRight" && this.panels.has(item) || key === "Enter" || key === " ") {
        if (item) this.activate(info, item);
      } else if (key === "Home") focus(items[0]);
      else if (key === "End") focus(items.at(-1));
      else if (key === "ArrowDown" || key === "ArrowUp") {
        focus(items[(at + (key === "ArrowDown" ? 1 : -1) + items.length) % items.length]);
      }
    }
    destroy() {
      this.close(false);
      for (const {motion, home} of this.panels.values()) { motion.clear(); home.remove(); }
      super.destroy();
    }
  }

  class SplitButton extends Menu {
    constructor(root, panel, {onPrimary, ...options} = {}) {
      const trigger = root.querySelector("[data-menu-trigger]");
      super(trigger, panel, options);
      root.classList.add("lx-split");
      this.primary = root.querySelector("[data-primary]");
      this.primary.type = "button";
      this.on(this.primary, "click", () => { if (!disabled(this.primary)) onPrimary?.(); });
    }
  }

  class Switch extends Control {
    constructor(button, {checked = button.getAttribute("aria-checked") === "true", onChange,
      row = button.classList.contains("lx-switch--row")} = {}) {
      super(button);
      this.button = button;
      this.onChange = onChange;
      button.type = "button";
      button.classList.add("lx-button", "lx-switch");
      button.classList.toggle("lx-switch--row", row);
      button.setAttribute("role", "switch");
      let track = button.querySelector(".lx-switch__track");
      if (!track) {
        track = element(this.doc, "span", "lx-switch__track");
        button.append(track);
      }
      aria(track, "hidden", true);
      let knob = track.querySelector(".lx-switch__knob");
      if (!knob) {
        knob = element(this.doc, "span", "lx-switch__knob");
        track.append(knob);
      }
      this.checked = Boolean(checked);
      aria(button, "checked", this.checked);
      this.animation = this.spring("C19", "knob", Number(this.checked), progress => {
        track.style.setProperty("--lx-switch-progress", clamp(progress, 0, 1));
      });
      this.on(button, "click", () => {
        if (!disabled(button)) {
          this.setChecked(!this.checked);
          this.onChange?.(this.checked);
        }
      });
    }
    setChecked(checked) {
      checked = Boolean(checked);
      if (this.checked === checked || this.listeners.signal.aborted) return;
      this.checked = checked;
      aria(this.button, "checked", checked);
      this.animation.to(Number(checked));
    }
  }

  class SupportButton extends Control {
    constructor(button, {label = button.textContent.trim() || "支持开发", compact = false, onClick} = {}) {
      super(button);
      this.button = button;
      button.type = "button";
      button.classList.add("lx-button", "lx-support-button");
      button.classList.toggle("lx-support-button--compact", compact);
      button.replaceChildren(element(this.doc, "span", "", label));
      button.insertAdjacentHTML("afterbegin", '<svg class="lx-icon" viewBox="0 0 16 16" aria-hidden="true"><path d="M8 13.5 2.4 8A3.3 3.3 0 0 1 8 3.3 3.3 3.3 0 0 1 13.6 8Z" stroke-linejoin="round"/></svg>');
      this.on(button, "click", event => { if (!disabled(button)) onClick?.(event); });
    }
    destroy() {
      this.button.classList.remove("lx-support-button", "lx-support-button--compact");
      super.destroy();
    }
  }

  class SupportDevelopment {
    constructor(container, {codes = {}} = {}) {
      const doc = container.ownerDocument;
      const methods = {
        alipay: {label: "支付宝", amount: "¥5.98"},
        wechat: {label: "微信", amount: "建议 ¥6"},
      };
      this.card = element(doc, "section", "lx-surface lx-support-development");
      name(this.card, "支持开发");
      const strip = element(doc, "div");
      for (const [id, method] of Object.entries(methods)) {
        const button = element(doc, "button", "", method.label);
        button.dataset.segment = id;
        strip.append(button);
      }
      const frame = element(doc, "div", "lx-support-code");
      const pattern = element(doc, "img", "lx-support-code__pattern");
      const marks = element(doc, "img", "lx-support-code__marks");
      marks.alt = "";
      const unavailable = element(doc, "p", "", "此方式暂无收款码");
      const amount = element(doc, "p", "lx-support-amount");
      frame.append(pattern, marks, unavailable);
      const toggle = element(doc, "button", "lx-support-standard", "标准白底扫码");
      const render = id => {
        const method = methods[id];
        const code = typeof codes[id] === "string" ? {src: codes[id]} : codes[id];
        pattern.alt = `${method.label}收款码`;
        pattern.hidden = !code?.src;
        marks.hidden = !code?.src || !code.marks;
        unavailable.hidden = !pattern.hidden;
        amount.hidden = pattern.hidden;
        amount.textContent = method.amount;
        if (!pattern.hidden) pattern.src = code.src;
        else pattern.removeAttribute("src");
        if (!marks.hidden) marks.src = code.marks;
        else marks.removeAttribute("src");
      };
      this.card.append(strip, frame, amount, toggle);
      container.append(this.card);
      this.segments = new Segments(strip, {label: "扫码方式", onChange: render});
      this.standard = new Switch(toggle, {row: true, onChange: checked => {
        this.card.toggleAttribute("data-lx-standard-code", checked);
      }});
      render(this.segments.value);
    }
    destroy() {
      this.segments.destroy();
      this.standard.destroy();
      this.card.remove();
    }
  }

  class MovingIndicator {
    constructor(owner, root) {
      this.owner = owner;
      this.node = element(owner.doc, "span", "lx-moving-indicator");
      this.node.hidden = true;
      aria(this.node, "hidden", true);
      root.prepend(this.node);
    }
    move(item, animate = false) {
      const width = item?.offsetWidth, height = item?.offsetHeight;
      if (!width || !height) {
        this.reset();
        this.node.hidden = true;
        return;
      }
      this.node.toggleAttribute("data-disabled", disabled(item));
      const values = [item.offsetLeft, item.offsetTop, width, height];
      if (this.values?.every((value, index) => value === values[index])) return;
      if (!animate) this.reset();
      if (!this.animation) {
        this.animation = ["left", "top", "width", "height"].map((property, index) =>
          this.owner.spring("C25", "selectedMark", values[index] / 100, progress => {
            this.node.style[property] = `${progress * 100}px`;
          }));
      } else values.forEach((value, index) => {
        if (value !== this.values[index]) this.animation[index].to(value / 100);
      });
      this.values = values;
      this.node.hidden = false;
    }
    reset() {
      for (const animation of this.animation ?? []) this.owner.stop(animation);
      this.animation = this.values = null;
    }
  }

  function nextIndex(items, current, key, horizontal = true, vertical = true, rtl = false) {
    const enabled = items.map((item, index) => disabled(item) ? -1 : index).filter(index => index >= 0);
    if (!enabled.length) return -1;
    if (key === "Home") return enabled[0];
    if (key === "End") return enabled.at(-1);
    const delta = vertical && key === "ArrowDown" ? 1 : vertical && key === "ArrowUp" ? -1
      : horizontal && key === "ArrowRight" ? (rtl ? -1 : 1)
      : horizontal && key === "ArrowLeft" ? (rtl ? 1 : -1) : 0;
    if (!delta) return -1;
    const at = enabled.indexOf(current);
    return enabled[at < 0 ? (delta > 0 ? 0 : enabled.length - 1) : (at + delta + enabled.length) % enabled.length];
  }

  class ChoiceStrip extends Control {
    constructor(root, items, {component, label, multiple = false}) {
      super(root);
      this.root = root;
      this.items = items;
      this.active = -1;
      this.horizontal = root.getAttribute("aria-orientation") !== "vertical";
      name(root, label);
      if (component === "C25") {
        this.mark = new MovingIndicator(this, root);
        if (this.view.ResizeObserver) {
          this.resize = new this.view.ResizeObserver(() => this.mark.move(this.items[this.selected]));
          this.resize.observe(root);
          for (const item of items) this.resize.observe(item);
        }
      }
      for (const [index, item] of items.entries()) {
        item.type = "button";
        this.on(item, "click", () => { if (!disabled(item)) this.activate(index); });
        this.on(item, "focus", () => {
          this.active = index;
          this.paint();
        });
        this.on(item, "keydown", event => {
          if (composing(event) || multiple) return;
          const rtl = this.view.getComputedStyle(root).direction === "rtl";
          const next = nextIndex(items, index, event.key, this.horizontal, component !== "C25" || !this.horizontal, rtl);
          if (next < 0) return;
          event.preventDefault();
          focus(items[next]);
          if (this.auto) this.activate(next);
        });
      }
    }
    paint() {
      this.items.forEach((item, index) => { item.tabIndex = (this.multiple || index === this.active) && !disabled(item) ? 0 : -1; });
    }
    destroy() { this.resize?.disconnect(); this.mark?.node.remove(); super.destroy(); }
  }

  class Segments extends ChoiceStrip {
    constructor(root, {label, multiple = false, value, onChange} = {}) {
      super(root, elements(root, "[data-segment]"), {component: "C20", label, multiple});
      this.multiple = multiple;
      this.onChange = onChange;
      this.auto = !multiple;
      root.classList.add("lx-segments");
      root.setAttribute("role", multiple ? "group" : "radiogroup");
      for (const item of this.items) {
        item.classList.add("lx-button", "lx-segment");
        item.setAttribute("role", multiple ? "checkbox" : "radio");
      }
      this.setValue(value ?? (multiple ? this.items.filter(item => item.getAttribute("aria-checked") === "true").map(item => item.dataset.segment)
        : this.items.find(item => item.getAttribute("aria-checked") === "true")?.dataset.segment));
    }
    setValue(value) {
      if (this.listeners.signal.aborted) return;
      const index = this.items.findIndex(item => item.dataset.segment === value);
      const firstEnabled = this.items.findIndex(item => !disabled(item));
      this.selected = this.multiple ? -1 : index < 0 ? firstEnabled : index;
      this.active = this.selected >= 0 && !disabled(this.items[this.selected]) ? this.selected : firstEnabled;
      this.value = this.multiple ? [...new Set((value ?? []).filter(id => this.items.some(item => item.dataset.segment === id)))]
        : this.items[this.selected]?.dataset.segment;
      for (const item of this.items) aria(item, "checked", this.multiple ? this.value.includes(item.dataset.segment) : item.dataset.segment === this.value);
      this.paint();
    }
    activate(index) {
      const value = this.items[index].dataset.segment;
      if (!this.multiple && value === this.value) return;
      this.setValue(this.multiple ? (this.value.includes(value) ? this.value.filter(id => id !== value) : [...this.value, value]) : value);
      this.onChange?.(this.multiple ? [...this.value] : this.value);
    }
  }

  class Tabs extends ChoiceStrip {
    constructor(root, {label, value, activation = "manual", onChange} = {}) {
      super(root, elements(root, "[data-tab]"), {component: "C25", label});
      this.onChange = onChange;
      this.auto = activation === "automatic";
      root.classList.add("lx-tablist");
      root.setAttribute("role", "tablist");
      this.panels = this.items.map(item => {
        const panel = this.doc.getElementById(item.dataset.tab);
        item.classList.add("lx-tab");
        item.setAttribute("role", "tab");
        aria(item, "controls", item.dataset.tab);
        if (panel) {
          panel.classList.add("lx-tabpanel");
          panel.setAttribute("role", "tabpanel");
          aria(panel, "labelledby", identify(item, "tab"));
          if (!panel.hasAttribute("tabindex") && !stops(panel).length) panel.tabIndex = 0;
        }
        return panel;
      });
      this.setValue(value ?? this.items.find(item => item.getAttribute("aria-selected") === "true")?.dataset.tab);
    }
    setValue(value) {
      if (this.listeners.signal.aborted) return;
      this.mark.reset();
      this.#select(value);
    }
    #select(value, animate = false) {
      const next = this.items.findIndex(item => item.dataset.tab === value);
      const firstEnabled = this.items.findIndex(item => !disabled(item));
      this.selected = next < 0 ? firstEnabled : next;
      this.active = this.selected >= 0 && !disabled(this.items[this.selected]) ? this.selected : firstEnabled;
      this.value = this.items[this.selected]?.dataset.tab;
      this.items.forEach((item, index) => {
        const selected = index === this.selected;
        aria(item, "selected", selected);
        const panel = this.panels[index];
        if (!panel) return;
        if (!selected && panel.contains(this.doc.activeElement)) focus(this.items[this.active]);
        panel.hidden = !selected;
      });
      this.paint();
      this.mark.move(this.items[this.selected], animate);
    }
    activate(index) {
      if (index === this.selected || this.listeners.signal.aborted) return;
      this.#select(this.items[index].dataset.tab, true);
      this.onChange?.(this.value);
    }
  }

  class Combobox extends Control {
    constructor(input, {label, options = [], clear, onChange, onInput} = {}) {
      super(input);
      this.el = input;
      this.clear = clear;
      this.options = options;
      this.onChange = onChange;
      this.onInput = onInput;
      this.opened = this.composing = false;
      this.active = -1;
      this.revision = 0;
      this.list = element(this.doc, "div", "lx-listbox");
      this.list.setAttribute("role", "listbox");
      name(this.list, label || input.getAttribute("aria-label") || input.labels?.[0]?.textContent.trim());
      this.list.hidden = true;
      this.doc.body.append(this.list);
      this.motion = floatMotion(this, this.list, "C21", "popup");
      this.state.items.add(this); // Include an in-flight query even before any suggestion is visible.
      input.classList.add("lx-input");
      input.setAttribute("role", "combobox");
      name(input, label);
      input.setAttribute("autocomplete", "off");
      aria(input, "autocomplete", "list");
      aria(input, "expanded", false);
      aria(input, "controls", identify(this.list, "suggestions"));
      this.on(input, "compositionstart", () => { this.composing = true; this.revision++; this.close(); });
      this.on(input, "compositionend", () => {
        this.composing = false;
        this.edit();
      });
      this.on(input, "input", event => {
        if (!this.composing && !composing(event)) this.edit();
      });
      this.on(input, "keydown", event => this.key(event));
      this.on(input, "blur", () => this.close());
      this.on(this.list, "pointerdown", event => {
        if (event.target.closest("[data-index]")) event.preventDefault();
      });
      this.on(this.list, "click", event => {
        const row = event.target.closest("[data-index]");
        if (row) this.choose(Number(row.dataset.index));
      });
      this.on(this.list, "pointermove", event => {
        const row = event.target.closest('[data-index][aria-disabled="false"]');
        if (row) this.highlight(Number(row.dataset.index));
      });
      if (clear) {
        name(clear, clear.getAttribute("aria-label") || "清除输入");
        clear.type = "button";
        this.on(clear, "click", () => {
          if (this.el.disabled || this.el.readOnly || disabled(clear)) return;
          this.el.value = "";
          focus(this.el);
          this.edit();
        });
      }
      this.syncClear();
    }
    contains(target) { return this.el === target || this.list.contains(target) || this.clear?.contains(target); }
    syncClear() { if (this.clear) this.clear.disabled = !this.el.value || this.el.disabled || this.el.readOnly; }
    edit() {
      this.syncClear();
      this.queryPending = true;
      const revision = ++this.revision;
      this.open();
      this.onInput?.(this.el.value, revision);
    }
    update(options, revision) {
      if (this.listeners.signal.aborted || revision !== undefined && revision !== this.revision) return;
      this.options = options;
      if (this.opened || this.queryPending && this.doc.activeElement === this.el) this.open();
    }
    position() {
      scopeFrom(this.list, this.el);
      place(this.list, this.el, {width: Math.max(180, this.el.getBoundingClientRect().width)});
    }
    open(last = false) {
      if (this.listeners.signal.aborted || this.composing || this.el.disabled || this.el.readOnly || !this.el.isConnected) return;
      const query = this.el.value.trim().toLocaleLowerCase();
      this.matches = this.options.filter(option => option.label.toLocaleLowerCase().includes(query));
      if (!this.matches.length) { this.close(true); return; }
      this.list.replaceChildren(...this.matches.map((option, index) => {
        const row = element(this.doc, "div", "lx-option", option.label);
        row.dataset.index = index;
        row.id = `${this.list.id}-${index}`;
        row.setAttribute("role", "option");
        aria(row, "selected", false);
        aria(row, "disabled", Boolean(option.disabled));
        return row;
      }));
      this.opened = true;
      this.state.raise(this);
      portal(this.el).append(this.list);
      this.list.hidden = false;
      aria(this.el, "expanded", true);
      this.position();
      this.highlight(last ? this.matches.findLastIndex(option => !option.disabled) : -1);
      this.motion.show(true);
    }
    highlight(index) {
      if (index === this.active && index !== -1 && this.list.children[index]?.dataset.active === "true") return;
      this.active = index;
      for (const row of this.list.children) {
        const active = Number(row.dataset.index) === index;
        row.dataset.active = String(active);
        aria(row, "selected", active);
      }
      const row = this.list.children[index];
      if (row) {
        aria(this.el, "activedescendant", row.id);
        reveal(this.list, row);
      } else this.el.removeAttribute("aria-activedescendant");
    }
    choose(index) {
      const option = this.matches?.[index];
      if (!this.opened || !option || option.disabled || this.el.disabled || this.el.readOnly) return;
      this.el.value = option.label;
      this.revision++;
      this.close();
      this.syncClear();
      focus(this.el);
      this.onChange?.(option.value, option);
    }
    key(event) {
      if (this.composing || composing(event)) return;
      const key = event.key;
      if (key === "Escape" && (this.opened || this.queryPending) || key === "Enter" && this.opened && this.active >= 0) {
        event.preventDefault();
        event.stopPropagation();
        if (key === "Escape") this.close();
        else this.choose(this.active);
      } else if (["ArrowUp", "ArrowDown", "F4"].includes(key)) {
        event.preventDefault();
        if (key === "F4" && this.opened) { this.close(); return; }
        if (!this.opened) this.open(key === "ArrowUp");
        else if (key !== "F4") {
          const enabled = this.matches.flatMap((option, index) => option.disabled ? [] : [index]);
          const current = enabled.indexOf(this.active);
          const next = clamp(current < 0 && key === "ArrowUp" ? enabled.length - 1 : current + (key === "ArrowUp" ? -1 : 1), 0, enabled.length - 1);
          this.highlight(enabled[next] ?? -1);
        }
        if (this.opened && key === "ArrowDown" && this.active === -1) this.highlight(this.matches.findIndex(option => !option.disabled));
      }
    }
    close(keepQuery = false) {
      if (!keepQuery) this.queryPending = false;
      if (!this.opened) return;
      this.opened = false;
      exitFloating(this, this.list, this.motion);
      aria(this.el, "expanded", false);
      this.highlight(-1);
    }
    destroy() { this.close(); this.motion.clear(); this.list.remove(); super.destroy(); }
  }

  const parseNumber = input => /^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:e[+-]?\d+)?$/i.test(input.trim()) ? Number(input) : NaN;
  function numericAttribute(input, attribute, fallback) {
    const value = parseNumber(input.getAttribute(attribute) ?? "");
    return Number.isFinite(value) ? value : fallback;
  }

  class NumberStepper extends Control {
    constructor(input, {decrement, increment,
      min = numericAttribute(input, "min", -Infinity), max = numericAttribute(input, "max", Infinity),
      step = input.getAttribute("step") === "any" ? "any" : numericAttribute(input, "step", 1),
      invalidMessage = "请输入范围内且符合步长的数字。", onChange} = {}) {
      if (min > max || step !== "any" && (!Number.isFinite(step) || step <= 0)) throw new RangeError("Invalid stepper bounds or step");
      super(input);
      this.input = input;
      this.min = min;
      this.max = max;
      this.stepSize = step === "any" ? 1 : step;
      this.alignStep = step !== "any";
      this.base = Number.isFinite(min) ? min : numericAttribute(input, "value", 0);
      this.invalidMessage = invalidMessage;
      this.previousError = input.validity.customError ? input.validationMessage : "";
      this.ownError = "";
      this.onChange = onChange;
      this.buttons = [[decrement, -1, "减小"], [increment, 1, "增大"]];
      input.type = "text"; // type=number sanitizes invalid drafts before they can be corrected.
      input.inputMode = "decimal";
      input.classList.add("lx-input");
      input.setAttribute("role", "spinbutton");
      if (Number.isFinite(min)) aria(input, "valuemin", min);
      if (Number.isFinite(max)) aria(input, "valuemax", max);
      this.on(input, "input", event => { if (!composing(event)) this.report(); });
      this.on(input, "compositionend", () => this.report());
      this.on(input, "keydown", event => {
        if (composing(event) || !["ArrowUp", "ArrowDown"].includes(event.key)) return;
        event.preventDefault();
        this.step(event.key === "ArrowUp" ? 1 : -1);
      });
      for (const [button, direction, label] of this.buttons) {
        if (!button) continue;
        button.type = "button";
        name(button, button.getAttribute("aria-label") || label);
        this.on(button, "click", event => {
          if (!this.repeated || event.detail === 0) this.step(direction);
          this.repeated = false;
        });
        this.on(button, "pointerdown", event => {
          if (event.button !== 0 || disabled(button) || this.holdPointer) return;
          this.stopHold();
          this.repeated = false;
          this.holdPointer = {button, id: event.pointerId};
          button.setPointerCapture?.(event.pointerId);
          const repeat = () => {
            this.repeated = true;
            this.step(direction);
            if (this.holdPointer && !disabled(button)) this.hold = this.view.setTimeout(repeat, 85);
            else this.stopHold();
          };
          this.hold = this.view.setTimeout(repeat, 420);
        });
        for (const type of ["pointerup", "pointercancel", "lostpointercapture"]) {
          this.on(button, type, event => { if (this.holdPointer?.id === event.pointerId) this.stopHold(); });
        }
      }
      this.on(this.view, "blur", () => this.stopHold());
      if (input.form) this.on(input.form, "reset", event => {
        // Reset is cancelable and fires before the browser restores the field.
        this.view.clearTimeout(this.resetTimer);
        this.resetTimer = this.view.setTimeout(() => {
          if (!event.defaultPrevented) {
            this.stopHold();
            this.sync();
          }
        }, 0);
      });
      this.sync();
    }
    get value() { return parseNumber(this.input.value); }
    valid(value) {
      const steps = (value - this.base) / this.stepSize;
      return Number.isFinite(value) && value >= this.min && value <= this.max &&
        (!this.alignStep || Math.abs(steps - Math.round(steps)) < 1e-8);
    }
    next(value, direction) {
      return clamp(Number((value + direction * this.stepSize).toPrecision(15)), this.min, this.max);
    }
    sync() {
      const value = this.value;
      const valid = this.valid(value);
      const invalidDraft = !valid && Boolean(this.input.value);
      const external = this.input.validity.customError ? this.input.validationMessage : "";
      if (external !== this.ownError) this.previousError = external;
      this.ownError = invalidDraft ? this.invalidMessage : this.previousError;
      this.input.setCustomValidity(this.ownError);
      aria(this.input, "invalid", !this.input.validity.valid);
      if (valid) aria(this.input, "valuenow", value);
      else this.input.removeAttribute("aria-valuenow");
      for (const [button, direction] of this.buttons) {
        if (!button) continue;
        const next = this.next(value, direction);
        button.disabled = disabled(this.input) || this.input.readOnly || !valid || next === value || !this.valid(next);
      }
    }
    report() {
      this.sync();
      this.onChange?.(this.valid(this.value) ? this.value : null, this.input.value);
    }
    step(direction) {
      if (this.listeners.signal.aborted || disabled(this.input) || this.input.readOnly || !this.valid(this.value)) return;
      const value = this.next(this.value, direction);
      if (!this.valid(value) || value === this.value) return;
      this.input.value = String(value);
      this.report();
    }
    stopHold() {
      this.view.clearTimeout(this.hold);
      this.hold = null;
      const pointer = this.holdPointer;
      this.holdPointer = null;
      if (pointer?.button.hasPointerCapture?.(pointer.id)) pointer.button.releasePointerCapture(pointer.id);
    }
    destroy() {
      this.stopHold();
      this.view.clearTimeout(this.resetTimer);
      if (this.input.validity.customError && this.input.validationMessage === this.ownError) {
        this.input.setCustomValidity(this.previousError);
      }
      super.destroy();
    }
  }

  class DropZone extends Control {
    constructor(root, {input = root.querySelector('input[type="file"]'), list, onFiles} = {}) {
      super(root);
      this.root = root;
      this.input = input;
      this.list = list;
      this.onFiles = onFiles;
      this.depth = 0;
      root.classList.add("lx-drop-zone");
      this.availability = new this.view.MutationObserver(() => {
        if (!this.available()) this.reset();
      });
      const availability = {attributes: true, attributeFilter: ["disabled", "aria-disabled"]};
      this.availability.observe(root, availability);
      if (input) {
        this.availability.observe(input, availability);
        for (let parent = input.parentElement; parent; parent = parent.parentElement) {
          if (parent.tagName === "FIELDSET") this.availability.observe(parent, availability);
        }
      }
      this.on(root, "dragenter", event => {
        if (!this.isFileDrag(event)) return;
        event.preventDefault();
        if (++this.depth === 1) root.dataset.dragOver = "true";
      });
      this.on(root, "dragover", event => {
        if (!this.isFileDrag(event)) return;
        event.preventDefault();
        event.dataTransfer.dropEffect = "copy";
      });
      this.on(root, "dragleave", () => {
        this.depth = Math.max(0, this.depth - 1);
        if (!this.depth) this.reset();
      });
      this.on(root, "drop", event => {
        const accepting = this.isFileDrag(event);
        this.reset();
        if (!accepting) return;
        event.preventDefault();
        this.receive(event.dataTransfer.files);
      });
      if (input) this.on(input, "change", () => this.receive(input.files));
    }
    available() { return !disabled(this.root) && (!this.input || !disabled(this.input)); }
    isFileDrag(event) { return this.available() && event.dataTransfer?.types.includes("Files"); }
    receive(files) {
      if (!this.available()) { this.reset(); return; }
      this.files = Array.from(files);
      if (this.input && !this.input.multiple) this.files = this.files.slice(0, 1);
      if (this.list) this.list.replaceChildren(...this.files.map(file => element(this.doc, "li", "", file.name)));
      this.onFiles?.([...this.files]);
    }
    reset() { this.depth = 0; delete this.root.dataset.dragOver; }
    destroy() { this.availability.disconnect(); this.reset(); super.destroy(); }
  }

  class Tree extends Control {
    constructor(root, {label, onActivate, onSelect} = {}) {
      super(root);
      this.root = root;
      this.onActivate = onActivate;
      this.onSelect = onSelect;
      this.nodes = new Map();
      this.prefix = "";
      this.prefixAt = 0;
      root.classList.add("lx-tree-list");
      root.setAttribute("role", "tree");
      name(root, label);
      for (const node of elements(root, "[data-tree-item]")) {
        node.classList.add("lx-tree-node");
        node.setAttribute("role", "treeitem");
        const row = node.querySelector(":scope > [data-tree-row]");
        const group = node.querySelector(":scope > [data-tree-children]");
        row.classList.add("lx-tree-item");
        // Keep a single focus target per node; the group is not part of its accessible name.
        aria(node, "labelledby", identify(row, "tree-label"));
        let branch;
        if (group) {
          node.setAttribute("aria-expanded", String(!group.hidden));
          aria(node, "controls", identify(group, "tree-group"));
          group.setAttribute("role", "group");
          group.dataset.lxFold = "";
          const icon = indicator(row);
          const arrow = this.spring("C27", "indicator", Number(!group.hidden), progress => {
            icon.style.transform = `rotate(${(progress - 1) * 90}deg)`;
          });
          branch = {group, arrow, fold: foldMotion(this, group, "C27", "branch", false, !group.hidden)};
        }
        this.nodes.set(node, {row, branch});
        aria(node, "selected", node.getAttribute("aria-selected") === "true");
        this.on(node, "focus", () => this.setActive(node));
      }
      this.setActive(this.visible().find(node => node.getAttribute("aria-selected") === "true") ?? this.visible()[0]);
      this.on(root, "click", event => {
        const node = event.target.closest("[data-tree-item]");
        const entry = this.nodes.get(node);
        if (!entry || !entry.row.contains(event.target) || disabled(node)) return;
        focus(node);
        if (entry.branch && event.target.closest(".lx-chevron,[data-tree-toggle]")) this.setExpanded(node, entry.branch.group.hidden);
        else this.activate(node);
      });
      this.on(root, "keydown", event => this.key(event));
    }
    visible() {
      return [...this.nodes.keys()].filter(node => !node.closest("[hidden]") && !disabled(node));
    }
    setActive(node) {
      this.active = node;
      for (const item of this.nodes.keys()) item.tabIndex = item === node ? 0 : -1;
    }
    setExpanded(node, expanded) {
      const branch = this.nodes.get(node)?.branch;
      if (!branch || this.listeners.signal.aborted || branch.group.hidden === !expanded) return;
      const {group, fold, arrow} = branch;
      if (!expanded && (group.contains(this.active) || group.contains(this.doc.activeElement))) {
        this.setActive(node);
        if (group.contains(this.doc.activeElement)) focus(node);
      }
      aria(node, "expanded", expanded);
      arrow.to(Number(expanded));
      if (expanded) { fold.clear(); group.hidden = false; }
      fold.measure();
      fold.show(expanded, !expanded && !this.state.reduced ? () => {
        const copy = visualCopy(group);
        group.after(copy);
        return copy;
      } : null);
      group.hidden = !expanded;
    }
    activate(node) {
      for (const item of this.nodes.keys()) aria(item, "selected", item === node);
      this.onSelect?.(node.dataset.treeItem);
      const {branch} = this.nodes.get(node);
      if (branch) this.setExpanded(node, branch.group.hidden);
      else this.onActivate?.(node.dataset.treeItem);
    }
    key(event) {
      const node = event.target;
      const entry = this.nodes.get(node);
      if (!entry || composing(event)) return;
      const key = event.key;
      const nodes = this.visible();
      const index = nodes.indexOf(node);
      const {branch} = entry;
      let target;
      if (key === "ArrowDown") target = nodes[index + 1];
      else if (key === "ArrowUp") target = nodes[index - 1];
      else if (key === "Home") target = nodes[0];
      else if (key === "End") target = nodes.at(-1);
      else if (key === "ArrowRight" && branch) {
        if (branch.group.hidden) this.setExpanded(node, true);
        else target = nodes.find(item => item.parentElement === branch.group);
      } else if (key === "ArrowLeft") {
        if (branch && !branch.group.hidden) this.setExpanded(node, false);
        else target = node.parentElement.closest("[data-tree-item]");
      } else if (key === "Enter" || key === " ") this.activate(node);
      else if ([...key].length === 1 && !event.altKey && !event.ctrlKey && !event.metaKey) {
        const now = this.view.performance.now();
        this.prefix = (now - this.prefixAt < 500 ? this.prefix : "") + key.toLocaleLowerCase();
        this.prefixAt = now;
        target = [...nodes.slice(index + 1), ...nodes.slice(0, index + 1)].find(item =>
          this.nodes.get(item).row.textContent.trim().toLocaleLowerCase().startsWith(this.prefix));
      } else return;
      event.preventDefault();
      if (target && !disabled(target)) target.focus();
    }
    destroy() {
      for (const {branch} of this.nodes.values()) branch?.fold.reset();
      super.destroy();
    }
  }

  class Dialog extends Control {
    constructor(panel, {trigger, label, initialFocus, closeOnBackdrop = true, onClose, side, component = "C29"} = {}) {
      super(panel);
      this.panel = panel;
      this.trigger = trigger;
      this.initialFocus = initialFocus;
      this.side = side;
      this.onClose = onClose;
      this.opened = false;
      panel.classList.add("lx-dialog", "lx-managed-dialog");
      if (side) panel.classList.add("lx-dialog--drawer", `lx-dialog--${side}`);
      name(panel, label);
      if (!panel.hasAttribute("tabindex")) panel.tabIndex = -1;
      if (trigger) {
        aria(trigger, "haspopup", "dialog");
        aria(trigger, "controls", identify(panel, "dialog"));
        this.on(trigger, "click", () => this.open(trigger));
      }
      this.motion = new SurfaceMotion(this, panel, component, component === "C40" ? "dialog" : "panel", (node, progress, settled) => {
        if (node.classList.contains("lx-dialog-exit")) {
          node.firstElementChild.style.opacity = String(progress);
          node = node.lastElementChild;
        }
        node.style.setProperty("--lx-modal-progress", progress);
        node.style.opacity = side || settled ? "" : String(progress);
        node.style.scale = side || settled ? "" : String(.96 + .04 * progress);
        node.style.translate = !side || settled ? "" : side === "bottom" ? `0 ${(1 - progress) * 100}%` : `${(1 - progress) * 100}% 0`;
      });
      const backdrop = event => {
        const rect = panel.getBoundingClientRect();
        return event.target === panel && (event.clientX < rect.left || event.clientX > rect.right || event.clientY < rect.top || event.clientY > rect.bottom);
      };
      this.on(panel, "pointerdown", event => { this.backdropPress = backdrop(event); });
      this.on(panel, "click", event => {
        if (event.target.closest("[data-dialog-close]") || closeOnBackdrop && this.backdropPress && backdrop(event)) this.close();
        this.backdropPress = false;
      });
      this.on(panel, "cancel", event => { event.preventDefault(); this.close(); });
      this.on(panel, "close", () => {
        if (!panel.open && this.opened) this.finishClose(false);
      });
      this.on(panel, "keydown", event => {
        if (event.key !== "Tab" || !this.opened || this.state.dialogs.at(-1) !== this) return;
        const items = stops(panel);
        const active = this.doc.activeElement;
        if (!items.length || !items.includes(active) || active === (event.shiftKey ? items[0] : items.at(-1))) {
          event.preventDefault();
          focus((event.shiftKey ? items.at(-1) : items[0]) ?? panel);
        }
      });
    }
    open(from = this.doc.activeElement) {
      if (this.opened || this.closing || this.listeners.signal.aborted || !this.panel.isConnected) return;
      closePopups(this.doc);
      this.clearModalExit();
      this.returnFocus = from;
      // showModal synchronously focuses a descendant. Publish ownership first so
      // its focus handler can close a parent (and this child) without leaving a modal behind.
      this.opened = true;
      this.state.dialogs.push(this);
      aria(this.panel, "modal", true);
      try {
        this.panel.showModal();
      } catch (error) {
        this.opened = false;
        this.state.dialogs.splice(this.state.dialogs.indexOf(this), 1);
        aria(this.panel, "modal", false);
        this.returnFocus = null;
        throw error;
      }
      if (!this.opened) return;
      const initial = typeof this.initialFocus === "string" ? this.panel.querySelector(this.initialFocus) : this.initialFocus;
      focus(initial && !disabled(initial) ? initial : stops(this.panel)[0] ?? this.panel);
      if (this.opened) this.motion.show(true);
    }
    clearModalExit() {
      this.state.modalExit?.clear();
      this.state.modalExit = null;
    }
    close() { if (this.opened) this.finishClose(true); }
    finishClose(animate, notifications) {
      if (!this.opened || this.closing) return;
      const rootClose = !notifications;
      notifications ??= [];
      this.closing = true;
      this.opened = false;
      const index = this.state.dialogs.indexOf(this);
      this.state.dialogs.splice(index, 1);
      for (const child of this.state.dialogs.slice(index).reverse()) {
        if (this.panel.contains(child.panel) || this.panel.contains(child.returnFocus)) child.finishClose(false, notifications);
      }
      for (const item of [...this.state.items].reverse()) {
        if (this.panel.contains(item.el)) item.close(false);
      }
      aria(this.panel, "modal", false);
      const rect = this.panel.getBoundingClientRect();
      const untransformedWidth = this.panel.offsetWidth;
      const untransformedHeight = this.panel.offsetHeight;
      const isTop = index === this.state.dialogs.length;
      if (isTop) this.clearModalExit();
      this.motion.show(false, animate && !this.state.reduced && isTop ? () => {
        const copy = visualCopy(this.panel);
        const ghost = element(this.doc, "div", "lx-dialog-exit");
        ghost.inert = true;
        aria(ghost, "hidden", true);
        const scrim = element(this.doc, "div", "lx-dialog-scrim");
        scrim.style.background = this.view.getComputedStyle(this.panel, "::backdrop").background;
        const slide = 1 - clamp(this.motion.value, 0, 1);
        const left = this.side === "right" ? rect.left - slide * untransformedWidth
          : this.side ? rect.left : rect.left + (rect.width - untransformedWidth) / 2;
        const top = this.side === "bottom" ? rect.top - slide * untransformedHeight
          : this.side ? rect.top : rect.top + (rect.height - untransformedHeight) / 2;
        Object.assign(copy.style, {inset: "auto", left: `${left}px`, top: `${top}px`,
          width: `${untransformedWidth}px`, height: `${untransformedHeight}px`});
        scopeFrom(ghost, this.panel);
        ghost.append(scrim, copy);
        const host = this.state.dialogs.at(-1)?.panel ?? this.doc.body;
        if (ghost.showPopover) ghost.setAttribute("popover", "manual");
        host.append(ghost);
        // Stay above ordinary stacking contexts even once the live dialog leaves the top layer.
        ghost.showPopover?.();
        mirrorSurface(this.panel, copy, {visualRoot: ghost});
        this.state.modalExit = this.motion;
        return ghost;
      } : null);
      if (this.panel.open) this.panel.close();
      if (this.returnFocus?.isConnected && !disabled(this.returnFocus)) focus(this.returnFocus);
      else if (this.trigger?.isConnected && !disabled(this.trigger)) focus(this.trigger);
      this.returnFocus = null;
      this.closing = false;
      if (!this.listeners.signal.aborted && this.onClose) notifications.push(() => this.onClose());
      if (rootClose) for (const callback of notifications) callback();
    }
    destroy() {
      super.destroy();
      if (this.opened) this.finishClose(false);
      if (this.state.modalExit === this.motion) this.state.modalExit = null;
      this.motion.clear();
    }
  }

  class Drawer extends Dialog {
    constructor(panel, {side = "right", ...options} = {}) { super(panel, {...options, side}); }
  }

  class Tooltip extends Control {
    constructor(trigger, tooltip, {delay = tooltipContract.interaction.hoverDelayMilliseconds} = {}) {
      super(trigger);
      this.el = trigger;
      this.list = tooltip;
      this.opened = this.hoverTrigger = this.hoverTip = this.focused = this.dismissed = false;
      this.delay = delay;
      this.home = this.doc.createComment("lx-tooltip");
      tooltip.before(this.home);
      tooltip.classList.add("lx-tooltip", "lx-floating");
      tooltip.setAttribute("role", "tooltip");
      tooltip.hidden = true;
      this.id = identify(tooltip, "tooltip");
      this.describe(true);
      this.state.items.add(this);
      for (const [node, field] of [[trigger, "hoverTrigger"], [tooltip, "hoverTip"]]) {
        this.on(node, "pointerenter", event => {
          if (event.pointerType === "touch") return;
          if (field === "hoverTrigger" && !this.hoverTrigger) this.dismissed = false;
          this[field] = true;
          this.refresh();
        });
        this.on(node, "pointerleave", event => {
          this[field] = false;
          const next = node === trigger ? tooltip : trigger;
          if (this.opened && next.contains(event.relatedTarget)) {
            this[node === trigger ? "hoverTip" : "hoverTrigger"] = true;
          } else if (this.opened && this.inGap(event)) {
            this.trackGap();
          }
          this.refresh();
        });
      }
      this.on(trigger, "pointerdown", () => this.close(), {capture: true});
      this.on(trigger, "click", () => this.close(), {capture: true});
      this.on(trigger, "focus", () => {
        this.focused = this.state.input === "keyboard";
        if (this.focused) this.dismissed = false;
        this.refresh(this.focused);
      });
      this.on(trigger, "blur", () => { this.focused = false; this.refresh(); });
    }
    describe(value) {
      const ids = (this.el.getAttribute("aria-describedby") ?? "").split(/\s+/).filter(id => id && id !== this.id);
      if (value) ids.push(this.id);
      if (ids.length) aria(this.el, "describedby", ids.join(" "));
      else this.el.removeAttribute("aria-describedby");
    }
    refresh(immediate = false) {
      this.cancelTimer();
      if (this.hoverTrigger || this.hoverTip) this.clearGap();
      const show = this.hoverTrigger || this.hoverTip || this.focused || Boolean(this.gap);
      if (!show) this.dismissed = false;
      if (show && this.dismissed || show === this.opened) return;
      if (immediate && show) {
        this.open();
      } else if (show) {
        this.state.pendingTooltip?.close();
        this.state.pendingTooltip = this;
        this.timer = this.view.setTimeout(() => this.open(), this.delay);
      } else this.close(false);
    }
    inGap(event) {
      const anchor = this.el.getBoundingClientRect(), tip = this.list.getBoundingClientRect();
      const [above, below] = anchor.top < tip.top ? [anchor, tip] : [tip, anchor];
      const gap = below.top - above.bottom;
      if (gap <= 0 || event.clientY < above.bottom || event.clientY > below.top) return false;
      const fraction = (event.clientY - above.bottom) / gap;
      return event.clientX >= above.left + fraction * (below.left - above.left) &&
        event.clientX <= above.right + fraction * (below.right - above.right);
    }
    trackGap() {
      this.clearGap();
      this.gap = new this.view.AbortController();
      const options = {capture: true, signal: this.gap.signal};
      const leave = () => { this.clearGap(); this.refresh(); };
      this.doc.addEventListener("pointermove", event => { if (!this.inGap(event)) leave(); }, options);
      this.doc.documentElement.addEventListener("pointerleave", leave, {signal: this.gap.signal});
    }
    clearGap() {
      this.gap?.abort();
      this.gap = null;
    }
    cancelTimer() {
      this.view.clearTimeout(this.timer);
      if (this.state.pendingTooltip === this) this.state.pendingTooltip = null;
    }
    position() { scopeFrom(this.list, this.el); place(this.list, this.el, {gap: tooltipContract.geometry.gap}); }
    open() {
      this.cancelTimer();
      if (this.opened || this.dismissed || this.listeners.signal.aborted || !this.el.isConnected) return;
      this.state.pendingTooltip?.close();
      this.state.activeTooltip?.close();
      this.state.activeTooltip = this;
      this.opened = true;
      this.state.raise(this);
      portal(this.el).append(this.list);
      this.list.hidden = false;
      this.position();
      this.motion = floatMotion(this, this.list, "C30", "tooltip", 3);
      this.motion.show(true);
    }
    escape() { this.close(); }
    close(dismiss = true) {
      this.cancelTimer();
      this.clearGap();
      if (dismiss) this.dismissed = true;
      this.hoverTip = false;
      if (!this.opened) return;
      this.opened = false;
      if (this.state.activeTooltip === this) this.state.activeTooltip = null;
      this.motion.dispose();
      this.motion = null;
      this.list.hidden = true;
      this.home.after(this.list);
    }
    destroy() { this.close(); this.describe(false); this.home.remove(); super.destroy(); }
  }

  class ToastManager extends Control {
    constructor(root, {limit = 3, placement = "top", dismissLabel = "关闭通知"} = {}) {
      super(root);
      this.root = root;
      this.limit = Math.max(1, limit);
      this.dismissLabel = dismissLabel;
      this.queue = [];
      this.visible = new Map();
      this.exiting = new Set();
      this.region = element(this.doc, "div", "lx-sr-only");
      this.region.setAttribute("role", "status");
      aria(this.region, "live", "polite");
      aria(this.region, "atomic", false);
      this.stack = element(this.doc, "div", "lx-toast-stack");
      this.stack.dataset.placement = placement;
      root.append(this.region, this.stack);
      this.on(this.stack, "click", event => {
        const button = event.target.closest("[data-lx-dismiss]");
        if (!button) return;
        this.dismiss(button.dataset.lxDismiss);
      });
      const pause = event => {
        const entry = this.visible.get(event.target.closest("[data-lx-toast]")?.dataset.lxToast);
        if (entry && !entry.node.contains(event.relatedTarget)) {
          entry[event.type === "focusin" ? "focused" : "hovered"] = true;
          this.view.clearTimeout(entry.timer);
        }
      };
      const resume = event => {
        const entry = this.visible.get(event.target.closest("[data-lx-toast]")?.dataset.lxToast);
        if (entry && !entry.node.contains(event.relatedTarget)) {
          entry[event.type === "focusout" ? "focused" : "hovered"] = false;
          this.arm(entry);
        }
      };
      for (const type of ["focusin", "pointerover"]) this.on(this.stack, type, pause);
      for (const type of ["focusout", "pointerout"]) this.on(this.stack, type, resume);
    }
    show(message, {tone = "info", duration = 4500} = {}) {
      if (this.listeners.signal.aborted) return undefined;
      const id = `toast-${++nextId}`;
      this.queue.push({id, message, tone, duration, origin: this.doc.activeElement});
      this.fill();
      return id;
    }
    fill() {
      while (this.visible.size < this.limit && this.queue.length) {
        const entry = this.queue.shift();
        const node = element(this.doc, "div", "lx-status lx-toast");
        const button = element(this.doc, "button", "lx-button lx-icon-button", "×");
        name(button, this.dismissLabel);
        node.dataset.lxToast = button.dataset.lxDismiss = entry.id;
        node.dataset.tone = entry.tone;
        node.append(element(this.doc, "span", "lx-toast__message", entry.message), button);
        entry.announcement = element(this.doc, "div", "", entry.message);
        this.region.append(entry.announcement);
        this.stack.append(node);
        entry.node = node;
        let leaving = false;
        entry.animation = this.spring("C31", "status", 0, progress => {
          node.style.translate = progress === 1 ? "" : `0 ${(1 - clamp(progress, 0, 1)) * (this.stack.dataset.placement === "bottom" ? 16 : -16)}px`;
          node.style.opacity = progress === 1 ? "" : String(clamp(progress, 0, 1));
          if (leaving && progress === 0) {
            this.stop(entry.animation);
            this.exiting.delete(entry);
            node.remove();
          }
        });
        entry.leave = () => { leaving = true; entry.animation.to(0); };
        this.visible.set(entry.id, entry);
        entry.animation.to(1);
        this.arm(entry);
      }
    }
    arm(entry) {
      this.view.clearTimeout(entry.timer);
      if (entry.duration > 0 && !entry.hovered && !entry.focused) entry.timer = this.view.setTimeout(() => this.dismiss(entry.id), entry.duration);
    }
    dismiss(id) {
      const entry = this.visible.get(id);
      if (!entry) {
        this.queue = this.queue.filter(item => item.id !== id);
        return;
      }
      this.visible.delete(id);
      this.view.clearTimeout(entry.timer);
      entry.announcement.remove();
      const {node} = entry;
      if (node.contains(this.doc.activeElement)) {
        const origin = entry.origin;
        const next = stops(this.stack).find(button => !node.contains(button));
        focus(origin?.isConnected && origin !== this.doc.body && !disabled(origin) ? origin : next);
      }
      node.classList.add("lx-exit-visual");
      node.inert = true;
      aria(node, "hidden", true);
      this.exiting.add(entry);
      entry.leave();
      this.fill();
    }
    destroy() {
      for (const entry of this.visible.values()) this.view.clearTimeout(entry.timer);
      this.visible.clear();
      this.queue.length = 0;
      this.exiting.clear();
      this.region.remove();
      this.stack.remove();
      super.destroy();
    }
  }

  class Splitter extends Control {
    constructor(root, {handle = root.querySelector("[data-splitter]"), primary = root.firstElementChild,
      min = 0, max = Infinity, value, step = 12, orientation = "vertical", label, decrease, increase, onChange} = {}) {
      super(root);
      this.root = root;
      this.handle = handle;
      this.primary = primary;
      this.min = min;
      this.max = max;
      this.onChange = onChange;
      this.buttons = [[decrease, -1], [increase, 1]];
      this.vertical = orientation === "vertical";
      root.classList.add("lx-splitter");
      root.dataset.splitOrientation = orientation;
      handle.classList.add("lx-splitter-handle");
      handle.tabIndex = 0;
      handle.setAttribute("role", "separator");
      aria(handle, "orientation", orientation);
      aria(handle, "controls", identify(primary, "pane"));
      if (label) name(handle, label);
      else if (!handle.hasAttribute("aria-label") && !handle.hasAttribute("aria-labelledby")) aria(handle, "labelledby", primary.id);
      this.initial = value ?? (this.vertical ? primary.offsetWidth : primary.offsetHeight);
      this.setValue(this.initial, false);
      for (const [button, direction] of this.buttons) {
        if (!button) continue;
        button.type = "button";
        name(button, button.getAttribute("aria-label") || (direction < 0 ? "缩小主面板" : "扩大主面板"));
        this.on(button, "click", () => { if (!disabled(button)) this.setValue(this.value + step * direction); });
      }
      this.on(handle, "pointerdown", event => {
        if (event.button !== 0 || this.drag || disabled(handle)) return;
        const direction = this.vertical && this.view.getComputedStyle(root).direction === "rtl" ? -1 : 1;
        this.drag = {id: event.pointerId, at: this.point(event), value: this.value, direction};
        handle.setPointerCapture?.(event.pointerId);
        focus(handle);
        event.preventDefault();
      });
      this.on(handle, "pointermove", event => {
        if (this.drag?.id === event.pointerId) this.setValue(this.drag.value + (this.point(event) - this.drag.at) * this.drag.direction);
      });
      for (const type of ["pointerup", "pointercancel", "lostpointercapture"]) this.on(handle, type, event => {
        if (this.drag?.id === event.pointerId) this.endDrag();
      });
      this.on(handle, "dblclick", () => { if (!disabled(handle)) this.setValue(this.initial); });
      this.on(handle, "keydown", event => {
        if (disabled(handle)) return;
        const rtl = this.vertical && this.view.getComputedStyle(root).direction === "rtl";
        const negative = this.vertical ? rtl ? "ArrowRight" : "ArrowLeft" : "ArrowUp";
        const positive = this.vertical ? rtl ? "ArrowLeft" : "ArrowRight" : "ArrowDown";
        const target = {Home: this.min, End: this.bound(), [negative]: this.value - step, [positive]: this.value + step}[event.key];
        if (target === undefined) return;
        event.preventDefault();
        this.setValue(target);
      });
      if (this.view.ResizeObserver) {
        this.resize = new this.view.ResizeObserver(() => this.setValue(this.value, false));
        this.resize.observe(root);
      }
    }
    point(event) { return this.vertical ? event.clientX : event.clientY; }
    bound() {
      const style = this.view.getComputedStyle(this.root);
      const dimension = this.vertical ? this.root.clientWidth : this.root.clientHeight;
      const handle = this.vertical ? this.handle.offsetWidth : this.handle.offsetHeight;
      const gap = Number.parseFloat(this.vertical ? style.columnGap : style.rowGap) || 0;
      return Math.max(this.min, Math.min(this.max, dimension ? dimension - handle - 2 * gap : this.max));
    }
    setValue(value, notify = true) {
      if (this.listeners.signal.aborted || !Number.isFinite(value)) return;
      const max = this.bound();
      const next = clamp(value, this.min, max);
      const changed = next !== this.value;
      this.value = next;
      aria(this.handle, "valuemin", this.min);
      if (Number.isFinite(max)) aria(this.handle, "valuemax", max);
      else this.handle.removeAttribute("aria-valuemax");
      aria(this.handle, "valuenow", next);
      aria(this.handle, "valuetext", `${Math.round(next)} px`);
      for (const [button, direction] of this.buttons) {
        if (button) aria(button, "disabled", direction < 0 ? next <= this.min : next >= max);
      }
      if (changed) {
        this.root.style.setProperty("--lx-split-primary", `${next}px`);
        if (notify) this.onChange?.(next);
      }
    }
    endDrag() {
      const drag = this.drag;
      this.drag = null;
      if (drag && this.handle.hasPointerCapture?.(drag.id)) this.handle.releasePointerCapture(drag.id);
    }
    destroy() { this.endDrag(); this.resize?.disconnect(); super.destroy(); }
  }

  class ReorderList extends Control {
    constructor(root, {onChange, live} = {}) {
      super(root);
      this.root = root;
      this.onChange = onChange;
      this.positions = new Map();
      this.live = live ?? element(this.doc, "div", "lx-sr-only");
      if (!live) root.after(this.live);
      this.ownsLive = !live;
      this.live.setAttribute("role", "status");
      aria(this.live, "live", "polite");
      root.classList.add("lx-reorder");
      this.sync();
      this.on(root, "click", event => {
        const button = event.target.closest("[data-reorder-move]");
        if (!button || disabled(button)) return;
        this.move(button.closest("[data-reorder-item]"), Number(button.dataset.reorderMove));
      });
      this.on(root, "keydown", event => {
        if (event.key === "Escape" && this.drag) {
          event.preventDefault();
          this.finish(false);
          return;
        }
        const handle = event.target.closest("[data-reorder-handle]");
        if (!handle || !["ArrowUp", "ArrowDown"].includes(event.key)) return;
        event.preventDefault();
        this.move(handle.closest("[data-reorder-item]"), event.key === "ArrowUp" ? -1 : 1);
      });
      this.on(root, "pointerdown", event => this.press(event));
      this.on(root, "pointermove", event => this.follow(event));
      this.on(root, "pointerup", event => {
        if (this.drag?.id !== event.pointerId) return;
        const rect = root.getBoundingClientRect();
        const inside = event.clientX >= rect.left && event.clientX <= rect.right && event.clientY >= rect.top && event.clientY <= rect.bottom;
        if (inside) this.follow(event);
        this.finish(inside);
      });
      for (const type of ["pointercancel", "lostpointercapture"]) this.on(root, type, event => {
        if (this.drag?.id === event.pointerId) this.finish(false);
      });
    }
    items() { return [...this.root.children].filter(node => node.hasAttribute("data-reorder-item")); }
    sync() {
      const items = this.items();
      for (const [index, item] of items.entries()) {
        for (const button of elements(item, "[data-reorder-handle],[data-reorder-move]")) {
          const direction = Number(button.dataset.reorderMove);
          const label = item.dataset.reorderLabel ?? item.dataset.reorderItem;
          button.type = "button";
          if (!button.hasAttribute("aria-label")) name(button, `${direction ? direction < 0 ? "上移" : "下移" : "拖动"} ${label}`);
          if (direction) aria(button, "disabled", index + direction < 0 || index + direction >= items.length);
        }
      }
    }
    rects(items = this.items()) { return new Map(items.map(item => [item, item.getBoundingClientRect()])); }
    settle(item, start, target = 0, velocity) {
      let animation = this.positions.get(item);
      if (start !== undefined) {
        if (animation) this.stop(animation);
        animation = null;
      }
      if (!animation) {
        animation = this.spring("C39", "item", (start ?? 0) / 100, progress => {
          item.style.translate = progress === 0 ? "" : `0 ${progress * 100}px`;
        });
        this.positions.set(item, animation);
      }
      animation.to(target / 100, velocity === undefined ? undefined : velocity / 100);
    }
    clearPositions() {
      for (const [item, animation] of this.positions) {
        this.stop(animation);
        item.style.translate = "";
      }
      this.positions.clear();
    }
    press(event) {
      const handle = event.target.closest("[data-reorder-handle]");
      if (!handle || disabled(handle) || event.button !== 0 || this.drag) return;
      const items = this.items();
      const item = handle.closest("[data-reorder-item]");
      if (!items.includes(item)) return;
      this.clearPositions();
      this.drag = {id: event.pointerId, handle, item, anchor: event.clientY, last: event.clientY, time: event.timeStamp,
        items, rects: this.rects(items), index: items.indexOf(item), velocity: 0, from: items.indexOf(item)};
      handle.setPointerCapture?.(event.pointerId);
      focus(handle);
      item.dataset.dragging = "true";
      event.preventDefault();
    }
    follow(event) {
      const drag = this.drag;
      if (drag?.id !== event.pointerId) return;
      const dy = event.clientY - drag.anchor;
      const elapsed = event.timeStamp - drag.time;
      if (elapsed > 0 && (event.clientY !== drag.last || elapsed >= 80)) drag.velocity = (event.clientY - drag.last) * 1000 / elapsed;
      drag.last = event.clientY;
      drag.time = event.timeStamp;
      drag.item.style.translate = `0 ${dy}px`;
      const origin = drag.rects.get(drag.item);
      const center = origin.top + origin.height / 2 + dy;
      const target = drag.items.filter(item => item !== drag.item).findIndex(item => {
        const rect = drag.rects.get(item);
        return center < rect.top + rect.height / 2;
      });
      const index = target < 0 ? drag.items.length - 1 : target;
      if (drag.index === index) return;
      drag.index = index;
      const gap = Number.parseFloat(this.view.getComputedStyle(this.root).rowGap) || 0;
      drag.items.forEach((item, at) => {
        if (at === drag.from) return;
        const shift = at > drag.from && at <= index ? -origin.height - gap : at < drag.from && at >= index ? origin.height + gap : 0;
        item.toggleAttribute("data-drop-target", at === index && index !== drag.from);
        this.settle(item, undefined, shift);
      });
    }
    finish(commit) {
      const drag = this.drag;
      if (!drag) return;
      this.drag = null;
      if (drag.handle.hasPointerCapture?.(drag.id)) drag.handle.releasePointerCapture(drag.id);
      delete drag.item.dataset.dragging;
      for (const item of drag.items) item.removeAttribute("data-drop-target");
      const velocity = this.view.performance.now() - drag.time < 80 ? drag.velocity : 0;
      this.reorder(drag.item, commit ? drag.index : drag.from, velocity);
    }
    move(item, direction) {
      if (this.drag || this.listeners.signal.aborted) return;
      const items = this.items();
      const index = items.indexOf(item);
      if (index >= 0 && Number.isInteger(direction)) this.reorder(item, clamp(index + direction, 0, items.length - 1));
    }
    reorder(item, index, velocity = 0) {
      const items = this.items();
      const from = items.indexOf(item);
      const before = this.rects(items);
      const active = this.doc.activeElement;
      this.clearPositions();
      item.style.translate = "";
      if (index !== from) {
        items.splice(from, 1);
        this.root.insertBefore(item, items[index] ?? null);
        if (item.contains(active)) focus(active);
      }
      const after = this.rects();
      for (const [node, rect] of after) {
        const dy = before.get(node).top - rect.top;
        if (dy) this.settle(node, dy, 0, node === item ? clamp(velocity, -2000, 2000) : undefined);
      }
      this.sync();
      if (index !== from) {
        this.live.textContent = `${item.dataset.reorderLabel ?? item.dataset.reorderItem}：第 ${index + 1} 项，共 ${after.size} 项`;
        this.onChange?.(this.items().map(node => node.dataset.reorderItem));
      }
    }
    destroy() {
      if (this.drag) this.finish(false);
      this.clearPositions();
      if (this.ownsLive) this.live.remove();
      super.destroy();
    }
  }

  class CommandPalette extends Dialog {
    constructor(panel, {input = panel.querySelector("[data-command-search]"), results = panel.querySelector("[data-command-results]"),
      commands = [], emptyText = "没有匹配的命令", onAction, ...options} = {}) {
      super(panel, {...options, initialFocus: input, component: "C40"});
      this.input = input;
      this.results = results;
      this.commands = commands;
      this.emptyText = emptyText;
      this.onAction = onAction;
      this.active = -1;
      this.composing = false;
      input.classList.add("lx-input");
      input.setAttribute("role", "combobox");
      aria(input, "autocomplete", "list");
      aria(input, "controls", identify(results, "commands"));
      aria(input, "expanded", false);
      results.setAttribute("role", "listbox");
      name(results, options.label || "命令结果");
      this.empty = element(this.doc, "p", "lx-empty");
      this.empty.setAttribute("role", "status");
      results.after(this.empty);
      this.on(input, "compositionstart", () => { this.composing = true; });
      this.on(input, "compositionend", () => { this.composing = false; this.render(); });
      this.on(input, "input", event => { if (!this.composing && !composing(event)) this.render(); });
      this.on(input, "keydown", event => this.key(event));
      this.on(results, "pointerdown", event => {
        if (event.target.closest("[data-index]")) event.preventDefault();
      });
      this.on(results, "click", event => {
        const option = event.target.closest("[data-index]");
        if (option) this.execute(Number(option.dataset.index));
      });
    }
    open(from) {
      if (this.opened || this.listeners.signal.aborted) return;
      this.input.value = "";
      this.render();
      super.open(from);
      aria(this.input, "expanded", this.opened && !this.results.hidden);
    }
    render() {
      const query = this.input.value.trim().toLocaleLowerCase();
      this.matches = this.commands.filter(command => [command.label, ...(command.keywords ?? [])].some(text => text.toLocaleLowerCase().includes(query)));
      this.results.replaceChildren(...this.matches.map((command, index) => {
        const row = element(this.doc, "div", "lx-option", command.label);
        row.id = `${this.results.id}-${index}`;
        row.dataset.index = index;
        row.setAttribute("role", "option");
        aria(row, "disabled", Boolean(command.disabled));
        return row;
      }));
      this.results.hidden = !this.matches.length;
      this.empty.textContent = this.matches.length ? "" : this.emptyText;
      this.empty.hidden = Boolean(this.matches.length);
      if (this.opened) aria(this.input, "expanded", !this.results.hidden);
      this.highlight(this.matches.findIndex(command => !command.disabled));
    }
    highlight(index) {
      this.active = index;
      for (const [at, row] of [...this.results.children].entries()) {
        row.dataset.active = String(at === index);
        aria(row, "selected", at === index);
      }
      const row = this.results.children[index];
      if (row) {
        aria(this.input, "activedescendant", row.id);
        if (this.opened) reveal(this.results, row);
      } else this.input.removeAttribute("aria-activedescendant");
    }
    key(event) {
      if (!this.opened || this.composing || composing(event)) return;
      if (event.key === "Enter" && this.active >= 0) {
        event.preventDefault();
        this.execute(this.active);
      } else if (["ArrowUp", "ArrowDown"].includes(event.key)) {
        event.preventDefault();
        const next = nextIndex([...this.results.children], this.active, event.key, false);
        if (next >= 0) this.highlight(next);
      }
    }
    execute(index) {
      const command = this.matches?.[index];
      if (!this.opened || !command || command.disabled) return;
      this.close();
      this.onAction?.(command.id, command);
      command.run?.();
    }
    finishClose(animate, notifications) {
      aria(this.input, "expanded", false);
      this.highlight(-1);
      super.finishClose(animate, notifications);
    }
    destroy() { super.destroy(); this.empty.remove(); }
  }

  function closePopups(doc = globalThis.document) {
    for (const item of [...(documents.get(doc)?.items ?? [])].reverse()) item.close(false);
  }

  function setReducedMotion(reduced, doc = globalThis.document) {
    if (reduced) reducedDocuments.add(doc);
    else reducedDocuments.delete(doc);
    doc.documentElement.toggleAttribute("data-lx-reduced-motion", reduced);
    documents.get(doc)?.notify();
  }

  globalThis.LixingComponents = Object.freeze({
    version: componentVersion, definitionDigest: componentDigest,
    WindowBar, Disclosure, Accordion, CollapseRail, Popover, Select, Menu, SplitButton, Switch, Segments, Combobox,
    NumberStepper, DropZone, Tabs, Tree, Dialog, Drawer, Tooltip, ToastManager, Splitter, ReorderList,
    CommandPalette, SupportButton, SupportDevelopment, disclosure, closePopups, setReducedMotion,
  });
  if (globalThis.document) trackInput(globalThis.document);
})();
})();
