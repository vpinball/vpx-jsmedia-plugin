# JS Media plugin

A [Visual Pinball](https://github.com/vpinball/vpinball) plugin that runs a table's JavaScript
media controller inside Visual Pinball: the backbox and LCD screens, their video, music and sounds.

JS Media is a media controller built on [PixiJS](https://pixijs.com), WebGPU and WebAudio. The
table's rules ([GLF](https://github.com/mpcarr/vpx-glf) in Visual Pinball, [MPF](https://missionpinball.org)
on a real machine) decide what happens and send commands over BCP. JS Media renders the slides and
sounds those commands ask for.

It is not a browser: there is no HTML or CSS, and a script draws everything it shows.

![the example table in Visual Pinball](docs/images/example-desktop.jpg)

## Why

- **One folder plays everywhere.** The same `media-controller` folder, script and media unchanged,
  runs in Visual Pinball on desktop, in Visual Pinball on a phone, and in a browser on a real
  machine, driven by MPF over BCP.
- **Nothing to build.** The script is plain JavaScript in a folder next to the table. Save it and
  open the table.
- **No external applications.** In Visual Pinball there is no browser and no extra window: the screens are Visual Pinball
  displays and the sound goes through Visual Pinball's mixer.
- **As many screens as the table needs, anywhere.** One script draws every display. Each can go on
  the backglass, the ScoreView, or a part on the playfield, like a DMD.
- **Easy to start, room to grow.** A first screen is about twenty lines of JavaScript. A mini game
  played with the flippers is one more file.

## Install

- **macOS, Linux and Windows.** Download the archive for your system from the
  [releases](../../releases) and extract it in Visual Pinball's `plugins` folder:

  | | |
  |---|---|
  | macOS | `~/Library/Application Support/VPinballX/10.9/plugins` |
  | Linux | `~/.local/share/VPinballX/10.9/plugins` |
  | Windows | `%AppData%\VPinballX\10.9\plugins` |

  The archive holds one folder, `jsmedia`. Afterwards `plugin.cfg` is at `plugins/jsmedia/plugin.cfg`,
  not one folder deeper.

- **iOS and Android.** Visual Pinball cannot dynamically load plugins on mobile, so the plugin is
  compiled into the app:

  1. Follow [Building](#building) for iOS or Android.
  2. Add the `VPX_EXTRA_STATIC_PLUGIN_DIRS` option to Visual Pinball's cmake command, pointing at
     the resulting `jsmedia` folder:

     ```sh
     cmake -DPLATFORM=android -DARCH=arm64-v8a -DCMAKE_BUILD_TYPE=Release \
           -DVPX_EXTRA_STATIC_PLUGIN_DIRS=/path/to/jsmedia -B build/android-arm64-v8a
     ```

### Settings

The plugin only needs to be enabled, in `VPinballX.ini` in the folder above `plugins`:

```ini
[Plugin.JSMedia]
Enable = 1
```

There are additional settings, all optional and in the same section:

| Setting | | Default |
|---|---|---|
| `Enable` | turns the plugin on | `0` |
| `FrameRate` | frames per second, 10 to 120 | `60` |
| `RecordBcp` | writes every message to a `.bcp` file next to the table, to replay in a browser | `0` |

The first display is also offered to the ScoreView window. Turn that window on and put JS Media
ahead of other renderers there, in `VPinballX.ini` or in the table's own ini:

```ini
[ScoreView]
ScoreViewOutput = 1
Priority.JSMedia = 100
```

`ScoreViewOutput` is `0` for off, `1` for a floating window and `2` for embedded in the playfield
window. The example's ini has these lines.

The example also comes with a `.directb2s` backglass for a cabinet's backglass window. Its script
lights it through `B2S.Server` from the same GLF lamp that lights the backglass of the 3D cabinet.

A cabinet with only two screens has no room for a ScoreView. For those, the example's `two-screen`
folder has a second backglass with the screen inside it, and an ini that turns the ScoreView off.
Copy both files over the ones next to the table.

| Three screens | Two screens |
|---|---|
| ![backglass and ScoreView](docs/images/cabinet-three-screen.jpg) | ![the screen inside the backglass](docs/images/cabinet-two-screen.jpg) |

## See it run

1. Install the plugin, as above.
2. Download `jsmedia-example-table-….zip` from the [releases](../../releases) and unzip it.
3. Open `jsmedia-example.vpz` in Visual Pinball and press start.

The backbox boots, runs an attract sequence and shows the score. A second display on the playfield
counts spins toward a jackpot. Shoot the saucer and it holds the ball while that display runs a
small game the flippers play. Each ball ends with a bonus screen, and more than one player can take
turns.

The zip is a complete table to copy from:

```
jsmedia-example/
├── jsmedia-example.vpz      the table
├── jsmedia-example.ini      turns the plugin on for this table
├── vpx-glf.vbs              GLF, the rules framework
├── rules.vbs                the rules: what scores, which slide, which sound
└── media-controller/
    ├── main.js              the backbox slides and the sounds
    ├── mini.js              the second display
    ├── video.js             the game on the second display
    └── media/               audio/ and videos/
```

## Using it in a table

1. Put a `media-controller` folder with a `main.js` next to the table.
2. The table creates `JSMedia.Controller` as its media controller and names its displays. The
   object has the members GLF expects, and also answers to `BCP.Controller`, so a GLF table needs
   no other change.
3. A flasher with the source `ctrl://jsmedia/display?id=0` shows the first display.

[The guide](docs/guide.md) goes through each step, and [the reference](docs/reference.md) lists
everything a script can use.

## Develop in a browser

The same folder runs in Chrome without Visual Pinball, and reloads when you save. This needs
[Node.js](https://nodejs.org):

```sh
(cd js && npm install)
node js/dev.mjs --app=example/media-controller
```

Open `http://localhost:8000/`. The page shows every display, with buttons that stand in for the
table's rules. [The guide](docs/guide.md#8-work-in-a-browser) has more, and the same server puts the
screens on [a real machine](docs/guide.md#9-the-same-folder-on-a-real-machine).

## Technical notes

- **A small runtime, not a browser.** iOS allows no embedded browser and no JavaScript compiled
  while it runs. So the plugin has its own runtime: QuickJS-ng as the interpreter, WebGPU through
  wgpu-native, and its own Canvas 2D and WebAudio. Visual Pinball decodes the video and audio files.

  ```
   QuickJS-ng ── prelude.js (window, document, fetch, Image, timers, …)
       ├── WebGPU ─────────── wgpu-native (Metal, Vulkan, DX12, GL)
       ├── Canvas 2D ──────── own rasterizer and stb_truetype
       ├── <video>, <audio> ─ Visual Pinball's decoder
       └── WebAudio ───────── own audio graph
  ```

- **Speed.** On an Apple M1 Max at 1280x720 a frame of PixiJS with tweens, text and filters takes
  3 to 7 ms of the 16.7 ms available at 60 fps.
- **Time.** The script follows the game's time: when Visual Pinball pauses, the screens and sound stop too.
- **A runtime per game.** It is created when the table starts its media controller and destroyed
  when the game ends.

| Path | |
|---|---|
| `src/runtime/` | the runtime, its C API `jsrt.h`, and the browser features in `prelude.js` |
| `src/plugin/` | the Visual Pinball plugin: controller object, displays, audio, video |
| `src/kit/` | the kit a script imports, which the build puts in `assets/lib/jsmedia` |
| `js/` | the dev server, its page, and the media checker |
| `example/` | the example table with its rules, screens and sound |
| `platforms/` | one `external.sh` per platform |

## Building

#### Windows (x64)

```shell
BUILD_TYPE=Release ./platforms/windows-x64/external.sh
cmake -G "Visual Studio 18 2026" -A x64 -DPLATFORM=windows -DARCH=x64 -B build/windows-x64
cmake --build build/windows-x64 --config Release
```

#### Linux (x64)

```shell
BUILD_TYPE=Release ./platforms/linux-x64/external.sh
cmake -DPLATFORM=linux -DARCH=x64 -DCMAKE_BUILD_TYPE=Release -B build/linux-x64
cmake --build build/linux-x64
```

#### Linux (aarch64)

```shell
BUILD_TYPE=Release ./platforms/linux-aarch64/external.sh
cmake -DPLATFORM=linux -DARCH=aarch64 -DCMAKE_BUILD_TYPE=Release -B build/linux-aarch64
cmake --build build/linux-aarch64
```

#### macOS (arm64)

```shell
BUILD_TYPE=Release ./platforms/macos-arm64/external.sh
cmake -DPLATFORM=macos -DARCH=arm64 -DCMAKE_BUILD_TYPE=Release -B build/macos-arm64
cmake --build build/macos-arm64
```

#### iOS (arm64)

```shell
BUILD_TYPE=Release ./platforms/ios-arm64/external.sh
cmake -DPLATFORM=ios -DARCH=arm64 -DCMAKE_BUILD_TYPE=Release -B build/ios-arm64
cmake --build build/ios-arm64
```

#### iOS Simulator (arm64)

```shell
BUILD_TYPE=Release ./platforms/ios-simulator-arm64/external.sh
cmake -DPLATFORM=ios-simulator -DARCH=arm64 -DCMAKE_BUILD_TYPE=Release -B build/ios-simulator-arm64
cmake --build build/ios-simulator-arm64
```

#### Android (arm64-v8a)

```shell
BUILD_TYPE=Release ./platforms/android-arm64-v8a/external.sh
cmake -DPLATFORM=android -DARCH=arm64-v8a -DCMAKE_ANDROID_NDK=<path to NDK 29> -DCMAKE_BUILD_TYPE=Release -B build/android-arm64-v8a
cmake --build build/android-arm64-v8a
```

## Credits

The scripting object and BCP handling follow the
[VPX GMC plugin](https://github.com/vpinball/vpx-gmc-plugin) and mpcarr's
[vpx-bcp-controller](https://github.com/mpcarr/vpx-bcp-controller). It builds on
[GLF](https://github.com/mpcarr/vpx-glf), BCP from the Mission Pinball Framework,
[PixiJS](https://pixijs.com), [QuickJS-ng](https://github.com/quickjs-ng/quickjs) and
[wgpu-native](https://github.com/gfx-rs/wgpu-native).

The example table has its own [credits](example/README.md#credits).

## License

GPLv3+, see [LICENSE](LICENSE), which also lists what it does not cover: the downloaded libraries,
PixiJS, GLF, and the example table.
