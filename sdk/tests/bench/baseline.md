# The benchmark's baseline (#698)

Written by `sdk/tests/bench.py <build> --baseline write`, with `baseline.json`; don't edit it.

Revision 68f54b3cc, Release -O2, program 3AA75337, on chevoz_headless 730f07e8e763. Each figure is a frame's: the median of 4 placements by 3 passes, and the least and the most of them. Times in ms, sizes in KB.

| Scene | draw | work | slave | vdp1 | fields | commands | faces | upload | vram | heap | lwram |
|---|---|---|---|---|---|---|---|---|---|---|---|
| cpu | 27.590<br>26.940 to 28.277 | 29.163<br>28.498 to 29.862 | 3.737<br>3.650 to 3.862 | 7.335<br>7.335 to 7.336 | 1.852<br>1.781 to 2.000 | 627.2 | 1280.0 | 0.000 | 20.000 | 431.5 | 771.1 |
| fill | 0.908<br>0.834 to 0.933 | 1.127<br>1.054 to 1.150 | 0.000 | 25.760<br>25.760 to 25.761 | 2.000 | 8.000 | 8.000 | 0.000 | 64.250 | 431.5 | 771.1 |
| mixed | 7.643<br>7.582 to 7.708 | 8.289<br>8.228 to 8.353 | 3.523<br>3.509 to 3.536 | 14.030<br>14.030 to 14.031 | 1.547<br>1.531 to 1.562 | 112.0 | 1164.0 | 0.000 | 4.188 | 431.5 | 771.1 |
| texture | 4.801<br>4.738 to 4.817 | 5.062<br>5.001 to 5.076 | 0.000 | 4.727<br>4.727 to 4.728 | 1.016<br>1.000 to 1.078 | 21.000 | 21.000 | 23.625 | 424.7 | 431.5 | 771.1 |

| Load, ms | total | SPR4 | SPR8 | SPR16 | TIL4 | TIL8 | PCM8 | PCM16 | MESH | TITLE | WATER | VOICE |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| | 292.2<br>289.7 to 295.9 | 12.067<br>9.319 to 15.841 | 13.599<br>13.558 to 13.946 | 13.223<br>12.839 to 13.263 | 12.133<br>11.820 to 12.193 | 13.528<br>13.456 to 13.879 | 19.814<br>19.506 to 19.905 | 12.349<br>12.245 to 12.417 | 13.929<br>13.769 to 14.138 | 61.693<br>61.635 to 61.997 | 93.843<br>93.616 to 93.934 | 26.074<br>25.965 to 26.113 |

The native's limits, which these figures have:

- The SCU DSP's programs take no time (#602): nothing here uses it, so a version that does looks better than it is.
- The VDP1's drawing times are not the console's (#607): read VDP1 and FIELDS between builds, not as the console's.
- Both SH-2s' misses of their caches on the same bus at once aren't charged (cheviman/saturn-chevoz#227): a scene split between them is slower on the console than here.
