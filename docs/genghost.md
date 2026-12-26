# Offline ghost generation

`genghost` searches for driving inputs and writes a replay that Restunts can
load for playback or use as a ghost. Legacy tracks produce `.rpl`; extended
Chocolate Stunts tracks produce `.csrpl` with their complete embedded `.cstrk`. It is an SDL3 tool built
alongside `repldump` and `pixldump`: `genghost` on Linux and `genghost.exe`
on Windows. A native desktop window, `genghost-gui` (`genghost-gui.exe` on Windows), and an
[Android app](genghost-android.md) provide track and car controls for the same
headless generator. The search runs locally without network access,
language models, or an external AI service. Original game resources and the
selected car's resources must be available in the game data directory.

## Desktop window

Run `bin/genghost-gui`, or open **Stunts Ghost Generator** from the application
menu where installed. macOS packages also include `Genghost.app`; keep it beside
the package's `bin`, `lib`, and `share` folders. The window uses the same wxWidgets
build and native controls as the [Restunts startup window](launcher.md), on
Windows, Linux, macOS, FreeBSD, OpenBSD, NetBSD, and Haiku.

Choose your original Stunts 1.1 game folder, then a track or replay and a car.
**Refresh** updates the track and installed car lists. **Browse** can also choose
an input outside the game folder. Choose **Generate replay**, **Fine-tune replay**,
or **Fine-tune gears only**. Both fine-tuning modes read the car from the replay.
The original replay is preserved; choose a separate output filename.

Set the search budget in seconds (1800 initially; 0 searches until stopped),
CPU cores (1 initially; 0 selects all available cores), search method, and driving
rules. **Route search** is the default. Both methods automatically try corner
speeds learned from verified laps when generating from a new track. Older
Route search and Corner pace preferences both select Route search.
The default output uses the generator's DOS-compatible filename in the game
folder. An explicit output path can save elsewhere. Existing replay or
report files require confirmation before replacement.

**Generate ghost** starts the sibling `genghost` executable in a separate process.
The window stays responsive and displays elapsed time and the search log. The
generator saves each improved completed replay and its `.rpl.json` or
`.csrpl.json` driving-rule report. **Stop and keep best replay** requests a graceful stop, including for
parallel searches. Closing the window during a search requests the same stop
and waits for the generator to finish. **Export replay** and **Export report**
copy the completed result to another location.

Settings are saved on Start in `genghost.ini`, beside the startup window's
`launcher.ini`, without changing the game's startup settings. On first use, the
window uses the startup window's saved game folder when available. Use the same
driving rules when playing the output replay.

```sh
bin/genghost-gui --data-dir /path/to/Stunts
bin/genghost-gui --generator /path/to/genghost --data-dir /path/to/Stunts
```

For an AppImage built with this GUI, put `--genghost` first to open the window
with its bundled desktop libraries:

```sh
bin/restunts.AppImage --genghost
bin/restunts.AppImage --genghost --data-dir "/path/to/Stunts"
```

Arguments after `--genghost` go to the GUI. The AppImage stays mounted until the
window closes and its generator finishes. Without FUSE, extract the image with
`--appimage-extract`, then run `./squashfs-root/AppRun --genghost`. This selector
requires a newly built image; existing released AppImages are unchanged.

Keep the GUI and generator from the same build together. Building with
`RESTUNTS_BUILD_LAUNCHER=OFF` omits both desktop windows and retains the
command-line tools. The GUI has been built and exercised on Linux; native GUI
runtime checks on the other supported platforms remain outstanding.

## Usage

```sh
genghost --data-dir /path/to/game TRACK.TRK COUN --output ghost.rpl
genghost --data-dir /path/to/game TRACK.CSTRK COUN --output ghost.csrpl
genghost --data-dir /path/to/game BARREL.CSTRK P962 --owoot --pg:off --output roll.csrpl
genghost --data-dir /path/to/game winner.CSRPL --fine-tune --cores 4 --output better.csrpl
genghost --data-dir /path/to/game DEFAULT.TRK PMIN --cores 4 --output parallel.rpl
genghost --data-dir /path/to/game DEFAULT.TRK PMIN --cores 0 --output allcores.rpl
genghost --data-dir /path/to/game TRACK.TRK PMIN --strategy route --seconds 1800 --cores 4 --output FAST.rpl
genghost --data-dir /path/to/game DEFAULT.TRK PMIN --strategy state --cores 4 --output state.rpl
genghost --data-dir /path/to/game race.RPL DIA3 --seconds 1800 --output ghost.rpl
genghost --data-dir /path/to/game winner.RPL --fine-tune --cores 0 --output WINNERFT.rpl
genghost --data-dir /path/to/game winner.RPL --fine-tune-gears-only --output GEARSFT.rpl
genghost --data-dir /path/to/game TRACK.TRK COUN --owoot --pg:off --lc:off --lcb:off --dws:off --output clean.rpl
```

