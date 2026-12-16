const FADE_IN = 0.4;
const FADE_OUT = 1.5;

export class Sounds {
   constructor() {
      this.ctx = new AudioContext();
      const limiter = this.ctx.createDynamicsCompressor();
      limiter.threshold.value = -1;
      limiter.knee.value = 0;
      limiter.ratio.value = 20;
      limiter.attack.value = 0;
      limiter.release.value = 0.1;
      limiter.connect(this.ctx.destination);
      this.buses = {};
      for (const [name, volume] of [['music', 0.5], ['sfx', 0.7], ['voice', 0.9]]) {
         const bus = this.ctx.createGain();
         bus.gain.value = volume;
         bus.connect(limiter);
         this.buses[name] = bus;
      }
      this.musicLevel = this.buses.music.gain.value;
      this.files = {};
      this.looping = new Map();
      this.wanted = new Set();
      this.state = {};
      this.tone = this.tone.bind(this);
   }

   async load(name, sound) {
      if (typeof sound === 'function') return void (this.files[name] = { synth: sound });
      const { file, bus = 'sfx', loop = false, stream = false, gain = 1 } = typeof sound === 'string' ? { file: sound } : sound;
      if (stream) {
         const element = new Audio(file);
         element.loop = !!loop;
         element.addEventListener('ended', () => this.looping.delete(name));
         this.files[name] = { element, node: this.ctx.createMediaElementSource(element), bus, loop: true };
      } else {
         let buffer = await this.ctx.decodeAudioData(await (await fetch(file)).arrayBuffer());
         if (typeof loop === 'number') buffer = this.trim(buffer, loop);
         this.files[name] = { buffer, bus, loop: !!loop, gain };
      }
      if (this.wanted.has(name)) this.play(name);
   }

   trim(buffer, seconds) {
      const frames = Math.min(buffer.length, Math.round(seconds * buffer.sampleRate));
      const exact = this.ctx.createBuffer(buffer.numberOfChannels, frames, buffer.sampleRate);
      for (let c = 0; c < buffer.numberOfChannels; c++) exact.copyToChannel(buffer.getChannelData(c).subarray(0, frames), c);
      return exact;
   }

   duck(seconds, { level = 0.12, attack = 0.05, release = 0.4 } = {}) {
      const g = this.buses.music.gain, t = this.ctx.currentTime;
      g.cancelScheduledValues(t);
      g.setTargetAtTime(this.musicLevel * level, t, attack / 3);
      g.setTargetAtTime(this.musicLevel, t + seconds, release / 3);
   }

   restore(release = 0.4) {
      const g = this.buses.music.gain, t = this.ctx.currentTime;
      g.cancelScheduledValues(t);
      g.setTargetAtTime(this.musicLevel, t, release / 3);
   }

   tone(frequency, { at = 0, duration = 0.2, type = 'sine', gain = 0.2, to = 0, bus = 'sfx' } = {}) {
      const t = this.ctx.currentTime + at;
      const oscillator = this.ctx.createOscillator();
      const envelope = this.ctx.createGain();
      oscillator.type = type;
      oscillator.frequency.setValueAtTime(frequency, t);
      if (to) oscillator.frequency.exponentialRampToValueAtTime(to, t + duration);
      envelope.gain.setValueAtTime(0.0001, t);
      envelope.gain.exponentialRampToValueAtTime(gain, t + 0.012);
      envelope.gain.exponentialRampToValueAtTime(0.0001, t + duration);
      oscillator.connect(envelope).connect(this.buses[bus]);
      oscillator.start(t);
      oscillator.stop(t + duration + 0.05);
   }

   play(name, { rate = 1, at = 0, gain = 1 } = {}) {
      const file = this.files[name];
      if (!file) return this.wanted.add(name);
      if (file.synth) return file.synth(this, this.state);
      if (file.loop && this.looping.has(name)) return;
      if (file.bus === 'voice') this.duck(file.buffer?.duration ?? file.element.duration ?? 2);
      if (!file.loop) {
         const source = this.ctx.createBufferSource();
         const level = this.ctx.createGain();
         source.buffer = file.buffer;
         source.playbackRate.value = rate;
         level.gain.value = file.gain * gain;
         source.connect(level).connect(this.buses[file.bus]);
         return source.start(this.ctx.currentTime + at);
      }
      const fade = this.ctx.createGain();
      fade.gain.setValueAtTime(0, this.ctx.currentTime);
      fade.gain.linearRampToValueAtTime(1, this.ctx.currentTime + FADE_IN);
      fade.connect(this.buses[file.bus]);
      let source = file.node;
      if (file.element) {
         file.element.currentTime = 0;
         file.element.play();
      } else {
         source = this.ctx.createBufferSource();
         source.buffer = file.buffer;
         source.loop = true;
         source.start();
      }
      source.connect(fade);
      this.looping.set(name, { source, fade, element: file.element });
   }

   stop(name) {
      this.wanted.delete(name);
      const playing = this.looping.get(name);
      if (!playing) return;
      this.looping.delete(name);
      const t = this.ctx.currentTime;
      playing.fade.gain.cancelScheduledValues(t);
      playing.fade.gain.setValueAtTime(playing.fade.gain.value, t);
      playing.fade.gain.linearRampToValueAtTime(0, t + FADE_OUT);
      if (!playing.element) return playing.source.stop(t + FADE_OUT);
      setTimeout(() => {
         if (this.looping.has(name)) return;
         playing.element.pause();
         playing.source.disconnect(playing.fade);
      }, FADE_OUT * 1000);
   }
}
