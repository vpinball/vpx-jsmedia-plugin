# Changelog

Versions follow [Semantic Versioning](https://semver.org). Until 1.0.0, a minor version may change the scripting object,
the plugin's settings or what a media controller script can use.

## 0.1.0

- Runs a JavaScript media controller inside Visual Pinball, with WebGPU, Canvas 2D, video and WebAudio, and no browser.
- `JSMedia.Controller` scripting object with the members GLF expects from a BCP media controller.
- A Visual Pinball display for each display the table registers (`ctrl://jsmedia/display?id=N`), and sound through Visual Pinball's mixer.
- Runs `media-controller/main.js` next to the table as plain JavaScript modules, with nothing to build.
- Ships PixiJS, pixi-filters and a kit (`jsmedia/kit`, `jsmedia/bcp`, `jsmedia/ui`, `jsmedia/tween`) for scripts to import.
- Slides on every display, sounds from files or made in code, and events to and from the rules for a game on a screen.
- An example table with a mini game, a bonus screen, several players, and a dev page that stands in for the table in a browser.
- Follows Visual Pinball's game time: it pauses when the game does.
- Builds for macOS arm64, Linux x64 and aarch64, Windows x64, iOS arm64 and Android arm64-v8a.
- On iOS and Android it is one library that Visual Pinball's build adds with `VPX_EXTRA_STATIC_PLUGIN_DIRS`.