On Windows, use the same arguments with `genghost.exe`; quote paths containing
spaces. `--data-dir` can appear anywhere. Relative input paths are searched in
the original working directory, then the data directory. Relative output
paths always refer to the original working directory.

The default output uses a DOS 8.3 filename so the game's replay picker can
list it: `DEFAULT.TRK COUN` produces `DEF-COUN.rpl`. The prefix takes the first
three track-name characters (or fewer for a shorter name), uppercases letters,
and replaces non-alphanumeric characters with `_`. With `--output`, use a
basename of at most eight characters followed by `.rpl` for legacy in-game
selection. Extended tracks use the same prefix followed by `.csrpl`, and an
explicit output must use the replay extension matching its track format.

The positional arguments are a track source and a four-character car code.
The source may be `.trk`, `.rpl`, `.cstrk`, or `.csrpl`. Replay inputs contain
an embedded track. Signatures and codec validation select the extended format;
renaming a file does not bypass validation.
The car code selects the installed car resources, for example `COUN` or `DIA3`.
An input replay can therefore supply a track even when it was driven with a
different car.
With either fine-tuning option, omit the car code: the replay supplies it.
A supplied car argument is ignored with a warning, including a different car.
All generated replays use manual transmission; there is no transmission option.

| Option | Purpose |
| --- | --- |
| `--data-dir DIR` | Game resource directory; defaults to the working directory. |
| `--output FILE` | Destination replay; defaults to `TRK-CAR.rpl` or `TRK-CAR.csrpl` using the shortened track prefix above. |
| `--seconds N` | Search budget in whole seconds; defaults to 1800 (30 minutes). `0` disables the timer. |
| `--strategy MODE` | `route` (default), `state` (cooperative planner) or `legacy` (original route optimizer). `pace` is an alias for `route`. |
| `--fine-tune` | Refine a compatible completed input replay, keeping its validated score as the baseline. |
| `--fine-tune-gears-only` | Refine only upshift and downshift timing in a completed replay, preserving all other controls. Mutually exclusive with `--fine-tune`. |
| `--seed N` | Pseudorandom search seed; defaults to `1`. |
| `--cores N` | Number of parallel search workers, from `1` to `256`: `1` by default, `0` for automatic CPU selection. |
| `--stop-file FILE` | Stop gracefully when this control file is a nonempty regular file. An empty file leaves the search running. Paths resolve from the original working directory; the generator leaves the caller's file intact. |
| `--evaluations N` | Positive candidate budget; disables the default timer unless `--seconds` is also specified. |
| `--pg:on`, `--pg:off` | Enable or disable the original power gear arithmetic bug. |
| `--lc:on`, `--lc:off` | Enable or disable the original collision behavior. |
| `--lcb:on`, `--lcb:off` | Enable or disable the original left corner bias. |
| `--dws:on`, `--dws:off` | Enable original Dual-Way Switching or fix penalties for switching between branches. |
| `--owoot[:on\|off]` | Enforce or disable the game's One Wheel On/Over Track rules. |
| `--cfg:on`, `--cfg:off` | Chicane Fast-Grass: keep road behavior on green chicane areas, or use ordinary grass grip and drag when off; defaults on. |
| `--amigagrass[:on\|off]` | Use or disable original Amiga grass grip for stock cars; defaults off. |
| `--verify` | Re-simulate a compatible input replay and print its score, without searching or writing a ghost. |

Physics defaults match Restunts: `--pg:on --lc:on --lcb:on --dws:on --cfg:on`, with OWOOT and
Amiga Grass off. `--amigagrass` applies during generation, worker searches, and
verification; the JSON report records it as `physics.amiga_grass`. Use the same
flag when playing or verifying the generated replay.
Physics option spelling is case-insensitive, and the last value for an on/off
option wins. Chicane Fast-Grass also reaches every worker and verification run,
and is recorded as `physics.chicane_fast_grass` in the JSON report.
OWOOT is independent of the other driving switches: enabling it does
not implicitly disable power gear or change collision arithmetic.

