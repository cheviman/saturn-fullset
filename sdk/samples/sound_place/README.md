# sound_place

Sounds with a place (`scsp/place.h`) in 3D. You are the white block; a red block circles you (a buzz), a green one passes
by along a line (a whistle that drops as it goes past), a blue one stands far off and beats. The posts show you turning
and walking.

| Pad 1 | |
|---|---|
| Left, Right | turn |
| Up, Down | walk |
| B | Doppler off and on |

The program gives each source its place and velocity and calls `scsp_place_sources_update()` once a frame: the level, pan
and pitch of each slot go to the sound driver in one command. The waves are made by the program, so there are no sound
assets.
