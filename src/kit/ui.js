import { Application, Graphics, Text } from 'pixi.js';
import { tween } from './tween.js';

export async function createScreen({ name, width, height, background = 0x000000 }) {
   const app = new Application();
   await app.init({ width, height, preference: 'webgpu', background, antialias: true });
   if (name) jsrt.setScreen(app.canvas, name);
   else {
      document.body.appendChild(app.canvas);
      jsrt.setScreen(app.canvas);
   }
   return app;
}

export function label(text, size, fill = '#ffffff', { glow = true, align = 'center', weight = 'bold' } = {}) {
   const style = { fontFamily: 'Arial', fontWeight: weight, fontSize: Math.round(size), fill, align, padding: 28 };
   if (glow) Object.assign(style, { stroke: { color: 0x000000, width: Math.max(2, size * 0.04) }, dropShadow: { color: fill, blur: 14, distance: 0, alpha: 0.7 } });
   const t = new Text({ text, style });
   t.anchor.set(0.5);
   return t;
}

export function at(node, x, y) {
   node.position.set(x, y);
   return node;
}

export function panel(width, height, color, alpha = 1) {
   return new Graphics().rect(0, 0, width, height).fill({ color, alpha });
}

export const score = (value) => Math.floor(value).toLocaleString('en-US');

export function popIn(node, { from = 0.2, duration = 0.35, ease = 'back.out(3)', delay = 0 } = {}) {
   return tween.from(node.scale, { x: from, y: from, duration, ease, delay });
}

export function bump(node, to = 1.15, duration = 0.4) {
   return tween.fromTo(node.scale, { x: to, y: to }, { x: 1, y: 1, duration, ease: 'back.out(3)' });
}

export function blink(node, { low = 0.2, duration = 0.45 } = {}) {
   tween.killTweensOf(node);
   node.alpha = 1;
   return tween.to(node, { alpha: low, duration, yoyo: true, repeat: -1 });
}

export function fadeIn(node, duration = 0.4, delay = 0) {
   return tween.from(node, { alpha: 0, duration, delay });
}

export function killTweens(node) {
   tween.killTweensOf(node);
   if (node.scale) tween.killTweensOf(node.scale);
   for (const child of node.children ?? []) killTweens(child);
}

export function carousel(pages, seconds, onShow) {
   let index = -1;
   let timer = null;
   const show = () => {
      index = (index + 1) % pages.length;
      pages.forEach((page, i) => {
         tween.killTweensOf(page);
         tween.to(page, { alpha: i === index ? 1 : 0, duration: 0.6 });
      });
      onShow?.(index);
      timer = tween.delayedCall(seconds, show);
   };
   pages.forEach((page) => { page.alpha = 0; });
   show();
   return { stop: () => timer?.kill() };
}
