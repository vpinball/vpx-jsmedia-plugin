import { Container, Graphics, Sprite } from 'pixi.js';
import { ShockwaveFilter } from 'pixi-filters';
import { startGame } from 'jsmedia/kit';
import { tween } from 'jsmedia/tween';
import { at, blink, bump, carousel, fadeIn, panel, popIn, score } from 'jsmedia/ui';
import { mini } from './mini.js';
import { PlasmaFilter } from './plasma.js';

const TITLE = 'JS MEDIA';
const SUBTITLE = 'EXAMPLE TABLE';

function smallScreenPointer({ W, H, text }) {
   const s = new Container();
   const a = H * 0.07;
   const from = { x: W * 0.78, y: H * 0.58 }, to = { x: W * 0.86, y: H * 0.9 };
   const chevrons = Array.from({ length: 3 }, (_, i) => {
      const k = i / 2;
      const c = at(new Graphics().poly([-a, -a, -a * 0.3, -a, a * 0.7, 0, -a * 0.3, a, -a, a, 0, 0]).fill({ color: 0xffd040 }).stroke({ color: 0x000000, width: 4 }), from.x + (to.x - from.x) * k, from.y + (to.y - from.y) * k);
      c.rotation = Math.atan2(to.y - from.y, to.x - from.x);
      c.size = 0.7 + k * 0.5;
      return c;
   });
   const words = at(text('WATCH THE SMALL SCREEN', 0.055, '#ffffff'), W * 0.42, H * 0.76);
   s.addChild(...chevrons, words);

   let time = 0;
   s.update = (dt) => {
      time += dt;
      chevrons.forEach((c, i) => {
         const lit = Math.max(0, Math.sin((time * 1.4 - i * 0.22) * Math.PI * 2));
         c.alpha = 0.25 + 0.75 * lit;
         c.scale.set(c.size * (1 + 0.25 * lit));
      });
   };
   return s;
}

const scoreSlide = ({ colors, title, fill, pointAside = false }) => ({ app, W, H, text, state, players }) => {
   const s = new Container();
   const bg = new Container();
   bg.addChild(panel(W, H, 0x000000, 0));
   const plasma = new PlasmaFilter({ colorA: colors[0], colorB: colors[1], intensity: 0.8 });
   bg.filters = [plasma];
   bg.filterArea = app.screen;
   const head = at(text(title(state), 0.07, fill), W / 2, H * 0.2);
   const points = at(text('0', 0.2), W / 2, H * 0.5);
   const ball = at(text('BALL ' + state.ball, 0.05, '#80c0ff'), W / 2, H * 0.82);
   s.addChild(bg, head, points, ball);
   const pointer = pointAside ? smallScreenPointer({ W, H, text }) : null;
   if (pointer) {
      points.y = H * 0.42;
      ball.visible = false;
      s.addChild(pointer);
   }
   const row = new Container();
   s.addChild(row);
   const others = () => {
      const numbers = Object.keys(players);
      if (pointer || numbers.length < 2) return void (row.visible = false);
      row.visible = true;
      ball.y = H * 0.74;
      if (row.children.length !== numbers.length) {
         row.removeChildren().forEach((child) => child.destroy());
         numbers.forEach((n, i) => row.addChild(at(text('', 0.055), (W * (i + 1)) / (numbers.length + 1), H * 0.9)));
      }
      numbers.forEach((n, i) => {
         const mine = Number(n) === state.player;
         row.children[i].text = `P${n}  ${score(mine ? state.shown : players[n].score ?? 0)}`;
         row.children[i].style.fill = mine ? '#ffd040' : '#8090b0';
      });
   };
   s.update = (dt) => {
      plasma.time += dt * 0.5;
      pointer?.update(dt);
      others();
      head.text = title(state);
      points.text = score(state.shown);
      ball.text = 'BALL ' + state.ball;
   };
   s.onScore = (gained) => bump(points, gained >= 1000000 ? 1.5 : 1.15);
   return s;
};

