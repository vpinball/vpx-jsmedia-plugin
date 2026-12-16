import { Container, Graphics, Texture, VideoSource } from 'pixi.js';
import { bcp } from './bcp.js';
import { Sounds } from './sounds.js';
import { tween } from './tween.js';
import { at, createScreen, fadeIn, killTweens, label, popIn } from './ui.js';

function bootSlide({ W, H, text }, title, subtitle) {
   const s = new Container();
   const head = at(text(title, 0.16, '#ffd040'), W / 2, H * 0.2);
   const sub = at(text(subtitle, 0.055, '#ffffff'), W / 2, H * 0.32);
   const rows = at(new Container(), W * 0.22, H * 0.46);
   const bar = at(new Graphics(), W * 0.22, H * 0.9);
   s.addChild(head, sub, rows, bar);
   fadeIn(head, 0.8);
   popIn(head, { from: 0.6, duration: 0.8, ease: 'expo.out' });
   fadeIn(sub, 0.6, 0.3);
   const lines = {};
   const progress = { done: 0 };
   const drawBar = () => bar.clear().rect(0, 0, W * 0.56, 6).fill({ color: 0x202840 }).rect(0, 0, W * 0.56 * progress.done, 6).fill({ color: 0xffd040 });
   drawBar();
   s.check = (key, words, ok = true) => {
      let line = lines[key];
      if (!line) {
         line = label('', H * 0.04, '#c0c8e0', { glow: false, align: 'left' });
         line.anchor.set(0, 0.5);
         line.y = Object.keys(lines).length * H * 0.07;
         rows.addChild(line);
         lines[key] = line;
         tween.from(line, { alpha: 0, x: -30, duration: 0.3 });
      }
      line.text = (ok ? '[  OK  ]   ' : '[  ....  ]   ') + words;
      line.style.fill = ok ? '#80f0a0' : '#c0c8e0';
      const total = Object.keys(lines).length;
      const finished = Object.values(lines).filter((l) => l.text.startsWith('[  OK')).length;
      tween.to(progress, { done: finished / Math.max(4, total), duration: 0.4, onUpdate: drawBar });
   };
   return s;
}

async function loadVideo(url) {
   const element = document.createElement('video');
   Object.assign(element, { src: url, muted: true, loop: true, playsInline: true });
   await element.play();
   const source = new VideoSource({ resource: element, autoPlay: true, loop: true, muted: true, playsinline: true });
   await source.load();
   source.autoGarbageCollect = false;
   return new Texture({ source });
}

function loadImage(url) {
   return new Promise((resolve, reject) => {
      const image = new Image();
      image.onload = () => {
         const texture = Texture.from(image);
         texture.source.autoGarbageCollect = false;
         resolve(texture);
      };
      image.onerror = () => reject(new Error('cannot load ' + url));
      image.src = url;
   });
}

class Screen {
   constructor(app, slides, shared) {
      this.app = app;
      this.slides = slides;
      this.stack = [];
      const H = app.screen.height;
      this.game = { ...shared, app, W: app.screen.width, H, text: (words, size, fill, style) => label(words, H * size, fill, style) };
   }

   play(name, { expire = 0, priority = 0, context = '', token = null } = {}) {
      const build = this.slides[name];
      if (!build) return null;
      this.remove((e) => e.name === name || (!expire && e.stale));
      const entry = { name, priority, context, token, overlay: expire > 0, view: build(this.game) };
      this.app.stage.addChild(entry.view);
      this.stack.push(entry);
      this.arrange();
      return entry.view;
   }

   remove(match) {
      for (const entry of this.stack.filter(match)) {
         this.stack.splice(this.stack.indexOf(entry), 1);
         entry.view.stop?.();
         tween.to(entry.view, { alpha: 0, duration: 0.25, onComplete: () => { killTweens(entry.view); entry.view.destroy({ children: true }); } });
      }
      this.arrange();
   }

   clear(context) {
      const kept = this.stack.filter((e) => !e.overlay && e.context !== context);
      this.remove((e) => e.context === context && (e.overlay || kept.length));
      for (const entry of this.stack) if (entry.context === context) entry.stale = true;
   }

   arrange() {
      const bases = this.stack.filter((e) => !e.overlay);
      this.top = bases.reduce((best, e) => (!best || e.priority >= best.priority ? e : best), null);
      for (const entry of bases) entry.view.visible = entry === this.top;
      this.shown = this.stack.filter((e) => e.overlay || e === this.top);
      this.shown.forEach((entry, i) => { entry.view.zIndex = entry.overlay ? i + 1 : 0; });
      this.app.stage.sortableChildren = true;
   }

   each(call) {
      for (const entry of this.shown ?? []) call(entry.view);
   }
}

