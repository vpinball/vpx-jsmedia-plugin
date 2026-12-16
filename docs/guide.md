# Add screens and sound to your table

This takes a table from nothing on its backbox to slides, video, music, and a small game the
flippers play. It assumes you can edit text files.

You need Visual Pinball with the plugin installed (see the [README](../README.md#install)). Your table's rules
should be written with [GLF](https://mpcarr.github.io/vpx-glf/tutorial/). There is nothing to
build: you edit a file and open the table.

## 1. Start from the example

Download `jsmedia-example-table-….zip` from the [releases](../../../releases), unzip it, and rename
the folder and the table:

```
my-table/
├── my-table.vpz             the Visual Pinball table (use your own; a .vpx works the same)
├── my-table.ini             its settings, named after the table
├── vpx-glf.vbs              GLF, which the table's script loads
├── rules.vbs                your rules
└── media-controller/
    ├── main.js              your screens and sound, in JavaScript
    └── media/               what they play: audio/, images/, videos/
```

You write two files. `rules.vbs` says what happens: this switch scores 100 and shows the slide
`jackpot`. `media-controller/main.js` says what that looks and sounds like. They only share names.

The plugin runs `main.js` when the table starts, and brings [PixiJS](https://pixijs.com) and a kit
for it to import. The kit connects to the rules, shows a boot screen while your files load, keeps
the score, and shows and hides your slides when the rules ask.

## 2. Put a screen on your table

Four small things in the table. The example's table has all of them to copy from.

1. **A flasher where the screen goes.** Set its **Render mode** to **Display** and its **Source**
   to `ctrl://jsmedia/display?id=0`. For a second screen, add another flasher with `id=1`.

   ![the backbox screen](images/example-backbox.jpg)

2. **Name the displays in the script**, in `Table1_Init` before `Glf_Init`:

   ```vbscript
   Set Screens = CreateObject("JSMedia.Controller")
   Screens.RegisterDisplay "DefaultDisplay", 1280, 720, 0, False
   Screens.RegisterDisplay "mini", 800, 450, 1, False
   bcpDisplaySettings.Add "name", "DefaultDisplay"
   bcpDisplaySettings.Add "width", 1280
   bcpDisplaySettings.Add "height", 720
   bcpDisplaySettings.Add "id", 0
   bcpDisplaySettings.Add "dmdstyle", False
   bcpExeName = "media-controller"
   ```

3. **Send sounds to the media controller.** Give each GLF sound bus the type `bcp`:

   ```vbscript
   With CreateGlfSoundBus("voice")
       .SystemType = "bcp"
   End With
   ```

4. **Turn it on in `my-table.ini`**, next to the table:

   ```ini
   [Plugin.JSMedia]
   Enable = 1

   [TableOption]
   Glf_Backbox_Control_Protocol = 1
   ```

## 3. Your first screen

A slide is a function that returns a PixiJS container. Replace `media-controller/main.js` with this:

```js
import { Container } from 'pixi.js';
import { startGame } from 'jsmedia/kit';
import { at, score } from 'jsmedia/ui';

const slides = {
   attract({ W, H, text }) {
      const s = new Container();
      s.addChild(at(text('MY TABLE', 0.2, '#ffd040'), W / 2, H * 0.4), at(text('PRESS START', 0.07), W / 2, H * 0.75));
      return s;
   },
   game({ W, H, text, state }) {
      const s = new Container();
      const points = at(text('0', 0.2), W / 2, H / 2);
      s.addChild(points);
      s.update = () => { points.text = score(state.shown); };
      return s;
   },
};

startGame({ name: 'My table', slides });
```

Every slide gets the screen size (`W`, `H`), a `text` helper sized as a fraction of the height, and
`state`: the score, ball, player and any other player variable your rules set. A slide's `update`
runs every frame.

Open `my-table/my-table.vpz` in Visual Pinball. That is the whole loop: save the file, open the table.

![attract, score, mini game, jackpot, bonus and game over in the example](images/screens-main.jpg)

## 4. React to the game

Something happens on the playfield; the rules name a slide and a sound; you draw one and make the
other. Here is the example's jackpot, end to end.

**The rule**, in `rules.vbs`. Turn the switch into an event of your own, count it, then answer it:

```vbscript
With .EventPlayer()
    .Add "s_spinner_active", Array("spinner_counted")
    .Add "spinner_counted{current_player.spins >= 25}", Array("spinner_jackpot")
End With
With .SlidePlayer()
    With .EventName("spinner_jackpot")
        .Slide = "jackpot"
        .Expire = 3
    End With
End With
With .SoundPlayer()
    With .EventName("spinner_jackpot")
        .Sound = "jackpot"
    End With
End With
```

**The slide**, in `main.js`. A slide with an expiry lies over the one showing and goes away by
itself. One without stays until the mode that played it stops:

```js
jackpot({ W, H, text }) {
   const s = new Container();
   const words = at(text('JACKPOT', 0.26, '#ffdd00'), W / 2, H / 2);
   s.addChild(words);
   popIn(words);
   return s;
},
```

**A number the rules keep.** The rules add to a player variable called `spins`. A slide reads it as
`state.spins` in `update`. `startGame({ state: { spins: 0 } })` gives it a starting value.

## 5. Sound

Sounds play on one of three buses, mixed through a limiter so nothing clips:

| Bus | For |
|---|---|
| `music` | background music |
| `sfx` | effects, the default |
| `voice` | callouts; a file here lowers the music while it plays |

A sound is a file, or a few lines that make it:

```js
sounds: {
   music: { file: 'media/audio/music.m4a', bus: 'music', loop: true },
   callout: { file: 'media/audio/callout.m4a', bus: 'voice' },
   coin: { file: 'media/audio/coin.wav', gain: 0.45 },
   spinner: (all, { spins, goal }) => all.play('coin', { rate: 2 ** (spins / goal) }),
   start: ({ tone }) => [523, 659, 784, 1047].forEach((f, i) => tone(f, { at: i * 0.08, duration: 0.22, type: 'square', gain: 0.07 })),
},
```

`play` plays another sound of the list, here faster each time: the second argument is `state`, so
the example's spinner climbs in pitch as it nears the jackpot. `tone` plays one note when you have
no file. Give a track longer than a minute `stream: true`, so it plays from the file and is not
held in memory whole.

Video works the same way: `videos: { attract: 'media/videos/attract.mp4' }` gives your slides
`videos.attract`, a texture for a PixiJS sprite.

Use MP4 with H.264 for video, `.m4a` for music and callouts, and `.wav` for short effects. These
play in Visual Pinball, on phones and in a browser; [the reference](reference.md#media-that-plays-everywhere)
has the details and a checker.

The table's own mechanical sounds (flippers, slingshots, the rolling ball) stay in Visual Pinball. A real
machine makes those by itself.

## 6. A second display

Give the table a second display (step 2) and its own slides under its name:

```js
startGame({ slides, screens: { mini: miniSlides } });
```

When the rules play `jackpot`, every display that has a slide called `jackpot` shows its own. A
display without one keeps what it was showing.

## 7. A game on a screen

A slide can be a game. The rules send it the flippers, and it sends back what happened. The
example's mini game runs on the small display while a saucer holds the ball.

![the mini game and the spin counter on the small display](images/screens-mini.jpg)

**The rules** hold the ball in the saucer, start a mode when it is held, pass the flippers on under
a name of your own, and score what comes back. The hold goes in the base mode, so it is ready
before the ball arrives:

```vbscript
With .BallHolds("video")
    .BallsToHold = 1
    .HoldDevices = Array("saucer")
    .ReleaseAllEvents = Array("video_done", "timer_video_limit_complete")
End With
```

```vbscript
With CreateGlfMode("video", 110)
    .StartEvents = Array("ball_hold_video_held_ball")
    .StopEvents = Array("video_done", "timer_video_limit_complete", "ball_will_end")
    With .Timers("video_limit")
        .StartRunning = True
        .Direction = "down"
        .StartValue = 20
        .EndValue = 0
        .TickInterval = 1000
        With .ControlEvents()
            .EventName = "video_jump"
            .Action = "restart"
        End With
    End With
    With .EventPlayer()
        .Add "s_left_flipper_active", Array("video_jump")
        .Add "s_right_flipper_active", Array("video_jump")
    End With
    With .VariablePlayer()
        With .EventName("video_jumped")
            With .Variable("score")
                .Action = "add"
                .Int = 500
            End With
        End With
    End With
    With .SlidePlayer()
        With .EventName("mode_video_started")
            .Slide = "video"
        End With
    End With
End With
```

The timer frees the ball after 20 seconds without a press; every press restarts it.

**The slide** listens with `on` and answers with `trigger`:

```js
export function video({ W, H, text, on, trigger }) {
   const s = new Container();
   let air = -1;
   s.stop = on('video_jump', () => { if (air < 0) air = 0; });
   s.update = (dt) => {
      // move the runner and the holes; then, for each hole that passes:
      //    trigger('video_jumped')   when the runner was in the air
      //    trigger('video_done')     when it was not
   };
   return s;
}
```

The example's game waits for a first press before it runs. The whole game is [`video.js`](../example/media-controller/video.js), about a hundred lines. Its runner and
graveyard are pictures: `images: { runner: 'media/images/runner.png' }` in `startGame` gives a slide
`images.runner`. The score
stays with the rules: the slide only reports a jump, and the rules decide it is worth 500. The timer
frees the ball after 20 seconds if the slide never answers.

## 8. Work in a browser

To see every save at once, work in Chrome. This needs [Node.js](https://nodejs.org), once:

```sh
(cd js && npm install)
node js/dev.mjs --app=my-table/media-controller
```

Open `http://localhost:8000/`. The page shows every display and reloads when you save. Its buttons
come from `media-controller/dev.js`, a small stand-in for your rules; the example's has Start,
Spinner, Bumper, Sling, Saucer, Flipper and Drain.

## 9. The same folder on a real machine

On a real machine [MPF](https://missionpinball.org) runs the rules and a browser shows the screens.
The `media-controller` folder does not change. MPF's slide and sound players send the same
messages as GLF's, so your MPF config names the same slides, sounds and events.

```sh
node js/dev.mjs --app=my-table/media-controller
chromium --kiosk --autoplay-policy=no-user-gesture-required "http://localhost:8000/?kiosk"
chromium --kiosk --autoplay-policy=no-user-gesture-required "http://localhost:8000/?kiosk=mini"
```

The dev server is the bridge: MPF connects to it on port 5050, and it passes the messages to the
pages. Open `http://localhost:8000/?mpf` instead to try it on your desk with `mpf -x`.

## 10. Share it

Zip the table with what sits beside it:

```
my-table/
├── my-table.vpz        your table (or your .vpx)
├── my-table.ini
├── vpx-glf.vbs
├── rules.vbs
└── media-controller/   main.js and media/
```

Players install the plugin once and open the table. They need nothing else: PixiJS and the kit
come with the plugin.

## 11. When something looks wrong

Record the game where it happened, then replay it in Chrome until the slide is right.

| Where it happened | How to record |
|---|---|
| Visual Pinball | set `RecordBcp = 1` under `[Plugin.JSMedia]` in `my-table.ini`; Visual Pinball writes `jsmedia-<date>-<time>.bcp` next to the table |
| MPF | `node js/dev.mjs --app=my-table/media-controller --record=session.bcp` |

```sh
node js/dev.mjs --app=my-table/media-controller --replay=session.bcp
```

Open `http://localhost:8000/?mpf`. The recording is plain text, one message per line.

If the screen stays black in Visual Pinball, look in `vpinball.log` for the line
`JSMedia plugin v… loaded`, then `Starting …/media-controller/main.js`, and the script's own
messages and errors after it.