const slides = {
   attract({ W, H, text, state, videos }) {
      const s = new Container();
      const video = new Sprite(videos.attract);
      video.width = W;
      video.height = H;
      s.addChild(video, panel(W, H, 0x000000, 0.4));

      const title = new Container();
      const name = at(text(TITLE, 0.2, '#ffd040'), W / 2, H * 0.36);
      title.addChild(name, at(text(SUBTITLE, 0.07, '#ffffff'), W / 2, H * 0.52));

      const rules = new Container();
      rules.addChild(at(text('HOW TO PLAY', 0.09, '#40e0ff'), W / 2, H * 0.2));
      [['SPINNER', '100 A SPIN'], ['25 SPINS', '5,000 JACKPOT'], ['SAUCER', 'MINI GAME']].forEach(([what, worth], i) => {
         const y = H * (0.38 + i * 0.13);
         rules.addChild(at(text(what, 0.065, '#ffffff'), W * 0.3, y), at(text(worth, 0.065, '#ffd040'), W * 0.7, y));
      });

      const scores = new Container();
      scores.addChild(at(text('HIGH SCORE', 0.07, '#40e0ff'), W / 2, H * 0.2), at(text(score(state.best), 0.15, '#ffd040'), W / 2, H * 0.36),
         at(text('LAST GAME', 0.055, '#80c0ff'), W / 2, H * 0.55), at(text(score(state.last), 0.09, '#ffffff'), W / 2, H * 0.66));

      const credits = new Container();
      credits.addChild(at(text('BUILT WITH', 0.055, '#80c0ff'), W / 2, H * 0.2), at(text('VISUAL PINBALL', 0.1, '#ffffff'), W / 2, H * 0.34),
         at(text('GLF  ·  JS MEDIA', 0.08, '#ffd040'), W / 2, H * 0.48), at(text('PIXI  ·  WEBGPU  ·  WEBAUDIO', 0.05, '#c0c8e0'), W / 2, H * 0.61),
         at(text('MINI GAME AFTER FLEXDMD', 0.04, '#80c0ff'), W / 2, H * 0.71));

      const press = at(text('PRESS START', 0.07), W / 2, H * 0.84);
      s.addChild(title, rules, scores, credits, press);
      blink(press);
      s.stop = carousel([title, rules, scores, credits], 6, (i) => { if (i === 0) bump(name, 1.12, 0.8); }).stop;
      return s;
   },

   game: scoreSlide({ colors: [0x001018, 0x004060], title: (state) => 'PLAYER ' + state.player, fill: '#80c0ff' }),

   video: scoreSlide({ colors: [0x180028, 0x7a1fa0], title: () => 'MINI GAME', fill: '#ffd040', pointAside: true }),

   ball({ W, H, text, state }) {
      const s = new Container();
      const word = at(text('BALL', 0.2, '#40e0ff'), W * 0.4, H * 0.45);
      const number = at(text(String(state.ball), 0.42, '#ffd040'), W * 0.68, H * 0.45);
      const who = at(text('PLAYER ' + state.player, 0.06, '#80c0ff'), W / 2, H * 0.78);
      const line = at(panel(W * 0.5, 6, 0xffd040), W * 0.25, H * 0.66);
      s.addChild(panel(W, H, 0x00060c), word, number, who, line);
      tween.from(word, { x: -W * 0.3, duration: 0.5, ease: 'back.out(2)' });
      popIn(number, { from: 6, duration: 0.5, delay: 0.25, ease: 'expo.out' });
      tween.from(number, { alpha: 0, duration: 0.2, delay: 0.25 });
      tween.from(line.scale, { x: 0, duration: 0.5, delay: 0.5, ease: 'power3.out' });
      fadeIn(who, 0.4, 0.8);
      tween.delayedCall(0.75, () => bump(number, 1.25, 0.5));
      s.update = () => { number.text = String(state.ball); };
      return s;
   },

   bonus({ W, H, text, state }) {
      const s = new Container();
      const earned = state.bonus ?? 0;
      const shown = { value: 0 };
      const value = at(text('0', 0.24, '#ffd040'), W / 2, H * 0.47);
      const total = at(text('', 0.07, '#ffffff'), W / 2, H * 0.78);
      s.addChild(panel(W, H, 0x00060c), at(text('END OF BALL ' + state.ball, 0.06, '#80c0ff'), W / 2, H * 0.16), at(text('BONUS', 0.11, '#40e0ff'), W / 2, H * 0.28), value, total);
      fadeIn(s, 0.3);
      tween.to(shown, { value: earned, duration: 1.6, delay: 0.5, ease: 'power2.out', onComplete: () => bump(value, 1.3, 0.5) });
      fadeIn(total, 0.4, 2.3);
      s.update = () => {
         value.text = score(shown.value);
         total.text = 'TOTAL  ' + score(state.shown);
      };
      return s;
   },

   jackpot({ app, W, H, text }) {
      const s = new Container();
      const flash = panel(W, H, 0xffffff);
      const words = at(text('JACKPOT', 0.26, '#ffdd00'), W / 2, H / 2);
      const value = at(text('SPINNER  +5,000', 0.1, '#ffffff'), W / 2, H * 0.75);
      const sparks = new Container();
      for (let i = 0; i < 80; i++) {
         const p = at(new Graphics().circle(0, 0, 3 + Math.random() * 5).fill({ color: [0xffdd00, 0xff6040, 0xffffff][i % 3] }), W / 2, H / 2);
         sparks.addChild(p);
         const a = Math.random() * Math.PI * 2, d = H * (0.3 + Math.random() * 0.6);
         tween.to(p, { x: W / 2 + Math.cos(a) * d * 1.6, y: H / 2 + Math.sin(a) * d, alpha: 0, duration: 1.2 + Math.random(), ease: 'power3.out' });
      }
      const burst = new Container();
      burst.addChild(panel(W, H, 0x100800, 0.94), flash, sparks);
      const wave = new ShockwaveFilter({ center: { x: W / 2, y: H / 2 }, amplitude: 40, wavelength: 180, speed: 900, radius: W });
      burst.filters = [wave];
      burst.filterArea = app.screen;
      s.addChild(burst, words, value);
      tween.to(flash, { alpha: 0, duration: 0.5 });
      popIn(words, { from: 4, duration: 0.6, ease: 'expo.out' });
      tween.from(value, { alpha: 0, y: H, duration: 0.6, delay: 0.3, ease: 'back.out(2)' });
      s.update = (dt) => { wave.time += dt; };
      return s;
   },

   game_over({ W, H, text, state, players }) {
      const s = new Container();
      const record = state.last >= state.best && state.last > 0;
      const numbers = Object.keys(players);
      const many = numbers.length > 1;
      const words = at(text('GAME OVER', many ? 0.15 : 0.2, '#ff4040'), W / 2, H * (many ? 0.17 : 0.3));
      const best = at(text(record ? 'NEW HIGH SCORE' : 'HIGH SCORE  ' + score(state.best), 0.06, '#ffd040'), W / 2, H * (many ? 0.9 : 0.75));
      s.addChild(panel(W, H, 0x000000, 0.94), words, best);
      fadeIn(s);
      tween.from(words, { y: -H * 0.3, duration: 0.8, ease: 'bounce.out' });
      const lines = many ? numbers.map((n) => [`PLAYER ${n}`, players[n].score ?? 0]) : [['', state.last]];
      lines.forEach(([who, points], i) => {
         const y = H * (many ? 0.36 + i * 0.125 : 0.55);
         const fill = many && points === state.last ? '#ffd040' : '#ffffff';
         const line = many ? [at(text(who, 0.07, fill), W * 0.34, y), at(text(score(points), 0.09, fill), W * 0.66, y)] : [at(text(score(points), 0.14), W / 2, y)];
         s.addChild(...line);
         line.forEach((part) => popIn(part, { from: 0.4, duration: 0.5, delay: 0.7 + i * 0.15 }));
      });
      fadeIn(best, 0.5, 1.2 + lines.length * 0.15);
      if (record) blink(best, { low: 0.3, duration: 0.3 });
      return s;
   },
};

