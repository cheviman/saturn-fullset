# The benchmark's baseline (#698)

Written by `sdk/tests/bench.py <build> --baseline write`, with `baseline.json`; don't edit it.

Revision 6e6cd2f1c, Release -O2, program BBB32035, on chevoz_headless 66901a4cb982. Each figure is a frame's: the median of 4 placements by 3 passes, and the least and the most of them. Times in ms, sizes in KB.

| Scene | draw | work | slave | vdp1 | fields | commands | faces | upload | vram | heap | lwram |
|---|---|---|---|---|---|---|---|---|---|---|---|
| cpu | 27.645<br>27.480 to 27.723 | 29.224<br>29.056 to 29.320 | 3.683<br>3.591 to 3.773 | 7.335<br>7.335 to 7.336 | 1.898<br>1.781 to 2.000 | 627.2 | 1280.0 | 0.000 | 20.000 | 444.5<br>444.5 to 444.5 | 771.1 |
| fill | 0.867<br>0.824 to 0.918 | 1.088<br>1.041 to 1.138 | 0.000 | 25.761<br>25.760 to 25.761 | 2.000 | 8.000 | 8.000 | 0.000 | 64.250 | 444.5<br>444.5 to 444.5 | 771.1 |
| mixed | 7.696<br>7.656 to 7.727 | 8.344<br>8.309 to 8.380 | 3.562<br>3.509 to 3.619 | 14.053<br>14.053 to 14.054 | 1.547<br>1.547 to 1.578 | 111.8 | 1163.0 | 0.000 | 4.188 | 444.5<br>444.5 to 444.5 | 771.1 |
| texture | 7.932<br>7.854 to 8.022 | 8.188<br>8.112 to 8.281 | 0.000 | 4.728<br>4.728 to 4.729 | 1.039<br>1.016 to 1.078 | 21.000 | 21.000 | 23.625 | 424.7 | 444.5<br>444.5 to 444.5 | 771.1 |

| Load, ms | total | SPR4 | SPR8 | SPR16 | TIL4 | TIL8 | PCM8 | PCM16 | MESH | TITLE | WATER | VOICE |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| | 308.7<br>308.5 to 308.9 | 14.514<br>14.448 to 14.565 | 14.956<br>14.910 to 14.998 | 14.895<br>14.836 to 14.927 | 14.503<br>14.494 to 14.570 | 14.916<br>14.861 to 14.975 | 20.828<br>20.748 to 20.882 | 14.697<br>14.645 to 14.742 | 15.976<br>15.941 to 16.035 | 59.982<br>59.878 to 60.075 | 96.769<br>96.695 to 97.023 | 26.586<br>26.543 to 26.662 |

The native's limits, which these figures have:

- The SCU DSP's programs take no time (#602): nothing here uses it, so a version that does looks better than it is.
- The VDP1's drawing times are not the console's (#607): read VDP1 and FIELDS between builds, not as the console's.
- Both SH-2s' misses of their caches on the same bus at once aren't charged (cheviman/saturn-chevoz#227): a scene split between them is slower on the console than here.
