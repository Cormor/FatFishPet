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