A fixed seed, core count, and evaluation budget make the search repeatable with
the same resources and physics. Adding `--seconds` also imposes a time limit,
which can stop at different candidates on different computers. Ctrl+C stops
the search while keeping the best fully validated completed replay found so
far; improvements are saved during the run.

For an independent check of a generated replay:

```sh
genghost --data-dir /path/to/game ghost.rpl COUN --verify
```

`--verify` uses the car and transmission recorded in the replay when the car
argument is omitted. It accepts 10 or 20 Hz recordings; legacy verification
requires a solo replay, while CSRPL verification also restores opponent metadata.
Supply the required physics options for legacy replays. CSRPL rules are inherited
unless explicitly overridden.
The command prints finish and penalty counts in frames and returns a nonzero exit status
if the replay does not finish.

## Extended tracks and stunts

CSTRK generation uses the game's admitted 1–90 by 1–90 route graph and collision
geometry, including independent overpass surfaces, extra rotations, straight
slopes, sparse footprints, the v7 Tunnel with slalom, v8 Barrel roll ramp,
and v9 pine tree groups.
Waypoints retain full world coordinates beyond the legacy signed-word boundary.
Search snapshots include wide frame/finish/penalty clocks and collision context;
parallel workers load the same complete source and driving rules.

Raw tracks start at 20 Hz. CSRPL sources retain their recorded 10 or 20 Hz rate,
car paint, version and driving-rule metadata. Explicit rule options override the
recording and the output stores the rules actually used. The desktop and Android
interfaces load recorded rules when a CSRPL is selected. The search supports up
to 120,000 inputs on extended tracks (100 minutes at 20 Hz or 200 at 10 Hz);
legacy searches retain their 12,000-input limit.

Barrel ramps use sampled road geometry through the lip. Initial pilots use a
centered approach near 100 mph and neutral steering during banking and flight.
For unfinished OWOOT runs, the default optimizer also tries bounded approach
lines, steering and countersteering, and pedal inputs during contact and flight.
Airborne braking can reduce wheel RPM before touchdown without changing the
selected physics. Native simulation must confirm the roll and sustained landing
before the search retains that prefix and adapts the next corner. The receiving
road is a flight target, not fictitious road support across the gap. Slalom/tunnel
combinations retain roof clearance instead of proposing jumps over their poles.
Only native simulation decides whether a proposal finishes; selected OWOOT rules
also require a completed airborne roll and a road landing that survives the
normal physics. OWOOT adds no separate upright-attitude requirement to that
landing. A completed roll remains valid through further airborne rotation.

A physically valid route does not guarantee a particular car can complete it.
The gap, grade, grip, collision settings and search budget affect the result.
Replay v12 retains fractional positions through fixed-collision solid checks
and exact mesh-road contact. Barrel regressions cover both `--lc:on` and
`--lc:off`. Existing v11 recordings retain their original collision decisions
when verified or fine-tuned; fresh generation uses the current replay revision with v12 precise contacts.
The extended regression checks fresh ghosts on wide tracks, a large track file,
sloped combined stunts and all barrel-ramp orientations, then independently
replays the saved CSRPL. It also checks 70,001-frame restore, fine-tuning and
parallel workers across the legacy frame boundary.

## Fine-tuning a completed replay

Use `--fine-tune` when you want to improve an existing lap with the same car:

```sh
genghost --data-dir /path/to/game winner.RPL --fine-tune --cores 0 --seconds 1800 --output WINNERFT.rpl
genghost --data-dir /path/to/game winner.RPL --fine-tune --strategy state --cores 4 --output STATEFT.rpl
genghost --data-dir /path/to/game winner.RPL --fine-tune-gears-only --cores 4 --output GEARSFT.rpl
```

Both modes require a complete solo replay and automatically use its recorded
car. Legacy `.rpl` fine-tuning requires 20 Hz; `.csrpl` supports 10 or 20 Hz.
A supplied car argument is ignored with a warning. Track-only `.trk` and `.cstrk`
inputs are rejected. The two fine-tuning options cannot be combined, and neither
can be combined with `--verify`.

Fine-tuning always uses manual transmission. An automatic source is first
replayed with its original transmission, then converted to manual inputs that
reproduce its native upshifts and downshifts. The converted lap must retain the
same finish time and penalties before searching starts. The tool replays the
entire source under your selected physics flags and OWOOT setting.
A source that does not finish under those settings is rejected.
Physics flags are not stored in RPL: supply the source lap's required settings.
CSRPL supplies its stored rules unless an option explicitly overrides them.

