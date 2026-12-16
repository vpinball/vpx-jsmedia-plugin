# Reference

What a media controller script can import and use. Installing and building are in the
[README](../README.md).

## The kit

The kit comes with the plugin. Import it by name:

```js
import { startGame } from 'jsmedia/kit';
import { bcp } from 'jsmedia/bcp';
import { at, panel, score, popIn, bump, blink, fadeIn, carousel } from 'jsmedia/ui';
import { tween } from 'jsmedia/tween';
```

It has two layers. `jsmedia/kit` runs slides for you and suits most tables. `jsmedia/bcp` is the
connection underneath, for an app that decides by itself what to show.

### `startGame`

```js
startGame({ name, title, subtitle, slides, screens, sounds, videos, state, gameOver })
```

| Option | |
|---|---|
| `name` | what the media controller calls itself to the rules |
| `title`, `subtitle` | the words on the built-in boot screen |
| `slides` | `{ name: (game) => Container }` for the first display. The rules show a slide by its name. Define `boot` to replace the boot screen |
| `screens` | `{ displayName: slides }`: the same kind of list for each further display |
| `sounds` | `{ name: 'file' }`, `{ name: { file, bus, loop, stream, gain } }` or `{ name: (sounds, state) => … }` |
| `videos`, `images` | `{ name: 'file' }`, loaded before the game starts; each becomes a PixiJS texture |
| `state` | starting values for your own player variables, set again for each new player |
| `gameOver` | `{ slide, seconds, sound }`: shown over `attract` when a game has just ended |

### Slides

A slide function gets `game`:

| | |
|---|---|
| `W`, `H` | the size of its display |
| `text(words, size, fill, style)` | a centred label; `size` is a fraction of `H`; `style` is `{ glow, align, weight }` |
| `state` | `score`, `shown` (the score as it counts up), `ball`, `player`, `last`, `best`, and every player variable the rules set |
| `players` | `{ 1: { score, … }, 2: … }`: every player's variables, for a row of scores |
| `machine` | the machine variables the rules set |
| `videos`, `images`, `sounds` | what `startGame` loaded |
| `app` | the PixiJS application of its display |
| `on(event, call)` | hear an event from the rules; returns a function that stops listening |
| `trigger(event, params)` | post an event to the rules |
| `slide(name, seconds)` | show a slide yourself |
| `send(command, params)` | send any other BCP message |

The container it returns may have `update(dt)` (every frame while it shows), `onScore(gained)` and
`stop()` (when it is removed).

How slides stack, on each display:

- A slide with an expiry lies over the others and removes itself. The kit then posts
  `<name>_slide_done` to the rules.
- A slide without one stays until its mode stops. Of those, the one from the mode with the highest
  priority shows.
- When a mode stops and nothing else is left, its slide stays until the next one arrives, so a
  display never goes blank.
- A slide whose mode stops while the boot screen is still showing is not shown at all.

With several players, `state` follows the player whose turn it is, and `players` keeps everyone's
values.

### Sounds

| | |
|---|---|
| `'file'` | plays on the `sfx` bus |
| `{ file, bus }` | `bus` is `music`, `sfx` or `voice`. A file on `voice` lowers the music while it plays |
| `{ file, gain }` | `gain` scales its volume; 1 is the file as it is |
| `{ file, loop: true }` | loops, fades in, and fades out when the rules stop it. `loop: 12.5` cuts the loop at that many seconds |
| `{ file, stream: true }` | plays from the file without decoding it whole; for long tracks |
| `(sounds, state) => …` | made in code: `sounds.play(name, { rate, at, gain })` plays another sound of the list faster or slower, later, or quieter; `sounds.tone(frequency, { at, duration, type, gain, to, bus })` plays one note; `sounds.duck(seconds)` lowers the music and `sounds.restore()` brings it back |

`type` is `sine`, `square`, `sawtooth` or `triangle`; `to` slides the pitch to that frequency.