const audio = (name, gain = 0.5, bus = 'sfx') => ({ file: `media/audio/${name}.wav`, gain, bus });

const sounds = {
   music: { file: 'media/audio/music.m4a', bus: 'music', loop: true },
   boot: audio('boot'),
   start: audio('start'),
   coin: audio('coin', 0.45),
   coins: audio('coins', 0.5, 'voice'),
   fanfare: audio('jackpot', 0.4, 'voice'),
   step: audio('step', 0.5),
   jump: audio('jump', 0.6),
   land: audio('land', 1.5),
   fall: audio('fall', 0.5),
   game_over: audio('game_over', 0.6),
   spinner: (all, { spins, goal }) => all.play('coin', { rate: 2 ** (spins / goal) }),
   jackpot(all) {
      all.play('fanfare');
      [0.5, 1.1].forEach((at) => all.play('coins', { at }));
      all.duck(2.2);
   },
   bonus: (all) => Array.from({ length: 12 }, (_, i) => all.play('coin', { at: 0.5 + i * 0.13, rate: 2 ** (i / 12) })),
};

startGame({
   name: 'JS Media example table',
   title: TITLE,
   subtitle: SUBTITLE,
   slides,
   screens: { mini },
   state: { spins: 0, goal: 25 },
   gameOver: { slide: 'game_over', seconds: 5, sound: 'game_over' },
   videos: { attract: 'media/videos/attract.mp4' },
   images: { runner: 'media/images/runner.png', graveyard: 'media/images/graveyard.png', ground: 'media/images/ground.png' },
   sounds,
}).catch((e) => console.error(e));