Fine-tuning spends the budget on variations of the validated lap. Route search
and its legacy version change intervals of driving inputs. State search also refines
short sections and tries to rejoin the lap's demonstrated continuation. Neither
starts an unrelated route search in this mode. Both honor `--cores`, the search
budget, penalties, and the selected restrictions. A full native replay check
must confirm each improvement before it is saved.

Both strategies reserve input refinement attempts for gear timing, moving
existing upshift and downshift pulses earlier and later by 1, 2, 4, 8, 16,
or 32 frames (0.05 to 1.6 seconds). These attempts preserve the shift duration,
pedals, steering, and later input timestamps, and cannot cross another shift.
Manual sources receive the same gear optimization as converted automatic laps.

`--fine-tune-gears-only` spends every refinement attempt on shift timing.
It preserves the complete input length, throttle, braking, steering, and their
timestamps, including the postfinish inputs. It does not refine driving lines
or sections. Both search strategies and parallel workers support this mode.

The source score is retained if no better completed lap is found; a limited
budget does not guarantee an improvement. The comparison uses total time,
including penalties. The JSON report records `fine_tune` (true for either mode),
`fine_tune_gears_only`,
`baseline_total_frames`, `baseline_total_seconds`, `improved`, `saved_frames`,
and `saved_seconds`. The saved counts are zero when the score is unchanged;
comparison fields are null when neither fine-tuning option is present.
Improvements to a human replay should be described as human-seeded refinements, rather than independently
discovered laps or proof of a new competition record.

By default, the output name uses the first five sanitized source-filename
characters plus `-FT.rpl`, fitting the game's eight-character basename limit.
For example, `winner.RPL` produces `WINNE-FT.rpl`. The embedded track name is
preserved. The input replay is protected: an output path or report sidecar that
would overwrite it, including a filesystem alias, is rejected. Choose a different
`--output` path in that case. Use an explicit output name to preserve an earlier
fine-tuned result when repeating a run.

Without either fine-tuning option, a compatible manual replay continues to
provide a starting candidate for the broader route or state search described
below. An automatic replay supplies its embedded track for that search.

## Parallel search

Use `--cores 4` to run four search workers, or `--cores 0` to select the available
CPU count automatically. The default is one worker, preserving the previous
single-core search. The Android app exposes the same setting as **CPU cores**.
Automatic selection respects process CPU affinity and common Linux container
quotas, up to the 256-worker limit. A candidate budget smaller than the requested
worker count reduces the number started. An explicit count can exceed the
available CPU count, but does not create additional physical processing capacity.

In Route search, including `--strategy legacy`, each worker runs the optimizer
in its own process with independent simulator state and a distinct, reproducible
random seed. The original game physics uses global state, so each worker
needs its own process. Workers explore and refine
their own populations concurrently. A coordinator checks their completed laps
with fresh native playback and saves the best overall score, including penalties,
as the search continues. All workers use the selected car, manual transmission, physics
flags, and compatible input replay. Their populations remain independent; this
is a parallel search across several seeds, rather than a thread-safe rewrite of
the game engine.

`--seconds` sets the overall wall-clock search budget. `--evaluations` sets the
combined candidate budget, divided across the workers; it is not multiplied by
the core count. Changing the core count changes the search trajectories and can
change the resulting replay. More workers provide more simultaneous exploration,
but a fixed candidate budget gives each worker less refinement time. Neither a
faster lap nor a linear speedup is guaranteed.

Ctrl+C and Android's Stop control stop all workers while retaining the best
completed replay already validated. The JSON report records the requested and
used worker counts, per-worker results, and the seed of the winning worker.
`--verify` remains a single replay simulation and does not launch search workers.

The report's evaluation counters sum worker activity; simulated ticks exclude
the coordinator's independent validation passes. Route coverage counts are the
maximum reported by an individual worker, identified by
`route_coverage: "maximum_from_one_worker"`; they are not a union of route visits.
Worker status `0` means a completed replay was found, `2` means none was found,
`1` indicates an error, and `3` means the worker is still running in a progress
report. A worker error stops the pool and returns a failing command status while
retaining any already validated output. Normal exit cleans up private worker
files. Forcibly killing the coordinator stops its workers, but can leave its
temporary `.work-...` directory behind.
See the [parallel validation report](genghost-parallel.md) for measured throughput,
replay comparisons, and lifecycle checks.

## Corner pace

Corner pace runs automatically during ghost generation. Supply a track and car.
The three speed factors are built into the executable. No replay archive,
training step or prior run on this layout is needed.

