import { Container, Graphics, Rectangle, Sprite, Texture } from 'pixi.js';
import { tween } from 'jsmedia/tween';
import { at, blink, bump, panel, score } from 'jsmedia/ui';
import { video } from './video.js';

const PLAIN = { glow: false };

const framed = ({ W, H }, fill = 0x05060a, alpha = 1) => {
   const s = new Container();
   s.addChild(panel(W, H, fill, alpha), new Graphics().roundRect(6, 6, W - 12, H - 12, 22).stroke({ color: 0xffb020, width: 6 }));
   return s;
};

const idle = (prompt) => (game) => {
   const { W, H, text, images } = game;
   const s = framed(game);
   const words = at(text(prompt, 0.13, '#ffffff', PLAIN), W * 0.66, H * 0.68);
   s.addChild(at(text('JS MEDIA', 0.17, '#ffd040', PLAIN), W * 0.66, H * 0.34), words);
   blink(words, { low: 0.25, duration: 0.5 });

   let runner = null;
   let frames = [];
   let time = 0;
   s.update = (dt) => {
      if (!images.runner) return;
      if (!runner) {
         frames = Array.from({ length: 8 }, (_, i) => new Texture({ source: images.runner.source, frame: new Rectangle(i * 180, 0, 180, 150) }));
         runner = at(new Sprite(frames[0]), W * 0.22, H * 0.78);
         runner.anchor.set(0.5, 1);
         runner.scale.set((H * 0.6) / 150);
         s.addChild(runner);
      }
      time += dt;
      runner.texture = frames[Math.floor(time * 14) % 8];
   };
   return s;
};

const banner = (words, fill, tint) => (game) => {
   const { W, H, text } = game;
   const s = framed(game, 0x05060a, 0.92);
   const flash = panel(W, H, tint);
   const title = at(text(words, 0.24, fill, PLAIN), W / 2, H / 2);
   s.addChild(flash, title);
   tween.to(flash, { alpha: 0, duration: 0.8 });
   bump(title, 2.5, 0.5);
   return s;
};

function game(game) {
   const { W, H, text, state } = game;
   const s = framed(game);
   const r = H * 0.36;
   const ring = at(new Graphics(), W * 0.24, H * 0.5);
   const count = at(text('0', 0.3, '#ffffff', PLAIN), W * 0.24, H * 0.47);
   const of = at(text('', 0.08, '#9aa6c8', PLAIN), W * 0.24, H * 0.66);
   const points = at(text('0', 0.22, '#ffffff', PLAIN), W * 0.69, H * 0.5);
   const ball = at(text('', 0.1, '#80c0ff', PLAIN), W * 0.69, H * 0.8);
   s.addChild(ring, count, of, at(text('SPINS TO JACKPOT', 0.085, '#ffd040', PLAIN), W * 0.69, H * 0.2), points, ball);

   const shown = { fill: 0 };
   let spins = -1;
   const draw = () => {
      ring.clear().circle(0, 0, r).stroke({ color: 0x1c2234, width: 22 });
      if (shown.fill > 0) ring.moveTo(0, -r).arc(0, 0, r, -Math.PI / 2, -Math.PI / 2 + Math.PI * 2 * Math.min(1, shown.fill)).stroke({ color: 0xffb020, width: 22, cap: 'round' });
   };
   draw();
   s.update = () => {
      ball.text = 'BALL ' + state.ball;
      points.text = score(state.shown);
      count.text = String(state.spins);
      of.text = 'OF ' + state.goal;
      if (state.spins === spins) return;
      tween.to(shown, { fill: state.spins / state.goal, duration: 0.3, ease: 'power2.out', onUpdate: draw });
      if (state.spins > spins && spins >= 0) bump(count, 1.25, 0.3);
      spins = state.spins;
   };
   return s;
}

export const mini = {
   boot: idle('STARTING'),
   attract: idle('PRESS START'),
   game,
   video,
   bonus: banner('BONUS', '#40e0ff', 0x40e0ff),
   jackpot: banner('JACKPOT', '#ffdd00', 0xffd040),
   game_over: banner('GAME OVER', '#ff4040', 0xff4040),
};