export async function startGame({ name = 'JS Media', title = name, subtitle = '', slides = {}, sounds: soundFiles = {}, videos: videoFiles = {}, images: imageFiles = {}, screens: screenSlides = {}, state: initial = {}, gameOver = null }) {
   const first = jsrt.screens[0] ?? { width: innerWidth, height: innerHeight };
   const state = { score: 0, shown: 0, ball: 1, player: 1, inGame: false, ended: false, last: 0, best: 0, ...initial };
   const sounds = new Sounds();
   sounds.state = state;
   const shared = { state, sounds, players: {}, videos: {}, images: {}, machine: bcp.machine, on: bcp.on, send: bcp.send, trigger: bcp.trigger };

   const main = new Screen(await createScreen({ width: first.width, height: first.height }), { boot: (game) => bootSlide(game, title, subtitle), ...slides }, shared);
   const screens = [main];
   for (const [screenName, its] of Object.entries(screenSlides)) {
      const found = jsrt.screens.find((s) => s.name === screenName);
      if (found) screens.push(new Screen(await createScreen(found), its, shared));
   }

   const deferred = [];
   let booting = true;
   let tokens = 0;

   const playSlide = (slide, settings = {}) => {
      if (booting && slide !== 'boot') return deferred.push([slide, settings]);
      const expire = Number(settings.expire) || 0;
      const over = gameOver && slide === (gameOver.after ?? 'attract') && state.ended;
      if (over) {
         state.inGame = state.ended = false;
         state.last = Math.max(state.score, ...Object.values(shared.players).map((p) => p.score ?? 0));
         state.best = Math.max(state.best, state.last);
      }
      const token = ++tokens;
      const views = screens.map((screen) => screen.play(slide, { ...settings, expire, token }));
      if (!views.some(Boolean)) console.warn('unknown slide ' + slide);
      if (expire > 0) setTimeout(() => {
         for (const screen of screens) screen.remove((e) => e.token === token);
         bcp.trigger(slide + '_slide_done');
      }, expire * 1000);
      if (over) {
         playSlide(gameOver.slide, { expire: gameOver.seconds ?? 5 });
         if (gameOver.sound) sounds.play(gameOver.sound);
      }
      return views[0];
   };
   shared.slide = (slide, expire = 0) => playSlide(slide, { expire });
   for (const screen of screens) screen.game.slide = shared.slide;

   main.app.ticker.add((ticker) => {
      const dt = ticker.deltaMS / 1000;
      for (const screen of screens) screen.each((view) => view.update?.(dt));
   });

   const started = performance.now();
   const boot = playSlide('boot');
   const check = (...args) => boot.check?.(...args);

   let finishing = false;
   bcp.on('connect', ({ controller_name }) => {
      if (!booting) return;
      check('logic', 'Game logic: ' + controller_name);
      if (finishing) return;
      finishing = true;
      setTimeout(() => {
         booting = false;
         if (soundFiles.boot) sounds.play('boot');
         if (!deferred.some(([, settings]) => !Number(settings.expire))) deferred.unshift(['attract', {}]);
         for (const [slide, settings] of deferred.splice(0)) playSlide(slide, settings);
         for (const screen of screens) screen.remove((e) => e.name === 'boot');
         bcp.trigger('media_ready');
      }, Math.max(3500 - (performance.now() - started), 1200));
   });
   const saved = shared.players;
   let players = 0;
   bcp.on('player_added', ({ player_num }) => {
      players = player_num;
      saved[player_num] = { ...initial, score: 0 };
      if (player_num !== 1) return;
      for (const other of Object.keys(saved)) if (other !== '1') delete saved[other];
      Object.assign(state, initial, { player: 1, score: 0, shown: 0, inGame: true, ended: true });
   });
   bcp.on('player_turn_start', ({ player_num }) => {
      if (player_num === state.player) return;
      Object.assign(state, initial, saved[player_num], { player: player_num });
      state.shown = state.score;
   });
   bcp.on('ball_start', ({ ball }) => { state.ball = ball; });
   bcp.on('player_variable', ({ name: variable, value, player_num, prev_value }) => {
      if (prev_value === null && players > 1) return;
      (saved[player_num] ??= {})[variable] = value;
      if (player_num !== undefined && player_num !== state.player) return;
      if (variable !== 'score') return void (state[variable] = value);
      const gained = value - state.score;
      state.score = value;
      tween.to(state, { shown: value, duration: 0.6, ease: 'power2.out' });
      for (const screen of screens) screen.each((view) => view.onScore?.(gained));
   });
   bcp.on('slides_play', ({ settings, priority, context }) => {
      for (const [slide, s] of Object.entries(settings ?? {})) {
         if (s.action === 'remove') {
            for (let i = deferred.length - 1; i >= 0; i--) if (deferred[i][0] === slide) deferred.splice(i, 1);
            screens.forEach((screen) => screen.remove((e) => e.name === slide));
         }
         else playSlide(slide, { expire: s.expire, priority: Number(priority) || 0, context });
      }
   });
   bcp.on('slides_clear', ({ context }) => {
      for (let i = deferred.length - 1; i >= 0; i--) if (deferred[i][1].context === context) deferred.splice(i, 1);
      screens.forEach((screen) => screen.clear(context));
   });
   bcp.on('sounds_play', ({ settings }) => {
      for (const [sound, s] of Object.entries(settings ?? {})) s.action === 'stop' ? sounds.stop(sound) : sounds.play(sound);
   });

   check('screens', 'Screens: ' + (jsrt.screens.map((s) => `${s.name} ${s.width}x${s.height}`).join(', ') || `${first.width}x${first.height}`));
   const soundNames = Object.keys(soundFiles);
   if (soundNames.length) {
      check('sound', 'Sound', false);
      await Promise.all(soundNames.map((sound) => sounds.load(sound, soundFiles[sound])));
      check('sound', `Sound: ${soundNames.length} sounds on 3 buses`);
   }
   const videoNames = Object.keys(videoFiles);
   if (videoNames.length) {
      check('video', 'Video', false);
      for (const video of videoNames) shared.videos[video] = await loadVideo(videoFiles[video]);
      check('video', 'Video: ' + videoNames.map((video) => videoFiles[video].split('/').pop()).join(', '));
   }
   for (const image of Object.keys(imageFiles)) shared.images[image] = await loadImage(imageFiles[image]);
   check('logic', 'Game logic: waiting for the table or MPF', false);

   bcp.start({ name });
   return main.game;
}
