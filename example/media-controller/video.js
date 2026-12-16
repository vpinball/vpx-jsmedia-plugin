import { Container, Graphics, Rectangle, Sprite, Texture, TilingSprite } from 'pixi.js';
import { at, blink, bump } from 'jsmedia/ui';

const HOLES = 8;
const SPEED = 0.55;
const GAP = 0.6;
const JUMP = 0.55;
const SETTLE = 0.75;
const RUN = 0, LEAP = 1, FALL = 2;

export function video({ W, H, text, images, sounds, on, trigger }) {
   const s = new Container();
   const ground = H * 0.74;
   const x = W * 0.2;
   const width = W * 0.09;
   const frame = (row, i) => new Texture({ source: images.runner.source, frame: new Rectangle(i * 180, row * 150, 180, 150) });
   const frames = [8, 10, 10].map((count, row) => Array.from({ length: count }, (_, i) => frame(row, i)));

   const sky = new Sprite(images.graveyard);
   sky.width = W;
   sky.height = H;
   const floor = new TilingSprite({ texture: images.ground, width: W, height: H - ground });
   floor.y = ground;
   floor.tileScale.set((H - ground) / images.ground.height);
   const pits = new Graphics();
   const runner = at(new Sprite(frames[RUN][0]), x, ground + H * 0.02);
   runner.anchor.set(0.5, 1);
   runner.scale.set((H * 0.3) / 150);
   const title = at(text('MINI GAME', 0.16, '#40e0ff'), W / 2, H * 0.2);
   const hint = at(text('PRESS ACTION TO START', 0.09, '#ffd040'), W / 2, H * 0.36);
   const count = at(text('0', 0.14), W * 0.9, H * 0.2);
   s.addChild(sky, floor, pits, runner, title, hint, count);
   blink(hint, { low: 0.55, duration: 0.4 });

   const holes = Array.from({ length: HOLES }, (_, i) => ({ x: W * (1.2 + i * GAP), passed: false }));
   let air = -1;
   let cleared = 0;
   let waiting = true;
   let over = false;
   let fallen = -1;
   let time = 0;
   let step = -1;

   const draw = () => {
      pits.clear();
      for (const hole of holes) pits.rect(hole.x - width / 2, ground, width, H - ground).fill({ color: 0x0b1420 });
   };

   const finish = (words, fill) => {
      over = true;
      title.text = words;
      title.style.fill = fill;
      hint.visible = false;
      bump(title, 1.6, 0.4);
      setTimeout(() => trigger('video_done'), 1500);
   };

   const off = on('video_jump', () => {
      if (waiting) {
         if (time < SETTLE) return;
         waiting = false;
         hint.text = 'FLIPPERS TO JUMP';
         hint.scale.set(0.75);
         hint.style.fill = '#ffffff';
         return sounds.play('land');
      }
      if (over || air >= 0) return;
      air = 0;
      sounds.play('jump');
   });
   sounds.duck(60, { level: 0.15 });
   s.stop = () => {
      off();
      sounds.restore();
   };

   s.update = (dt) => {
      time += dt;
      if (waiting) return;
      if (fallen >= 0) {
         fallen += dt;
         runner.texture = frames[FALL][Math.min(9, Math.floor(fallen * 14))];
         runner.y = Math.min(H * 1.1, runner.y + H * 0.5 * dt);
      }
      if (over) return;
      if (air >= 0) {
         air += dt / JUMP;
         runner.y = ground + H * 0.02 - Math.sin(Math.PI * Math.min(air, 1)) * H * 0.3;
         runner.texture = frames[LEAP][Math.min(9, Math.floor(air * 10))];
         if (air >= 1) {
            air = -1;
            sounds.play('land');
         }
      } else {
         const frame = Math.floor(time * 14) % 8;
         if (frame !== step && frame % 4 === 0) sounds.play('step', { rate: frame ? 0.9 : 1.1 });
         step = frame;
         runner.texture = frames[RUN][frame];
      }
      floor.tilePosition.x -= W * SPEED * dt;
      for (const hole of holes) {
         hole.x -= W * SPEED * dt;
         if (hole.passed || hole.x > x) continue;
         hole.passed = true;
         if (air < 0) {
            sounds.play('fall');
            fallen = 0;
            draw();
            return finish('CRASH', '#ff4040');
         }
         cleared += 1;
         count.text = String(cleared);
         bump(count, 1.4, 0.3);
         trigger('video_jumped');
         if (cleared === HOLES) finish('CLEARED', '#80f0a0');
      }
      draw();
   };
   draw();
   return s;
}