### `jsmedia/bcp`

```js
bcp.on('player_variable', ({ name, value }) => …);   // a BCP command
bcp.on('my_event', (params) => …);                    // an event of the rules
bcp.trigger('my_answer', { points: 500 });            // an event for the rules
bcp.send('monitor_start', { category: 'switches' });  // any BCP message
bcp.player.score, bcp.machine.credits                 // the variables seen so far
bcp.start({ name: 'My app' });                        // after your on() calls
```

`on` with a name that is not a BCP command asks the rules for that event (`register_trigger`), which
MPF needs before it sends one. With GLF, an event reaches the media controller when an
`EventPlayer` posts it. `startGame` calls `bcp.start` for you.

### `jsmedia/tween`

```js
tween.to(label, { alpha: 0, y: 40, duration: 0.5, delay: 1, ease: 'power2.out', onComplete: done });
tween.from(label.scale, { x: 0, y: 0, duration: 0.3, ease: 'back.out(2)' });
tween.fromTo(bar, { width: 0 }, { width: 300, duration: 1, repeat: -1, yoyo: true });
tween.delayedCall(2, next);
tween.killTweensOf(label);
```

Eases: `none`, `power2.out`, `power3.out`, `expo.out`, `sine.inOut`, `bounce.out`, `back.out(k)`.

## Media that plays everywhere

Visual Pinball decodes files with FFmpeg and plays most things. A browser plays fewer, and a phone has less
memory. These three play in all of them:

| Use | Format | Make it with |
|---|---|---|
| Video | MP4, H.264, `yuv420p`, 30 fps, 1280x720 or less | `ffmpeg -i in.mov -c:v libx264 -pix_fmt yuv420p -r 30 -vf scale=-2:720 -c:a aac -movflags +faststart out.mp4` |
| Music, callouts | `.m4a`, AAC | `ffmpeg -i in.wav -c:a aac -b:a 160k out.m4a` |
| Short effects, loops | `.wav`, 16-bit PCM | `ffmpeg -i in.mp3 -c:a pcm_s16le out.wav` |

- **Video size.** Each frame reaches the GPU as uncompressed pixels, so the cost grows with the
  picture. Stay at 1280x720 or less for phones.
- **Long audio.** A file is decoded whole unless it has `stream: true`. A four-minute song is about
  90 MB decoded.
- **Loops.** AAC and MP3 add a little silence at the ends. Loop a `.wav`, or give `loop` the exact
  length in seconds.
- **Transparency.** MP4 has none. Draw over an opaque video, or blend a video shot on black.

Check a folder (needs `ffprobe`):

```sh
node js/check-media.mjs my-table/media-controller
```

## What a script can use

The plugin runs scripts in a small runtime, not a browser.

| Works in Visual Pinball and in a browser | Works in a browser only |
|---|---|
| PixiJS on WebGPU (`preference: 'webgpu'`) | WebGL |
| PixiJS `Text`, bitmap fonts, Canvas 2D | HTML and CSS layout, stylesheets |
| video as a texture | a `<video>` element shown behind the canvas |
| `AudioContext`: buffers, oscillators, gain, compressor, panner, analyser | `BiquadFilter`, `Convolver`, `Delay`, `WaveShaper` (in Visual Pinball they pass sound through unchanged) |
| `fetch` of files in the folder, timers, `localStorage` | `Worker`, Canvas 2D `clip()` and patterns, WebGPU render bundles |

Node APIs work in neither.

**Imports.** A script is a JavaScript module and can `import`:

| | |
|---|---|
| `'./mini.js'` | a file next to the one importing it |
| `'pixi.js'`, `'pixi-filters'` | PixiJS and its filters, which come with the plugin |
| `'jsmedia/kit'`, `'jsmedia/bcp'`, `'jsmedia/ui'`, `'jsmedia/tween'`, `'jsmedia/sounds'` | the kit |
| any other name | `media-controller/lib/<name>.js`, for a library you bring yourself |

