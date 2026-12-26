# Corner pace on new tracks

The driver uses three speed factors measured from archived laps. It can start
with just a track and car. Genghost and UNIT both try a faster corner in the
game's own simulation and keep the result only when the complete lap improves.
The factors change target speeds. Tire grip, engine power, penalties and
playback physics are unchanged.

## Generate a ghost

Choose **Generate replay** in the desktop or Android app and leave **Route
search** selected. The equivalent command for a 30-minute search is

```sh
genghost --data-dir stunts TRACK.TRK PMIN --seconds 1800 --cores 4 --output FAST.RPL
genghost --data-dir stunts FAST.RPL PMIN --verify
```

To spend more time on the best lap, preserve the original file and run

```sh
genghost --data-dir stunts FAST.RPL --fine-tune --seconds 1800 --cores 4 --output FASTER.RPL
```

[Ghost generation](genghost.md#corner-pace) describes when the section trials
run in Route search and State search. Use `--strategy legacy` to reproduce
the original route optimizer without the speed trials.
For live racing, select UNIT as opponent 7. Preparation still takes ten
seconds. Only unrestricted preparation after a clean lap tries the sampled
speeds. Live steering after a collision uses the normal grip estimate.

## Calibration

The split uses the SHA-256 digest of the 900 road cells followed by the
900 terrain cells. The track name, horizon and padding have no effect.
Digests starting with 0 through 3 are reserved for evaluation. This kept
135 layouts and their aliases out of calibration.

Of 3,336 eligible 20 Hz solo laps with stock cars in the training split,
3,324 finished under native verification. For each of 340 layouts, the fastest
lap including penalties was checked again with `repldump`. A bend needs at
least five consecutive frames steering in the same direction, at least
22.5 degrees of heading change, little pitch or roll and four wheels on
paved road, dirt or ice. Each bend contributes one median speed divided by
the instantaneous grip estimate, calculated per frame.

| Statistic across 2,050 bends | Factor |
| --- | ---: |
| 50th percentile | 1.059643 |
| 65th percentile | 1.228230 |
| 75th percentile | 1.438131 |

Only 297 bends showed no sliding. These factors are deliberately aggressive
search choices. They give no guarantee of safe passage. The drivers apply
them to their own corner estimates and test each proposal. No archived
steering commands, course identifiers or learned routes ship with the model.

## Route search on 48 further layouts

The decision to enable corner trials by default used layouts 24 through 71
in digest order. These layouts were excluded from calibration and the earlier
comparisons. Each search received just the track, manual PMIN, one worker,
seed 1 and 1,200 evaluations at 20 Hz with default physics and OWOOT off.
Both methods finished every layout without penalties. Native verification
and independent `repldump` playback confirmed all 96 laps.

| Optimizer | Faster laps | Ties | Total seconds |
| --- | ---: | ---: | ---: |
| Original route optimizer (`legacy`) | 3 | 2 | 6,248.95 |
| Route search with corner trials | 43 | 2 | 5,707.45 |

The combined time fell by 541.50 seconds (8.67%). Route search lost 0.05
seconds on GYULA, 6.95 on GYOR and 2.00 on ZCT294. Both types of trial draw
from the same budget, so a corner trial can displace a useful route attempt.
This comparison holds the number of attempts fixed. It does not measure
equal wall-clock time, other cars, State search or UNIT.

The new default reproduced the earlier explicit `--strategy pace` replay
byte for byte on all 48 layouts. A separate fine-tuning pass used the faster
of the two replays per layout, preferring Route search on ties. With the
same seed, one worker and 1,200 additional evaluations per layout, 44 laps
improved. The combined time fell from 5,698.45 to 5,666.35 seconds. All 48
final replays passed both playback checks without penalties.

### State search check

A smaller comparison used layouts 24 through 31 and 5,000 evaluations per
build. The earlier State search and the version with corner trials both
finished seven layouts without penalties. ZURICH improved from 118.75 to
118.35 seconds. Six times were unchanged and neither build finished ALKMAAR.
Repeating the updated search with two workers reproduced all seven replays
byte for byte, including matching task hashes, and the same unfinished run.
This sample gives little evidence of a general speed gain for State search.

## Adaptive search and connected stunts

The follow-up compared two builds of Corner pace. The first used the fixed
one-in-eight schedule in the original comparison below. The second allowed
more section trials after a verified gain. Both searches started with just
the geometry, manual PMIN, 20 Hz, OWOOT off, seed 1 and one worker for ten
seconds. Layouts 12 through 17 had been kept out of calibration and the
earlier comparison. The last column used an additional 15 seconds of
standard fine-tuning per updated ghost. All 18 laps finished penalty-free
and passed both native verification and independent playback.

| Track | Fixed schedule | Adaptive schedule | After fine-tuning |
| --- | ---: | ---: | ---: |
| ZCT155 | 125.40 | 116.55 | 113.85 |
| 4K2019-4 | 123.25 | 122.50 | 118.30 |
| ZCT279 | 120.55 | 120.20 | 119.05 |
| ZCT300 | 123.65 | 123.20 | 122.95 |
| SUKKUR | 60.45 | 59.40 | 58.20 |
| ZCT95 | 171.40 | 171.40 | 166.05 |
| **Total** | **724.70** | **713.25** | **698.40** |

ZCT155 accounted for 8.85 seconds of the 11.45-second gain. This small
sample gives limited evidence about performance on other tracks.

### Fresh comparison of both drivers

The final check used six further layouts, indices 18 through 23, with no
adjustment after looking at those results. Both UNIT builds had ten seconds
for synchronous preparation, an empty cache, a stationary player and a
300-second race limit. The harness verified every recorded frame. Ghost
generation used the same settings as the previous table. The last column
again adds 15 seconds of standard fine-tuning. All times include penalties.

| Track | Earlier UNIT | Updated UNIT | Fixed schedule | Adaptive schedule | After fine-tuning |
| --- | ---: | ---: | ---: | ---: | ---: |
| R4K74 | 82.75 | 82.75 | 8.60 | 8.60 | 8.30 |
| ZCT293 | 148.15 | 147.20 | 157.65 | 152.00 | 144.85 |
| Pecs | 95.45 | 93.95 | 88.50 | 86.60 | 85.30 |
| ZCT196 | 55.10 | 55.10 | 53.20 | 53.20 | 52.45 |
| VAC | 102.30 | 110.10 | 95.10 | 94.80 | 94.20 |
| ZCT41 | No finish | No finish | 150.70 | 150.60 | 137.55 |

UNIT was faster twice, tied twice and lost once. Both builds crashed on
ZCT41. Across their five common finishes, the updated driver took 5.35
seconds longer in total. On VAC the earlier build had a complete lap ready.
The updated build needed a live recheck and stopped for 1.95 seconds.

Across both sets of six layouts the adaptive ghost search was faster nine
times and tied three times. The combined time fell from 1,278.45 to
1,259.05 seconds before fine-tuning. On R4K74 both builds found an unusually
short finish that passed both playback checks with OWOOT off. These times
do not establish performance under strict road rules.

The 137.55-second ZCT41 result includes a 27-second penalty. In a separate
experiment, repeating the first 5,935 fine-tuning evaluations reproduced
the last clean run at 139.25 seconds. Another 20 seconds of fine-tuning
from there with seed 2 gave a verified 130.55 with no penalty. This extra
attempt is excluded from the equal-budget comparison.

### Live development checks

The live driver went through several iterations on the following tracks.
These are development checks against the first Corner pace build. Both builds
had ten seconds of synchronous preparation with an empty cache. The test
player stayed stationary. The harness verified every recorded opponent
command. The limit was 600 seconds in game time for the first five tracks
and 300 for the remaining three. All six updated finishes were penalty-free.

| Track | Earlier UNIT | Updated UNIT | Longest updated stop |
| --- | ---: | ---: | ---: |
| KOMAROM | No finish | 88.95 | 0.00 |
| ZCT61 | No finish | 145.20 | 0.00 |
| ZCT47 | 242.35 | 151.95 | 0.00 |
| ZCT258 | 66.65 | 69.80 | 0.00 |
| ZCT103 | 142.85 | 142.95 | 0.00 |
| ZCT155 | 117.70 | 117.70 | 0.00 |
| ZCT300 | No finish | No finish | 0.00 |
| ZCT95 | No finish | No finish | 233.30 |

ZCT61 needed continued planning while driving. On ZCT47 the earlier build
spent 87.80 seconds stopped in one stretch. The faster completion on this
course largely reflects that change. Two other races became slower. Both
drivers crashed on ZCT300 and ran out of time on ZCT95. The usable ghosts
on those layouts illustrate the difference between offline search and live play.

## Original ten-second comparisons

These tables describe the initial Corner pace build, before adaptive search
and the connected stunt changes. The baseline was revision `04775326`.
Each run started cold with a manual PMIN at 20 Hz, default physics and
OWOOT disabled. The benchmark writes only the track to disk for each driver. All times are seconds including penalties.
Wall-clock budgets can give different results across runs.

### Offline generation

The final comparison used six layouts reserved from calibration, indices
6 through 11 in digest order. Each search used one worker and seed 1.
Both `genghost --verify` and `repldump` confirmed each saved finish.

The last column shows a separate pass of standard fine-tuning with
20 additional seconds on each Corner pace result. Every replay in the
table finished without penalties.

| Track | Original route optimizer | Corner pace | After fine-tuning |
| --- | ---: | ---: | ---: |
| KOMAROM | 93.10 | 69.85 | 67.90 |
| ZCT61 | 120.00 | 120.00 | 116.00 |
| R4K6 | 89.30 | 88.00 | 87.60 |
| R4K12 | 138.15 | 124.20 | 123.30 |
| ZCT257 | 129.85 | 122.60 | 122.10 |
| ZCT103 | 189.90 | 173.95 | 173.75 |
| **Total** | **760.30** | **698.60** | **690.65** |

A separate retest on R4K44, used during development, took 49.25 seconds
with Corner pace and 48.05 with the original optimizer. The extra trials use part
of the same time budget and can leave less time for discovering new routes.

### Live opponent

The race harness gave each build ten seconds for synchronous preparation
with an empty cache, then allowed live planning with a stationary player.
It verified the recorded opponent controls frame by frame. On the same
six tracks used for offline generation, both drivers finished four races.

| Track | Original UNIT | Revised UNIT |
| --- | ---: | ---: |
| KOMAROM | No finish | No finish |
| ZCT61 | No finish | No finish |
| R4K6 | 84.25 | 82.10 |
| R4K12 | 124.35 | 122.40 |
| ZCT257 | 138.80 | 138.80 |
| ZCT103 | 142.85 | 142.85 |

The first six reserved layouts, indices 0 through 5, were used to
investigate the live driver and retest it after changes. Treat the
following as development results.

| Track | Original UNIT | Revised UNIT |
| --- | ---: | ---: |
| R4K4 | 110.95 | 110.60 |
| ZCT258 | 67.05 | 66.65 |
| R4K44 | 106.30 | 106.25 |
| ZCT213 | 115.80 | 114.80 |
| ZCT47 | No finish | 247.75 |
| ZIRC | 83.90 | 83.40 |

R4K44 required live planning and the difference was one frame. On ZCT47
the landing fix let UNIT clear the first stunt sequence, but its longest
stop still lasted about 91 seconds. A repeat with the final build produced
the same revised UNIT times on the other five tracks and 242.35 seconds
on ZCT47. A separate repeat on R4K6 reproduced both UNIT times. The ghost
comparison on R4K6 varied to 88.45 and 87.75 seconds respectively.

The race limit was 12,000 frames, or 600 seconds. A faster ghost on a
track does not imply a clean race against UNIT. Neither study establishes
a general win rate for future tracks, other cars or races with an active
player.

## Reproduce the measurements

Build `genghost`, `repldump` and `test-unit-race` in two separate build
directories. Use the same game resources and Release configuration for
both builds. Run the scripts from the repository root with a fresh results
directory for each comparison.

```sh
python3 tools/scripts/train-corner-pace.py --binary out/base/genghost --repldump out/base/repldump --data-dir stunts
python3 tools/scripts/benchmark-corner-pace.py --baseline out/new --candidate out/new --data-dir stunts --mode ghost --offset 24 --count 48 --evaluations 1200 --repldump --output out/route-comparison
python3 tools/scripts/benchmark-corner-pace.py --baseline out/base --candidate out/new --data-dir stunts --mode ghost --strategy pace --offset 6 --count 6 --seconds 10 --repldump --output out/ghost-comparison
python3 tools/scripts/benchmark-corner-pace.py --baseline out/base --candidate out/new --data-dir stunts --mode unit --offset 6 --count 6 --seconds 10 --output out/unit-comparison
```

The calibration script prints its percentiles for comparison with
`src/restunts/c/corner_pace.h`. The benchmark saves commands, logs, ghosts
and a paired `summary.json` with separate counts for ties and double failures.
For the State check, compare a build from before the integration and a
current build with `--mode ghost --baseline-strategy state --strategy state
--offset 24 --count 8 --evaluations 5000 --repldump`.
Use `--mode both` to compare both drivers on the same layouts. For the follow-up
comparison between two builds that support Corner pace, use
`--baseline-strategy pace --strategy pace --offset 18 --count 6 --frames 6000`. Change
`--frames` to set the UNIT race limit. The benchmark also reports whether
preparation produced a complete lap and the longest stop. For a fresh
evaluation, select a range starting at index 72 or later and leave the
parameters fixed until the results are recorded.