**Route search** starts testing corner speeds after a worker finishes a lap.
It spends one in eight evaluations on sections of its fastest verified lap,
starting near the finish. Each trial keeps the controls up to the approach
and simulates the remaining drive. After testing three speeds in each of 16
sections, it also varies the line and steering lookahead. If a section trial
improved the verified time within the last 48 trials, the worker then spends
half its evaluations on section trials. Finding a faster route or going 48
section trials without a gain restores the one-in-eight schedule. The route
optimizer keeps its own checkpoints and random sequence to explore other
branches throughout.

**State search** uses the same corner targets when trying different ways
to finish a section of a verified lap. It varies the speed for alternate
exits over the next four route segments. The highest-ranked exit keeps its
usual controller. Both controllers that follow the recorded lap remain
available for every exit. These trials use existing continuation slots.
Routes with a barrel roll launch profile keep that profile.

Both methods compare complete laps including penalties. The report counts
corner trials in `pace_evaluations` and their verified improvements in
`pace_improvements`. Each trial uses one evaluation from the search budget.
OWOOT, a successfully verified manual seed and both fine-tuning modes skip
these trials. To keep improving a generated file, use `--fine-tune` and save
to a new name.

Use `--strategy legacy` for the original Route search without these trials.
Scripts passing `--strategy pace` run Route search and still see `pace` in
the report. See [calibration and benchmarks](corner-pace.md) for results,
limits and instructions for comparing builds.

## State planner

Choose **State search (preview)** in the desktop or Android app or use
`--strategy state`. Both search methods use the same native physics,
resources, replay format, penalties and restrictions. A matching input
replay can supply a verified starting lap.

The state planner keeps a bounded frontier of alternative driving states. It
preserves differences in position, heading, speed, gear, airborne state, power
gear opportunity, native route confirmations, and penalties. These buckets are
heuristic pruning: two similar states are not assumed to be interchangeable.
Exact duplicate removal requires identical replay prefixes and route geometry.
Every saved finish is replayed from the start before publication.

Parameterized maneuvers cover acceleration, braking, tile touches, stunt
traversals and bypasses, launches, power gear setup, and landing recovery.
Each stunt maneuver has an approach, an action, and a useful exit or landing.
The existing two-physics stunt catalog supplies collision-dependent geometry.
Normal traversal remains an alternative. Macro parameters and short input
intervals are refined using whole-lap native scores, including penalties. Short
macros can stop at takeoff, landing, or a newly available power gear opportunity
so the next decision can preserve that state. Useful gear/contact categories
receive reserved representatives within the bounded beam.

A separate section frontier refines approach and exit states from the best
completed lap, then retimes its demonstrated continuation to the changed pose.
Fresh controllers remain fallback continuations. Before a first finish, safe
prefixes from failed driving policies also supply recovery sections; the native
simulator reconstructs them from inputs. Periodic new driving profiles continue
to explore instead of repeatedly restarting only at the grid.

**Chicane fast grass is built in.** Both chicane models assign paved grip to
visually grassy areas inside their selected native object footprint. The new
planner proposes diagonal and near-straight crossings without an ordinary-grass
speed limit. It still simulates the actual wheel contacts; ordinary grass beyond
the footprint keeps its normal physics. OWOOT uses its separate geometric road
coverage rule and disables these crossings. Collision fixes alone do not remove
fast grass.

Power gear proposals use native torque, gearing, drag, gravity, rear-wheel
contact, and the signed/unsigned acceleration arithmetic. They can preserve a
useful fourth-gear uphill setup rather than always shifting straight to top gear.
A positive readiness prediction is an opportunity to test, not a persistent
power gear flag or proof of a successful lap. `--pg:off` disables these proposals
and their ranking reward.

For this strategy, `--cores` selects persistent workers sharing one coordinator's
frontier and task schedule. Each worker reconstructs replay prefixes and keeps
complete simulator checkpoints locally; native pointers never cross process
boundaries. Requests are batched to reduce process handshakes. Results are consumed in deterministic task order. With fixed
resources, physics, seed, and evaluation budget, changing worker count preserves
the task sequence and resulting replay. Cache work and wall-clock throughput can
still differ. A time budget may stop at different batches on different machines.

The JSON report records `strategy`, `state_task_hash`, frontier size, duplicate
prefixes, macro/input counts, section/recovery work, guided continuations, transition stops,
fast-grass proposals, and power gear opportunities.
`state_pg_opportunities` is explicitly a readiness count, not detected boosts.
For cooperative runs, `winner_worker` is null because the coordinator combines
work from all workers; dynamic worker budgets and individual winning laps are
also null. Worker tick counts cover completed batches and exclude parent
validation; total simulated ticks include validation. Route coverage is the
shared frontier's union. A candidate budget counts valid evaluated proposals;
unavailable maneuver slots still appear in the deterministic task hash.