A file in `media-controller/lib/` wins over the plugin's copy of the same name, so a table can keep
its own version of PixiJS or of the kit. The file must be an ES module in one file. A script
bundled to a single `app.js` with a tool such as esbuild also works.

**The host.** Under the kit, Visual Pinball and the dev page both give a script the same object:

```js
jsrt.addEventListener('message', (e) => console.log(e.data)) // from the table; BCP lines start with "bcp:"
jsrt.postMessage('hello')                                   // to the table
jsrt.setScreen(canvas)                                      // the first screen
jsrt.setScreen(canvas, 'mini')                              // the display the table named 'mini'
jsrt.screens                                                // the table's displays: [{ name, width, height }]
```

## Messages

The rules and the media controller talk in BCP, the Backbox Control Protocol. GLF and MPF send
these; the kit answers them.

| Message | Meaning |
|---|---|
| `player_added?player_num=int:1` | a game has started with player 1 |
| `ball_start?player_num=int:1&ball=int:2` | ball 2 |
| `player_variable?name=score&player_num=int:1&value=int:1200` | a player variable changed |
| `trigger?json={"name": "slides_play", "settings": {"jackpot": {"expire": 3}}, "context": "base", "priority": 100}` | the mode `base` shows the slide `jackpot` for 3 seconds |
| `trigger?name=slides_clear&context=base` | the mode `base` has stopped: remove its slides |
| `trigger?json={"name": "sounds_play", "settings": {"jackpot": {"action": "play"}}}` | play the sound `jackpot` |
| `trigger?name=video_jump` | an event of the rules |
| `trigger?name=jackpot_slide_done` | from the media controller: that slide has finished |
| `trigger?name=media_ready` | from the media controller: the boot screen is over |

## In the table

The plugin gives the script one object under three names, `BCP.Controller`,
`vpx_bcp_controller.VpxBcpController` and `JSMedia.Controller`, so a GLF table needs no change
beyond registering its displays.

- **Finding the script.** `main.js` (or `app.js`) in the folder `<bcpExeName>` next to the table,
  else in `media-controller`.
- **Displays.** Each registered display is a Visual Pinball display at `ctrl://jsmedia/display?id=N`. The first
  is also offered to the ScoreView.
- **Sound** goes through Visual Pinball's mixer.

## The dev server

For working in a browser and for a real machine. Visual Pinball does not need it.

```sh
(cd js && npm install)
node js/dev.mjs [--app=<folder>] [--port=8000] [--bcp=5050] [--record[=file]] [--replay=file] [--lib=<folder>]
```

Without `--app` it uses `example/media-controller`. It serves that folder as it is, reloads the
page when a file changes, and listens for MPF on the BCP port. `pixi.js`, `pixi-filters` and
`jsmedia/…` come from `js/node_modules` and `src/kit`, or from `--lib`, for example an installed
plugin's `assets/lib`.

| Page | |
|---|---|
| `http://localhost:8000/` | every display, with the buttons of `dev.js` and a box to send any BCP line |
| `?mpf` | waits for MPF, or for a replay |
| `?kiosk`, `?kiosk=mini` | one display, full window, for a real machine |
| `?screens=main:1920x1080,mini:800x450` | the displays, when there is no `dev.js` to name them |

**`dev.js`** is optional and sits next to `main.js`. It stands in for the rules while you work:

```js
export const screens = [{ name: 'DefaultDisplay', width: 1280, height: 720 }];

export function table({ send, event, slide, clear, sound, variable, on }) {
   return {
      Start() { send('player_added?player_num=int:1'); slide('game', { mode: 'base' }); },
      Jackpot() { slide('jackpot', { expire: 3 }); sound('jackpot'); },
   };
}
```

Each function it returns becomes a button. `on(event, call)` hears what the script triggers.
