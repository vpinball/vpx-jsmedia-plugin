const back = (k) => (t) => 1 + (k + 1) * (t - 1) ** 3 + k * (t - 1) ** 2;
const bounce = (t) => {
   const n = 7.5625, d = 2.75;
   if (t < 1 / d) return n * t * t;
   if (t < 2 / d) return n * (t -= 1.5 / d) * t + 0.75;
   if (t < 2.5 / d) return n * (t -= 2.25 / d) * t + 0.9375;
   return n * (t -= 2.625 / d) * t + 0.984375;
};
const eases = {
   none: (t) => t,
   'power2.out': (t) => 1 - (1 - t) ** 2,
   'power3.out': (t) => 1 - (1 - t) ** 3,
   'expo.out': (t) => (t >= 1 ? 1 : 1 - 2 ** (-10 * t)),
   'sine.inOut': (t) => 0.5 - Math.cos(Math.PI * t) / 2,
   'bounce.out': bounce,
};
const easeOf = (name = 'power2.out') => {
   const overshoot = /^back\.out(?:\(([\d.]+)\))?$/.exec(name);
   return overshoot ? back(Number(overshoot[1] ?? 1.7)) : eases[name] ?? eases['power2.out'];
};
const SETTINGS = new Set(['duration', 'delay', 'ease', 'repeat', 'yoyo', 'onUpdate', 'onComplete']);

const live = new Set();
let last = 0;
let running = false;

const frame = (now) => {
   const dt = last ? Math.min(0.25, (now - last) / 1000) : 0;
   last = now;
   for (const t of [...live]) t.step(dt);
   if (live.size) requestAnimationFrame(frame);
   else running = false;
};
const start = (t) => {
   live.add(t);
   if (running) return t;
   running = true;
   last = 0;
   requestAnimationFrame(frame);
   return t;
};

class Tween {
   constructor(target, from, to, vars) {
      Object.assign(this, { target, from, to, elapsed: -(vars.delay ?? 0), duration: vars.duration ?? 0.5, ease: easeOf(vars.ease), repeat: vars.repeat ?? 0, yoyo: !!vars.yoyo, onUpdate: vars.onUpdate, onComplete: vars.onComplete, played: 0 });
   }
   step(dt) {
      this.elapsed += dt;
      if (this.elapsed < 0) return;
      const done = this.elapsed >= this.duration;
      let p = this.duration > 0 ? Math.min(1, this.elapsed / this.duration) : 1;
      if (this.yoyo && this.played % 2) p = 1 - p;
      const e = this.ease(p);
      for (const key in this.to) this.target[key] = this.from[key] + (this.to[key] - this.from[key]) * e;
      this.onUpdate?.();
      if (!done) return;
      if (this.repeat < 0 || this.played < this.repeat) {
         this.played++;
         this.elapsed -= this.duration;
         return;
      }
      live.delete(this);
      this.onComplete?.();
   }
   kill() {
      live.delete(this);
   }
}

const values = (vars) => Object.fromEntries(Object.entries(vars).filter(([key]) => !SETTINGS.has(key)));
const current = (target, keys) => Object.fromEntries(Object.keys(keys).map((key) => [key, target[key]]));

export const tween = {
   to(target, vars) {
      const to = values(vars);
      return start(new Tween(target, current(target, to), to, vars));
   },
   from(target, vars) {
      const from = values(vars);
      const to = current(target, from);
      Object.assign(target, from);
      return start(new Tween(target, from, to, vars));
   },
   fromTo(target, fromVars, toVars) {
      const to = values(toVars);
      Object.assign(target, fromVars);
      return start(new Tween(target, { ...fromVars }, to, toVars));
   },
   delayedCall(seconds, call) {
      return start(new Tween({}, {}, {}, { duration: 0, delay: seconds, onComplete: call }));
   },
   killTweensOf(target) {
      for (const t of [...live]) if (t.target === target) live.delete(t);
   },
};
