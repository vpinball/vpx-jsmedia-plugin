# The example table

The VPW Basic Example Table with its rules in [GLF](https://github.com/mpcarr/vpx-glf) and its
screens and sound from JS Media, in a Spike 2 style VR cabinet. [The guide](https://github.com/jsm174/vpx-jsmedia-plugin/blob/master/docs/guide.md) starts
from a copy of this folder.

Install the [JS Media plugin](https://github.com/jsm174/vpx-jsmedia-plugin#install), open `jsmedia-example.vpz` in Visual Pinball and press start.
Nothing needs building: PixiJS and the kit that `main.js` imports come with the plugin.

| | |
|---|---|
| `jsmedia-example.vpz` | the table. Its script loads GLF and `rules.vbs`; the VPW table's physics and Fleep sound code follows, as in the original |
| `jsmedia-example.ini` | turns the plugin on for this table and puts its screen on the ScoreView window |
| `jsmedia-example.directb2s` | the backglass for a cabinet's backglass window; the table lights it when the screens have booted and blinks it when the mini game starts |
| `two-screen/` | the same ini and backglass for a cabinet with two screens: the screen is inside the backglass and the ScoreView is off. Copy both over the files above |
| `vpx-glf.vbs` | GLF, which runs the rules |
| `rules.vbs` | the rules: what scores, and which slide and sound each event plays |
| `media-controller/main.js` | the backbox screen's slides and the sounds; the plugin runs this file |
| `media-controller/mini.js` | the slides of the second display on the playfield |
| `media-controller/video.js` | the mini game on the second display, which the flippers play |
| `media-controller/plasma.js` | the background shader of the game slide |
| `media-controller/media/` | the music, the attract video and the mini game's pictures, [credited below](#credits) |
| `media-controller/dev.js` | buttons that act like the table, for working in a browser with [the dev server](https://github.com/jsm174/vpx-jsmedia-plugin/blob/master/docs/reference.md#the-dev-server) |

## How it plays

| | |
|---|---|
| Spinner | 100 a spin; the count stays with you from ball to ball |
| 25 spins | 5,000 jackpot |
| Bumpers | 50 each |
| Slingshots | 10 each |
| Saucer | 1,000, holds the ball for the mini game: press the action button on the lockdown bar to start, then the flippers to jump the runner over holes on the small display, 500 a jump. Then the ball is kicked back out |
| End of ball | everything you hit also builds a bonus, counted up on its own screen before the next ball |

## Credits

- Table: derived from the [VPW Basic Example Table](https://github.com/VPin-Workshop/vpw-basic-example-table) by VPin Workshop, with Fleep's mechanical sounds and nFozzy's and Rothbauerw's physics corrections.
- Rules: [GLF](https://github.com/mpcarr/vpx-glf), the Game Logic Framework, by mpcarr.
- Mini game: after the video mode of the [FlexDMD](https://github.com/vbousquet/flexdmd) demo table by Vincent Bousquet, which is also where its runner and graveyard art come from. FlexDMD is under the Apache License 2.0.

The files in `media-controller/media/`:

| File | What | By | License |
|---|---|---|---|
| `music.m4a` | "Drop Tuned Bounce", unchanged apart from re-encoding | BudgetPixel | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| `audio/*.wav` | ten effects from "The Essential Retro Video Game Sound Effects Collection", unchanged | Juhani Junkala | CC0 |
| `images/runner.png` | "Adventure Girl" sprites: 28 of its frames on one sheet | pzUH, Game Art 2D | CC0 |
| `images/graveyard.png`, `images/ground.png` | "Graveyard Tileset": its background and one tile | pzUH, Game Art 2D | CC0 |
| `videos/attract.mp4` | this table, filmed in Visual Pinball | this project | GPLv3+ |

The spinner's rising pitch, the jackpot and the bonus count are those effects played faster, later or together, in `main.js`.