See [state planner validation](genghost-state-planner.md) for human evidence,
benchmarks, and the default-strategy decision. The planner is a bounded heuristic
and does not promise every route combination, every exploit, or human-best times.

## Search and scoring

The evaluator runs the game's player physics without rendering. It measures
completed laps using the game's finish time, including its actual penalty
calculation. Shortcuts can therefore be useful even if they earn a penalty,
provided their final score is better. Grass, slopes, collisions, gearing, and
the selected restrictions all act through the same simulation used for replay
playback.

The route planner enumerates simple directed start-to-finish paths through the
track's branch connections. On extended tracks, a candidate route must include
every blue checkpoint or every red checkpoint; a color absent from the track
does not provide an empty alternative. Each complete color has its own search
case, including when one physical path contains both colors. A case protects
only its chosen color, so completing either set permits the remaining shortcuts.
Blue / red checkpoints belong to both color sets and are mandatory in every
color case. Passing a shared gate once satisfies that gate for both colors;
it also makes both color alternatives present when no single-color gate of
one color exists. Tracks without checkpoints retain the usual finish rule.
The controller guides the car through mandatory checkpoint openings even when
grass shortcuts or branch switching are enabled, and simulation snapshots
preserve which gates the car has actually passed. The search explores alternatives and refines
driving parameters for 64 route segments, then refines recorded steering,
pedal, and shift inputs. Segment genes control speed, cornering, racing line,
shifts, shortcut attempts, power gear entry, and whether to brake during a
slide. Local refinements replay the affected continuation from cached
simulation checkpoints. Failed runs
also supply useful prefixes: the search changes the driver near the failing
sector and regenerates the suffix. A faster sector is useful only when the
resulting lap completes with a better total score. Branch combinations share
the budget; large graphs and short budgets can prevent exhaustive refinement.

Unrestricted track-only searches also explore tile-area shortcuts. Ordinary route
recognition uses the car center within the tile footprint, so the planner can
cut across grass and barely enter a corner without following the painted road.
It proposes skipping up to two intervening flat road pieces, with branch and
finish exceptions decided by the real penalty tracker. A local shortest crossing
of an inset tile rectangle supplies a steering target; the inset grows with speed
so the 20 Hz simulation can register contact. Braking follows the proposed line's
curvature, while elevated pieces, stunts, and the finish retain their guidance.
OWOOT keeps the road-constrained controller. The objective is still total time:
a longer line that reaches power gear can beat the shortest physical route.

Without OWOOT, initial driving profiles cut the horizontal corkscrew to the
right of its red central wall. The approach starts near the road center and
moves sideways gradually, using the car's width to propose clearance. This
short line is tried from the first candidates, so later sectors can be refined
without first discarding the cut. If six initial cut profiles fail to finish,
the search starts an independent ordinary-traversal lineage so that failed cut
parents cannot crowd it out. Both paths remain available for later refinement
and are scored using complete native playback and penalties. Collision
fixes do not disable this geometric bypass. OWOOT retains full corkscrew traversal.

The built-in [stunt catalog](genghost-stunt-catalog.md) covers both chicanes,
highway pieces, ramps, elevated and banked pieces, loops, tunnels, pipes,
half-pipes, both vertical corkscrews, slalom stones, and the horizontal corkscrew.
Every model has a preferred recipe for each collision setting plus another line
to refine. The search funds local probes after its ordinary initial profiles,
including before a first finish. Probes preserve the known input prefix and
change one stunt's approach and traversal; unreachable sectors can be retried
when the ordinary parent advances. Normal traversal remains available.

Recipes include straight chords, ground or outside bypasses, median riding,
low edges, wall crossings where the original collision behavior permits them,
and launches toward later tiles. Fixed-collision paths respect solid clearance
and height. Clear geometric cuts can work with either collision setting; a
special collision exploit is not assumed for every stunt. OWOOT disables off-road
proposals but permits a physically clear slalom center passage. Native full replay
completion and penalties decide which line wins.
Airborne targets prepare landing; they do not introduce midair steering or
change the physics.

