# The SDK's assets

The pictures, sounds, models, fonts and strings the samples and the tests carry are free: **CC0 1.0** (public domain
dedication, [`LICENSES/CC0-1.0.txt`](../LICENSES/CC0-1.0.txt)), so an example can be copied into a game whole, its
assets with it, with no permission to ask and no credit owed (#42). The code around them is MIT, as the rest of the
repository ([`LICENSE`](../LICENSE)).

Every asset under `sdk/samples/`, `sdk/tests/` and `sdk/art/` has a row here: where it came from and its licence. A row whose
name ends in `/` is every asset in that folder. An asset made for
this repository names the commit and the issue that brought it, and the script that writes it when there is one. One
taken from elsewhere names its author and its source, and is CC0 there too. `sdk/tests/assets_cc0.py` checks the table
against the files git tracks: a file with no row, a row with no file, or a licence other than CC0-1.0 fails it.

A game's own sounds need no preparing: `saturn_add_asset(<program> <file> USE menu|game|voice|effect)` takes a WAV, or
with ffmpeg installed an MP3, an Ogg, a FLAC or an MP4's sound, and converts it for that use
([`README.md`](README.md), "Sound and video codecs").

| File | Where it came from | Licence |
|---|---|---|
| `sdk/art/buttons/` | made for this repository by `make_buttons.py`: the two controllers from its own lines, the rest from the glyphs of `kenney/` (#1191, #1216) | CC0-1.0 |
| `sdk/art/buttons/kenney/` | Kenney, Input Prompts 1.5A (11-07-2026), https://www.kenney.nl, the files' own names (#1191) | CC0-1.0 |
| `sdk/samples/asset/picture.png` | made for this repository (0d3d8e3, #33) | CC0-1.0 |
| `sdk/samples/buttons/check/held.png` | made for this repository by `make_expected.py` (#1191) | CC0-1.0 |
| `sdk/samples/buttons/check/none.png` | made for this repository by `make_expected.py` (#1191) | CC0-1.0 |
| `sdk/samples/buttons/check/pad3d.png` | made for this repository by `make_expected.py` (#1216) | CC0-1.0 |
| `sdk/samples/demo3d/check/expected.png` | made for this repository: the demo's frame 349 from its start (frame 1200 on the US BIOS) on the native, `janus check --accept` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/crystal.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/crystal.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground00.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground00.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground01.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground01.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground02.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground02.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground03.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground03.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground10.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground10.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground11.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground11.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground12.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground12.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground13.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground13.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground20.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground20.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground21.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground21.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground22.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground22.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground23.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground23.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground30.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground30.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground31.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground31.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground32.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground32.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground33.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ground33.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/obelisk.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/obelisk.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/pyramid.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/pyramid.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ring.mtl` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/demo3d/models/ring.obj` | made for this repository by `make_models.py` (#666) | CC0-1.0 |
| `sdk/samples/editors/cave.png` | made for this repository by `make_assets.py`: the cave's picture (#691) | CC0-1.0 |
| `sdk/samples/editors/cave_tiles.png` | made for this repository by `make_assets.py`: the cave's tile set (#691) | CC0-1.0 |
| `sdk/samples/editors/caves.ldtk` | made for this repository by `make_assets.py`: the cave in LDtk's format (#691) | CC0-1.0 |
| `sdk/samples/editors/hero.aseprite` | made for this repository by `make_assets.py`: the hero in Aseprite's format (#691) | CC0-1.0 |
| `sdk/samples/editors/hero.png` | made for this repository by `make_assets.py`: the hero's frames (#691) | CC0-1.0 |
| `sdk/samples/editors/hero_moved.png` | made for this repository by `make_assets.py`: `hero.png` with one dot changed, a control (#691) | CC0-1.0 |
| `sdk/samples/editors/village.tmj` | made for this repository by `make_assets.py`: the village in Tiled's format (#691) | CC0-1.0 |
| `sdk/samples/editors/village.tsj` | made for this repository by `make_assets.py`: its tile set in Tiled's format (#691) | CC0-1.0 |
| `sdk/samples/editors/village_decor.png` | made for this repository by `make_assets.py`: the village's decor layer (#691) | CC0-1.0 |
| `sdk/samples/editors/village_ground.png` | made for this repository by `make_assets.py`: the village's ground layer (#691) | CC0-1.0 |
| `sdk/samples/editors/village_tiles.png` | made for this repository by `make_assets.py`: the village's tile set (#691) | CC0-1.0 |
| `sdk/samples/effects/blast.wav` | made for this repository by `make_effects.py` (#1096) | CC0-1.0 |
| `sdk/samples/effects/coin.wav` | made for this repository by `make_effects.py` (#1096) | CC0-1.0 |
| `sdk/samples/effects/engine.wav` | made for this repository by `make_effects.py` (#1096) | CC0-1.0 |
| `sdk/samples/effects/hit.wav` | made for this repository by `make_effects.py` (#1096) | CC0-1.0 |
| `sdk/samples/effects/shot.wav` | made for this repository by `make_effects.py` (#1096) | CC0-1.0 |
| `sdk/samples/ember_tide/boom.wav` | made for this repository by `make_audio.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/boss.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/boss_arm.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/bullet.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/charge.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/charge.wav` | made for this repository by `make_audio.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/check/expected.png` | made for this repository: the game's title on the native after 1380 frames, taken by `janus check --accept` (#664, #658) | CC0-1.0 |
| `sdk/samples/ember_tide/cliffs.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/ember.sf2` | made for this repository by `make_audio.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/explosion.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/fog.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/gull.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/hit.wav` | made for this repository by `make_audio.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/item.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/item.wav` | made for this repository by `make_audio.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/logo.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/mine.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/over.mid` | made for this repository by `make_audio.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/player.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/ray.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/sea.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/shot.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/shot.wav` | made for this repository by `make_audio.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/sky_far.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/tide.mid` | made for this repository by `make_audio.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/title.mid` | made for this repository by `make_audio.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/title.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/ember_tide/water.png` | made for this repository by `make_art.py` (#664) | CC0-1.0 |
| `sdk/samples/japanese/fonts/codes.bdf` | made for this repository by `make_font.py`, each character drawn as its code point (#696) | CC0-1.0 |
| `sdk/samples/japanese/fonts/codes_moved.bdf` | made for this repository by `make_font.py`, `codes.bdf` with one dot moved (#696) | CC0-1.0 |
| `sdk/samples/japanese/ja.po` | made for this repository: a story of its own and the characters of the first three school years (#696) | CC0-1.0 |
| `sdk/samples/japanese/sjis/ja.po` | made for this repository by `make_font.py`: `ja.po` in Shift-JIS (#696) | CC0-1.0 |
| `sdk/samples/music/music.wav` | made for this repository by `make_music.py` (#17) | CC0-1.0 |
| `sdk/samples/music/voice.wav` | made for this repository by `make_music.py` (#487) | CC0-1.0 |
| `sdk/samples/notices/expected/notices_cartridge.png` | made for this repository: the screen on the native, `sdk/tests/notices.py --accept` (#1095) | CC0-1.0 |
| `sdk/samples/notices/expected/notices_disc.png` | made for this repository: the screen on the native, `sdk/tests/notices.py --accept` (#1095) | CC0-1.0 |
| `sdk/samples/notices/expected/notices_error.png` | made for this repository: the screen on the native, `sdk/tests/notices.py --accept` (#1095) | CC0-1.0 |
| `sdk/samples/notices/expected/notices_full.png` | made for this repository: the screen on the native, `sdk/tests/notices.py --accept` (#1095) | CC0-1.0 |
| `sdk/samples/notices/expected/notices_size.png` | made for this repository: the screen on the native, `sdk/tests/notices.py --accept` (#1095) | CC0-1.0 |
| `sdk/samples/notices/expected/notices_unformatted.png` | made for this repository: the screen on the native, `sdk/tests/notices.py --accept` (#1095) | CC0-1.0 |
| `sdk/samples/notices/expected/notices_styled_cartridge.png` | made for this repository: the screen on the native, `sdk/tests/notices.py --accept` (#1095) | CC0-1.0 |
| `sdk/samples/notices/expected/notices_styled_disc.png` | made for this repository: the screen on the native, `sdk/tests/notices.py --accept` (#1095) | CC0-1.0 |
| `sdk/samples/notices/expected/notices_styled_error.png` | made for this repository: the screen on the native, `sdk/tests/notices.py --accept` (#1095) | CC0-1.0 |
| `sdk/samples/notices/expected/notices_styled_full.png` | made for this repository: the screen on the native, `sdk/tests/notices.py --accept` (#1095) | CC0-1.0 |
| `sdk/samples/notices/expected/notices_styled_size.png` | made for this repository: the screen on the native, `sdk/tests/notices.py --accept` (#1095) | CC0-1.0 |
| `sdk/samples/notices/expected/notices_styled_unformatted.png` | made for this repository: the screen on the native, `sdk/tests/notices.py --accept` (#1095) | CC0-1.0 |
| `sdk/samples/notices/font.png` | made from `sdk/tests/font_file/fonts/PixelOperator.ttf` at 16 dots by `make_art.py` (#1095) | CC0-1.0 |
| `sdk/samples/notices/font.txt` | made for this repository by `make_art.py` (#1095) | CC0-1.0 |
| `sdk/samples/notices/sky.png` | made for this repository by `make_art.py` (#1095) | CC0-1.0 |
| `sdk/samples/palette/cells16.png` | made for this repository (420bf1a, #83) | CC0-1.0 |
| `sdk/samples/palette/cells256.png` | made for this repository (420bf1a, #83) | CC0-1.0 |
| `sdk/samples/pcm/tone16.wav` | made for this repository by `make_tones.py` (20696dc, #84) | CC0-1.0 |
| `sdk/samples/pcm/tone8.wav` | made for this repository by `make_tones.py` (20696dc, #84) | CC0-1.0 |
| `sdk/samples/player_disc/levels/first.txt` | made for this repository (#1099) | CC0-1.0 |
| `sdk/samples/sound_place/drum.mtl` | made for this repository, a block (#1242) | CC0-1.0 |
| `sdk/samples/sound_place/drum.obj` | made for this repository, a block (#1242) | CC0-1.0 |
| `sdk/samples/sound_place/engine.mtl` | made for this repository, a block (#1242) | CC0-1.0 |
| `sdk/samples/sound_place/engine.obj` | made for this repository, a block (#1242) | CC0-1.0 |
| `sdk/samples/sound_place/listener.mtl` | made for this repository, a block (#1242) | CC0-1.0 |
| `sdk/samples/sound_place/listener.obj` | made for this repository, a block (#1242) | CC0-1.0 |
| `sdk/samples/sound_place/post.mtl` | made for this repository, a block (#1242) | CC0-1.0 |
| `sdk/samples/sound_place/post.obj` | made for this repository, a block (#1242) | CC0-1.0 |
| `sdk/samples/sound_place/siren.mtl` | made for this repository, a block (#1242) | CC0-1.0 |
| `sdk/samples/sound_place/siren.obj` | made for this repository, a block (#1242) | CC0-1.0 |
| `sdk/samples/stream/long8.wav` | made for this repository by `make_long.py` (1974464, #175) | CC0-1.0 |
| `sdk/samples/tiles/big.png` | made for this repository (e1d10b9, #129) | CC0-1.0 |
| `sdk/samples/tiles/plane.png` | made for this repository (e1d10b9, #129) | CC0-1.0 |
| `sdk/samples/tiles/sheet.png` | made for this repository (e1d10b9, #129) | CC0-1.0 |
| `sdk/samples/viewer/model.mtl` | made for this repository (fa2d886, #86) | CC0-1.0 |
| `sdk/samples/viewer/model.obj` | made for this repository (fa2d886, #86) | CC0-1.0 |
| `sdk/samples/viewer/model.png` | made for this repository (fa2d886, #86) | CC0-1.0 |
| `sdk/samples/walker/visor.png` | made for this repository by `make_model.py` (#1047) | CC0-1.0 |
| `sdk/samples/walker/walk_0.dae` | made for this repository by `make_model.py` (#1047) | CC0-1.0 |
| `sdk/samples/walker/walk_1.dae` | made for this repository by `make_model.py` (#1047) | CC0-1.0 |
| `sdk/samples/walker/walk_2.dae` | made for this repository by `make_model.py` (#1047) | CC0-1.0 |
| `sdk/samples/walker/walk_3.dae` | made for this repository by `make_model.py` (#1047) | CC0-1.0 |
| `sdk/samples/walker/walk_4.dae` | made for this repository by `make_model.py` (#1047) | CC0-1.0 |
| `sdk/samples/walker/walk_5.dae` | made for this repository by `make_model.py` (#1047) | CC0-1.0 |
| `sdk/samples/walker/walk_6.dae` | made for this repository by `make_model.py` (#1047) | CC0-1.0 |
| `sdk/samples/walker/walk_7.dae` | made for this repository by `make_model.py` (#1047) | CC0-1.0 |
| `sdk/tests/bench/check/cpu/check/expected.png` | made for this repository: `bench_still`'s frame 1050 on the native, `janus check --accept` (#698) | CC0-1.0 |
| `sdk/tests/bench/check/fill/check/expected.png` | made for this repository: `bench_still`'s frame 1355 on the native, `janus check --accept` (#698) | CC0-1.0 |
| `sdk/tests/bench/check/load/check/expected.png` | made for this repository: `bench_still`'s frame 2300 on the native, `janus check --accept` (#698) | CC0-1.0 |
| `sdk/tests/bench/check/mixed/check/expected.png` | made for this repository: `bench_still`'s frame 1660 on the native, `janus check --accept` (#698) | CC0-1.0 |
| `sdk/tests/bench/check/texture/check/expected.png` | made for this repository: `bench_still`'s frame 1960 on the native, `janus check --accept` (#698) | CC0-1.0 |
| `sdk/tests/file/data/UPPER.TXT` | made for this repository (030759b, #195) | CC0-1.0 |
| `sdk/tests/file/data/hello.txt` | made for this repository (030759b, #195) | CC0-1.0 |
| `sdk/tests/malloc_errno/data/hello.txt` | made for this repository (#1231) | CC0-1.0 |
| `sdk/tests/map_pictures/hills.png` | made for this repository by `make_pictures.py`: the ground and the sky (#1077) | CC0-1.0 |
| `sdk/tests/map_pictures/trees.png` | made for this repository by `make_pictures.py`: the trees over them (#1077) | CC0-1.0 |
| `sdk/tests/font_file/bitmap/chars.txt` | made for this repository (7c4f3fb5, #695) | CC0-1.0 |
| `sdk/tests/font_file/bitmap/en.po` | made for this repository (7c4f3fb5, #695) | CC0-1.0 |
| `sdk/tests/font_file/fonts/PixelOperator-24.bdf` | made from `PixelOperator.ttf` at 24 dots to the em by `make_bdf.py` (#751) | CC0-1.0 |
| `sdk/tests/font_file/fonts/PixelOperator.ttf` | Pixel Operator by Jayvee Enaguas (HarvettFox96), CC0, unchanged from the author's DaFont upload, <https://www.dafont.com/pixel-operator.font>, version 2018.10.04-1 (#751) | CC0-1.0 |
| `sdk/tests/font_file/outline/chars.txt` | made for this repository (7c4f3fb5, #695) | CC0-1.0 |
| `sdk/tests/font_file/outline/en.po` | made for this repository (7c4f3fb5, #695) | CC0-1.0 |
| `sdk/tests/font_file/sheet.png` | made from `fonts/PixelOperator-24.bdf` by `make_sheet.py` (7c4f3fb5, #695, #751) | CC0-1.0 |
| `sdk/tests/font_file/sheet_moved.png` | made from `fonts/PixelOperator-24.bdf` by `make_sheet.py --control` (7c4f3fb5, #695, #751) | CC0-1.0 |
| `sdk/tests/game2d/band.png` | made for this repository by `make_rotmap_assets.py` (f5af4ba8, #720) | CC0-1.0 |
| `sdk/tests/game2d/beam.png` | made for this repository by `make_effects_maps.py` (32e83fe7, #718) | CC0-1.0 |
| `sdk/tests/game2d/checker.png` | made for this repository by `make_rotmap_assets.py` (f5af4ba8, #720) | CC0-1.0 |
| `sdk/tests/game2d/checker_big.png` | made for this repository by `make_rotmap_assets.py` (#857) | CC0-1.0 |
| `sdk/tests/game2d/fog.png` | made for this repository by `make_effects_maps.py` (32e83fe7, #718) | CC0-1.0 |
| `sdk/tests/game2d/glow.png` | made for this repository by `make_blend_assets.py` (01da1bff, #721) | CC0-1.0 |
| `sdk/tests/game2d/ground.png` | made for this repository by `make_blend_assets.py` (01da1bff, #721) | CC0-1.0 |
| `sdk/tests/game2d/lines_map.png` | made for this repository by `make_lines_maps.py` (855e3e84, #717) | CC0-1.0 |
| `sdk/tests/game2d/logo.png` | the Cheviman Ports logo, Sebastian Toyos's own, halved by `make_logo.py` from the ports' boot picture (79b7ceb1, #719) | CC0-1.0 |
| `sdk/tests/game2d/mosaic_map.png` | made for this repository by `make_lines_maps.py` (855e3e84, #717) | CC0-1.0 |
| `sdk/tests/game2d/panel.png` | made for this repository by `make_effects_maps.py` (32e83fe7, #718) | CC0-1.0 |
| `sdk/tests/game2d/pong_replay_frames/1084.png` | made for this repository: `pong`'s frame 1084 on the native, its recording played back (#1002) | CC0-1.0 |
| `sdk/tests/game2d/pong_replay_frames/1200.png` | made for this repository: `pong`'s frame 1200 on the native, its recording played back (#1002) | CC0-1.0 |
| `sdk/tests/game2d/pong_replay_frames/1400.png` | made for this repository: `pong`'s frame 1400 on the native, its recording played back (#1002) | CC0-1.0 |
| `sdk/tests/game2d/pong_replay_frames/1600.png` | made for this repository: `pong`'s frame 1600 on the native, its recording played back (#1002) | CC0-1.0 |
| `sdk/tests/game2d/pong_replay_frames/3180.png` | made for this repository: `pong`'s frame 3180 on the native, its recording played back (#1002) | CC0-1.0 |
| `sdk/tests/game2d/pong_replay_frames/900.png` | made for this repository: `pong`'s frame 900 on the native, its recording played back (#1002) | CC0-1.0 |
| `sdk/tests/game2d/priority_a.wav` | made for this repository by `make_priority_sounds.py` (#1243) | CC0-1.0 |
| `sdk/tests/game2d/priority_b.wav` | made for this repository by `make_priority_sounds.py` (#1243) | CC0-1.0 |
| `sdk/tests/game2d/priority_long.wav` | made for this repository by `make_priority_sounds.py` (#1243) | CC0-1.0 |
| `sdk/tests/game2d/sync_map.png` | made for this repository by `make_sync_map.py` (4c856343, #716) | CC0-1.0 |
| `sdk/tests/mic3d/baked.mtl` | made for this repository by `baked.py --make` (#957) | CC0-1.0 |
| `sdk/tests/mic3d/baked.png` | made for this repository by `baked.py --make` (#957) | CC0-1.0 |
| `sdk/tests/mic3d/baked_lamps.obj` | made for this repository by `baked.py --make` (#957) | CC0-1.0 |
| `sdk/tests/mic3d/baked_lamps.txt` | made for this repository by `baked.py --make` (#957) | CC0-1.0 |
| `sdk/tests/mic3d/lamps_brick.png` | made for this repository by `lamps.py --make` (#1010) | CC0-1.0 |
| `sdk/tests/mic3d/lamps_room.mtl` | made for this repository by `lamps.py --make` (#1010) | CC0-1.0 |
| `sdk/tests/mic3d/lamps_room.obj` | made for this repository by `lamps.py --make` (#1010) | CC0-1.0 |
| `sdk/tests/mic3d/lamps_room.txt` | made for this repository by `lamps.py --make` (#1010) | CC0-1.0 |
| `sdk/tests/mic3d/lamps_tile.png` | made for this repository by `lamps.py --make` (#1010) | CC0-1.0 |
| `sdk/tests/mic3d/optimize.mtl` | made for this repository by `optimize.py --make` (#699) | CC0-1.0 |
| `sdk/tests/mic3d/optimize.png` | made for this repository by `optimize.py --make` (#699) | CC0-1.0 |
| `sdk/tests/mic3d/optimize_quads.obj` | made for this repository by `optimize.py --make` (#699) | CC0-1.0 |
| `sdk/tests/mic3d/point_ball.mtl` | made for this repository by `point.py --make` (#958) | CC0-1.0 |
| `sdk/tests/mic3d/point_ball.obj` | made for this repository by `point.py --make` (#958) | CC0-1.0 |
| `sdk/tests/mic3d/reduce_cask.mtl` | made for this repository by `reduce.py --make` (#1015) | CC0-1.0 |
| `sdk/tests/mic3d/reduce_cask.obj` | made for this repository by `reduce.py --make` (#1015) | CC0-1.0 |
| `sdk/tests/mic3d/reduce_cask.txt` | made for this repository by `reduce.py --make` (#1015) | CC0-1.0 |
| `sdk/tests/mic3d/reduce_hoop.png` | made for this repository by `reduce.py --make` (#1015) | CC0-1.0 |
| `sdk/tests/mic3d/reduce_staves.png` | made for this repository by `reduce.py --make` (#1015) | CC0-1.0 |
| `sdk/tests/mic3d/texture_colors.mtl` | made for this repository by `texture_colors.py --make` (#704) | CC0-1.0 |
| `sdk/tests/mic3d/texture_colors.obj` | made for this repository by `texture_colors.py --make` (#704) | CC0-1.0 |
| `sdk/tests/mic3d/texture_colors.png` | made for this repository by `texture_colors.py --make` (#704) | CC0-1.0 |
| `sdk/tests/model_cost/fit.mtl` | made for this repository by `make_models.py` (#1050) | CC0-1.0 |
| `sdk/tests/model_cost/loose_0.obj` | made for this repository by `make_models.py` (#1050) | CC0-1.0 |
| `sdk/tests/model_cost/loose_1.obj` | made for this repository by `make_models.py` (#1050) | CC0-1.0 |
| `sdk/tests/model_cost/loose_2.obj` | made for this repository by `make_models.py` (#1050) | CC0-1.0 |
| `sdk/tests/model_cost/loose_3.obj` | made for this repository by `make_models.py` (#1050) | CC0-1.0 |
| `sdk/tests/model_cost/sheet_0.obj` | made for this repository by `make_models.py` (#1050) | CC0-1.0 |
| `sdk/tests/model_cost/sheet_1.obj` | made for this repository by `make_models.py` (#1050) | CC0-1.0 |
| `sdk/tests/model_cost/sheet_2.obj` | made for this repository by `make_models.py` (#1050) | CC0-1.0 |
| `sdk/tests/model_cost/sheet_3.obj` | made for this repository by `make_models.py` (#1050) | CC0-1.0 |
| `sdk/tests/model/house.mtl` | made for this repository (e09c177, #141) | CC0-1.0 |
| `sdk/tests/model/house.obj` | made for this repository (e09c177, #141) | CC0-1.0 |
| `sdk/tests/model/house_textured.mtl` | made for this repository (a388192, #140) | CC0-1.0 |
| `sdk/tests/model/house_textured.obj` | made for this repository (a388192, #140) | CC0-1.0 |
| `sdk/tests/model/house_textured.png` | made for this repository (a388192, #140) | CC0-1.0 |
| `sdk/tests/model/house_tri.obj` | made for this repository (0804a35, #141) | CC0-1.0 |
| `sdk/tests/overlay/assets_rock.obj` | made for this repository: a pyramid (#1217) | CC0-1.0 |
| `sdk/tests/song/song.mid` | made for this repository by `make_song.py` (#107) | CC0-1.0 |
| `sdk/tests/song/song.sf2` | made for this repository by `make_song.py` (#107) | CC0-1.0 |
| `sdk/tests/tga_cmap/colours16.tga` | made for this repository by `make_images.py` (#769, #770) | CC0-1.0 |
| `sdk/tests/tga_cmap/colours17.tga` | made for this repository by `make_images.py` (#769, #770) | CC0-1.0 |
| `sdk/tests/tga_cmap/map15.tga` | made for this repository by `make_images.py` (#775) | CC0-1.0 |
| `sdk/tests/tga_cmap/map16.tga` | made for this repository by `make_images.py` (#775) | CC0-1.0 |
| `sdk/tests/tga_cmap/odd.tga` | made for this repository by `make_images.py` (#776) | CC0-1.0 |
| `sdk/tests/tga_cmap/rle16.tga` | made for this repository by `make_images.py` (#775) | CC0-1.0 |
| `sdk/tests/tga_cmap/true16.tga` | made for this repository by `make_images.py` (#775) | CC0-1.0 |
| `sdk/tests/text/en.po` | made for this repository (1e75010, #38) | CC0-1.0 |
| `sdk/tests/text/es.po` | made for this repository (1e75010, #38) | CC0-1.0 |
| `sdk/tests/text/font.png` | made for this repository by `make_font.py` (1e75010, #38) | CC0-1.0 |
| `sdk/tests/text/font.txt` | made for this repository by `make_font.py` (1e75010, #38) | CC0-1.0 |
| `sdk/tests/text/font_moved.png` | made for this repository by `make_font.py` (1e75010, #38) | CC0-1.0 |
| `sdk/tests/tracker/moved.xm` | made for this repository by `make_module.py` (#707) | CC0-1.0 |
| `sdk/tests/tracker/song.it` | made for this repository by `make_module.py` (#707) | CC0-1.0 |
| `sdk/tests/tracker/song.xm` | made for this repository by `make_module.py` (#707) | CC0-1.0 |