Slalom proposals include precise straight center guidance under either collision
setting, with an outside fallback when the car cannot fit. The center controller
aligns before the stones and removes the ordinary slalom speed cap only for that
selected line; subsequent corners still constrain braking. The state planner also
keeps an actual airborne approach through the obstacle instead of forcing a
last-moment weave. It never treats stones as a launch ramp. See the
[slalom correction and native checks](genghost-state-planner.md#slalom-correction).

Dual-way switching is also part of the default search. A separate population
tries touching a unique tile on one branch, crossing to the other branch before
their merge, and confirming progress there. Shared split/merge tiles do not
count as the required unique touch. Short and nearby crossings seed the search,
alongside early-departure/late-arrival pairs drawn from each branch’s private
tiles. This gives long grass crossings a starting candidate even when the
nearest crossing saves little distance. Mutations can select every eligible
departure/arrival pair and combine switches
in separate branch sections. The simulator supplies the actual penalties.
These proposals start after the first validated lap and are disabled for OWOOT.

Input refinement targets control transitions: brake release, turn-in, steering
corrections, and shifts. It moves individual transitions or entire short pulses
by a few frames while preserving the other controls. Some candidates realign
the remaining controls to the parent lap's measured position, orientation, and
speed, with optional small steering corrections. This allows an improved sector
to rejoin the demonstrated line despite arriving earlier. Airborne and heavily
banked sections retain their demonstrated steering. Every such continuation
still consists of ordinary keyboard inputs and must pass full replay validation.

Road, tile, and dual-way policies retain separate populations and replay parents. They
share one search budget and saved best result. Initially two road rounds
alternate with one tile round. The dual-way population joins after a validated
finish when the track has compatible branches. After the active populations
receive their initial policies, three of four complete route rounds favor the
family with the faster completed lap; the fourth rotates through the others. Completed
routes also receive short input-refinement batches.
Independent random streams preserve the road search's sequence. A compatible
verified replay and OWOOT use the original single search schedule.

The search spends more attempts refining a verified human demonstration. A lap
found from track geometry receives more fresh driving-policy exploration, so
finding an initially slow finish does not stop the search for a better line.
Successful parents supply cached checkpoints and control boundaries; no replay
archive is required at runtime.

An input replay is also a possible starting candidate when its car and manual
transmission match. Inputs are re-simulated as a solo run at their recorded rate
under the selected restrictions. A previously successful replay may fail with
different physics or without its original opponent. Other replay inputs still
supply an embedded track, while fine-tuning can convert automatic shifts before
refining a validated solo lap.

Power gear is considered only for cars whose parameters support it and when
`--pg:on` is active. The driver accelerates normally on the approach and tries early
upshifts when the rear wheels become unloaded. It also considers an earlier
upshift while climbing with the rear wheels still touching: the car’s gear-knob
travel predicts clutch time and coasting loss, then its torque curve, top-gear
ratio, drag, gravity, and native mass division predict whether the shift can
trigger positive power-gear acceleration. This uses car and physics parameters,
not track names or recorded frame numbers. It avoids premature airborne
downshifts in useful power gear cars. Suitable slopes can make reaching power
gear valuable, but the completed lap score determines whether that approach wins.
Power gear is not available to every car: the repository's `DIA3` has a mass of
32, which avoids the bug, while the stock `COUN` suffers from anti-power gear.
`--pg:off` fixes that shared arithmetic defect, removing both effects.

The result is a heuristic search, not a proof of the globally fastest lap.
More time can improve a result, but does not guarantee a finish on every track
or discovery of every collision exploit. The program validates a completed
replay from the beginning before reporting success. If no valid completed lap
is found, it exits unsuccessfully and does not present an unfinished run as a
completed ghost. Legacy searches are limited to 12,000 inputs; extended searches
use up to 120,000 at the source's 10 or 20 Hz rate. The normal one-second
post-finish tail is shortened when necessary to keep a valid finish within that
limit.

## Playback and reports

Legacy output uses `.rpl`, which does not store the power gear, collision,
left corner bias, dual-way switching, or OWOOT switches. Extended `.csrpl` output
stores its complete track, actual frame rate and driving rules. A companion
`FILE.rpl.json` or `FILE.csrpl.json` report records the selected options and
search result. Launch
Restunts with the same physics switches before playing the replay or selecting it as a
ghost. For example, a replay generated with `--owoot --pg:off --lc:off --lcb:off --dws:off`
must be played with those same options. Changing the car resources can also
change the replay's outcome.

The JSON report also records whether the input replay finished under the
selected rules (`seed_replay_finished`), its verified score (`seed_total_frames`),
and counts of policy, input, and trajectory-guided evaluations. Guided evaluations
are a subset of input evaluations. `guided_improvements` counts independently
validated improvements to the saved best lap from those guided candidates.
`tile_evaluations` counts candidates from the tile-policy search, including input
refinements of its parents; `tile_improvements` counts its verified improvements
to the shared best lap. Both are zero for OWOOT and a verified human seed.
`dualway_pairs` reports the implicit departure/arrival choices across route
alternatives. `dualway_evaluations` counts candidates with a switched route,
including refinements of those parents; `dualway_improvements` counts their
validated improvements. `tactic_evaluations` counts policy or repair candidates
that actually use a stunt target, and `tactic_improvements` counts their validated
improvements. These counters identify search proposals, not proof of a particular
collision bug in the resulting trajectory.
A replay-assisted result may preserve most of an expert's original driving;
it should not be interpreted as an independently discovered racing line.

## Golden replay benchmark

See the [complete stunt catalog and new winner study](genghost-stunt-catalog.md),
[Ayrton DEFAULT study and corkscrew follow-up](genghost-default-study.md),
[winning replay and stunt study](genghost-stunt-benchmark.md),
[initial 16-track comparison](genghost-benchmark.md), and
[expanded replay analysis](genghost-expanded-benchmark.md) for measured results
and the remaining gap between track-only driving and human replay refinement.

[`benchmark-genghost.py`](../tools/scripts/benchmark-genghost.py) compares track-only
searches and expert-replay refinement separately. It selects the fastest freshly
simulated solo 20 Hz recording for the exact track bytes and car in the provided
archive. This is a corpus reference, not a claim about the current world record.
The total score includes penalties and excludes replay padding. Successful outputs
are replayed again; supplying `--repldump` also checks them with the independent
replay driver.

```sh
python3 tools/scripts/benchmark-genghost.py \
  --binary build/genghost-linux/genghost \
  --repldump build/genghost-linux/repldump --data-dir stunts \
  --seconds 120 --jobs 2 --output build/golden-benchmark --label local
```

Use `analyze-genghost-replays.py` to re-simulate a corpus, reserve disjoint track
hashes, and measure only the fastest verified recording per exact track, across
all cars. `analyze-genghost-stunts.py` adds geometry and stunt telemetry for those
winners. Their JSON manifests can be
passed to the benchmark with `--suite PATH` to select exact track bytes and cars,
even when embedded track names were reused. It copies only missing resources
when `--car-assets` is supplied and preserves installed packed/unpacked variants.

Use repeated `--case ZCT1` arguments to select tracks, `--evaluations 2000` for a
repeatable candidate budget, or `--physics=--pg:off` (and other physics options)
to re-rank humans and search under those restrictions. The script writes raw
reports, commands, logs, generated replays, and independent state dumps beneath
the output directory. It does not change the source archive.

## Driving rules behind the search

The implementation evaluates these effects through the engine, rather than
using the wiki descriptions as a substitute for simulation:

- [Penalty time](https://wiki.stunts.hu/wiki/Penalty_time) explains why touching
  an element's full tile area can count even when the car is off the road.
  The finish and accumulated route history have special cases, so a simple
  distance-to-road cost cannot reproduce penalties.
- [Dual-way switching](https://wiki.stunts.hu/wiki/Dual-way_switching) describes
  shortcuts between branches. The exact approach and re-entry sequence affect
  whether the game adds time.
- [Power gear](https://wiki.stunts.hu/wiki/Power_gear) and the
  [power gear bug](https://wiki.stunts.hu/wiki/Power_gear_bug) distinguish
  flexible PG, rigid PG, unaffected, and anti-PG cars. Flexible PG cars such as
  the Indy and Acura can exploit a loop in top gear early; rigid PG cars such
  as the Ferrari and Corvette need sufficient speed first.
- [Driving tips](https://wiki.stunts.hu/wiki/Driving_tips) discuss manual
  shifting, airborne upshifts, racing lines, and alternative stunt paths.
  [Fast grass](https://wiki.stunts.hu/wiki/Fast_grass) explains the unusually
  permissive surface around chicanes.
- [Bugs](https://wiki.stunts.hu/wiki/Bugs),
  [loops](https://wiki.stunts.hu/wiki/Loop), and
  [slalom blocks](https://wiki.stunts.hu/wiki/Paved_slalom_road) describe
  collision tricks whose success depends on position, speed, and input timing.

With `--owoot`, the game's tire coverage and ordered stunt-route checks reject
shortcuts that violate those rules. See [OWOOT validation](owoot-validation.md)
for the implemented interpretation, including permitted ramp gaps.
