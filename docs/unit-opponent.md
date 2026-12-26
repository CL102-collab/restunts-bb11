# UNIT opponent

UNIT is opponent 7 in SDL3 builds. It supports the selected opponent car and
transmission; PMIN is the development benchmark. Other ports retain six
opponents. The original opponents keep their existing driving policies.

The indexed 80 by 83 portrait is shared by the biography and both race outcomes.
Up and Down page through the full biography. See [artwork](opponents/README.md).

## Planning

Selecting **Let's drive** starts ten seconds of preparation. The black screen
has a centered blue bar, 30 percent of the output width and 100 output pixels
high, which fills according to elapsed time. Window and browser events remain
responsive.

Preparation builds the complete checkpoint-aware route immediately. Every startup
candidate evaluates the full lap, including later braking and maneuver constraints;
its line profile is used consistently from the start. Native builds use available
CPUs within an allocation budget. At the deadline, startup workers stop and at
most one worker remains for live planning. Single-threaded
Web builds perform bounded, resumable work in the event loop. Threaded Web
builds reuse idle rendering slots during preparation and reserve a separate slot
for the live planner when rendering resumes.

Workers use copied geometry, car limits, and UNIT's vehicle snapshot to compare
route lines and speeds. Stale results are discarded or checked against UNIT's
current state. UNIT chooses its route and controls independently of the human
car's position, speed, or predicted path. It does not follow, brake for, or steer
around the human. Normal car-to-car collision physics remains active, so physical
contact can slow, deflect, or crash either car. The game's car physics remains
authoritative; the planner's predictive vehicle model is an approximation.

With OWOOT off on classic tracks, UNIT keeps its grid lane on a straight
departure, including the airborne part of a downhill start. It can delay
turning into a wide bend while its body still fits on the road, or line up
with the first opening of a slalom on its side. A highway immediately after
the grid uses the near lane through the merge. At a level crossing after a
bend, a native preview can use half of the spare road width for the exit.
A straight approach keeps its alignment.

Native previews also run the shared ghost-generator physics snapshot engine in
main-thread chunks of at most 64 simulation ticks, checking a four-millisecond
budget between ticks. They test approaches and landings with the selected car,
reject crashes and new penalties, and restore all live state before returning.
Preview snapshots place the human outside the track so its body cannot affect
route validation; the live race keeps normal collisions between the cars.
Receiving-road checks also verify tire overlap with the actual road geometry,
so surface flags alone cannot validate contact below an elevated road.
On a classic track with OWOOT off, a landing on a single elevated deck
also has to reach the deck's height within the route tolerance. This avoids
mistaking a road underneath an elevated bend for the intended landing.
Classic TRK races also certify connected ramps, hill roads, and tunnels:
their horizontal guides cannot predict a crest launch, a missed elevated corner,
or a tunnel roof strike. These maneuvers have no sustaining-speed floor.
They retain ordinary corner planning and braking; a validated entry speed is a
ceiling. The ordinary approach follows the center of the guide.

With OWOOT off, a failed jump across a gap of more than one tile can prompt
a native trial beside the ramps. This line may cross grass. When a low ramp
faces a descending spiral whose entrance is a full level above its raised
exit, the guide can follow the lower level outside the pillars and converge
on the exit. Both lines still require ordered route crossings. A native
trial must prove a supported landing without a new penalty before its
commands can be used. OWOOT retains the original routes and wheel checks.
Banked corners also receive native checks, with the planner accounting
for the game's roll-based steering assistance. Slaloms retain their ordered
weaving guide while native trials check faster entry speeds against the poles.
Classic sustaining maneuvers try faster native candidates before the original
recipes; CSTRK retains its sustaining-search policy. Placed CSTRK bank entrances,
straights, and corners retain their ordinary steering, speed search, and route
crossing margins. Their approach commands remain speculative until native
physics proves supported receiving-road contact after the bank. The native bank
cross-section remains unspecified, so an approximate guide height cannot certify
support. Custom banks retain their established steering policy.
Clearance checks inside an existing jump approach share that validation, and
connecting road checks do not merge otherwise separate stunt searches.
An airborne crossing of a native, height-unspecified finish uses the same timing
plane as the original opponents; explicitly placed custom-track finishes retain
their height check.

Under normal rules, fresh unverified guidance uses a centered banked-road line and
conservative bank and elevated-corner speed limits, including braking before those
pieces. Live native rechecks on custom tracks use the same limits and alignment
when validating a new approach. Preparation previews can try faster lines, and
verified cached commands retain their physics-validated speeds.
OWOOT keeps its existing strict-road speed and line policy.
Ramp guidance releases on genuine partial road contact so ordinary braking can
resume; grass alone does not release it.
Stunts with overlapping approaches normally share one validation through the
final landing. Entry and exit speeds can differ when a slow technical section
leads into a fast jump. Ramps first try a two-tile acceleration approach, then three
and four tiles if shorter approaches fail native validation. Accepted run-up
lengths are saved with the speed profile and rechecked after an approach
changes. Barrel launches can also test bounded lateral lines and a short
supported braking phase to adjust rotation before takeoff. Difficult barrels can
also reuse the ghost generator's population search for timed steering,
countersteering, and pedal inputs, jointly varying entry speed and lateral
position within the car's limits. These candidates must satisfy the existing
OWOOT roll milestones and receiving-road checks before they are accepted.

With OWOOT off, a native preview can steer through the end of one rotation
toward the next rotation or slalom and follow the incoming line between
adjacent slaloms. It
still has to cross each guide in order. When the car is grounded on a level
exit, the planner can begin braking for a bend on the receiving road. A
launch speed override cannot cancel that braking limit.

On classic tracks, a slalom immediately followed by another protected piece
gets a wider range of entry speeds early in the search. After trying the
highest target or last verified speed, UNIT tries a speed near its approach
speed, using the conservative slalom speed as a lower bound for this second
attempt. It tests the other entry speeds before varying the second target.
Only entries that reached the second piece get those extra trials.

Consecutive clearance checks also try a speed near the approach speed
early, then test lower ceilings before returning to higher ones. When the
second maneuver after a slalom or clearance check is a ramp into a rotation,
UNIT can leave takeoff to the usual ramp guidance and tune the speed needed
for the rotation. Both maneuvers still have to pass the same trial.

A stretch of road after a rotation, a pipe or a group ending in a slalom
can separate two searches. A shared ramp run-up stays together. On a short receiving road
with a conservative speed limit, the four supported ticks can start before
the exit plane if the independent route observer confirms the road under the
car. Acceptance still requires crossing the exit and passing the native tire,
jump and penalty checks. These changes leave OWOOT's search rules in place.

Before the first clean lap, the planner samples both sides of the road
and different apexes early. On classic tracks with OWOOT off, a stunt
trial that stays stopped for a second ends early. Preparation continues
with fresh candidates after a failed preview and retains the best verified
prefix or complete clean lap. This works even with persistent caches off.

A bounded cache retains the controls and expected car states of verified route
segments. Ordinary road controls are retained as soon as their native steps pass,
even if a later maneuver fails or preparation ends. After a failed preview,
fresh guidance takes over before the cached prefix runs out. Stunt controls stay
speculative until their landing is accepted. If preparation ends mid-preview,
unfinished search continues ahead of the car with at most two native chunks per
simulation frame, checking an eight-millisecond budget between chunks. The
planner worker pauses during this continuation; only newly verified segments
are appended to the cache. A changed approach cancels speculative work when the
actual car no longer matches its expected state. A failed native preview also
returns control to live track guidance before its verified prefix runs out.
The human's predicted path does not invalidate cached commands. Physical contact
can change UNIT's state and cause the same exact-state check to reject a cached
command. Replay controls record the resulting steering and pedal decisions.

Live rechecks reserve braking distance ahead of the required run-up. Under
normal rules they first start from the exact moving car state. A verified
ordinary prefix lets UNIT keep driving while native previews validate the
upcoming stunt. If no safe prefix is available, UNIT can stop for one
recheck. OWOOT starts with this stopped approach. After four settled ticks,
the planner predicts a handoff 32 ticks ahead. It pauses the worker, checks
a 30-millisecond frame budget between chunks and runs at most eight chunks
per frame. After an exact handoff, previews continue from the verified
rolling exit while UNIT drives.

If UNIT cannot settle, each 32-tick braking window requires at least half
a car length of progress toward the stunt. If progress runs out, the
forecast fails to start, the trial fails or the handoff is missed, UNIT
discards speculative commands and returns to live guidance. It can try
another recheck at the next maneuver. With OWOOT off, the live planner
also tests steering at a crawl when an ordinary stop would leave UNIT
at or below 10 mph. A failed trial can still lead to a crash in live
driving. Normal collisions and the selected driving rules remain active.

Route selection preserves a complete checkpoint color set. Gate aperture widths
and centered crossings are included in both startup and live planning; corrective
checkpoint targets keep advancing toward the gate. With OWOOT off, UNIT
may widen its line within a proven, flat, unobstructed route-piece footprint
without skipping a route gate. OWOOT disables those corner cuts and applies the
same wheel and jump checks used for the player. Independent native penalty and
checkpoint observers check UNIT's actual motion. Their state is restored with
replay snapshots; any accidental penalty is added to UNIT's finish time.

## Faster corner trials

During the same ten seconds of preparation, UNIT can use the
[corner speeds sampled by Genghost](corner-pace.md). After a clean lap
from the starting grid, UNIT alternates ordinary candidates with trials
at higher corner speeds. It searches back from the finish for a braking
point on ordinary road, replays the verified approach, then steers the
remaining distance in the native simulation. If the selected section has
no eligible braking point, it tries the whole lap. Later trials also vary
the line near the best lane and apex.

Once a complete clean lap is available, both ordinary and faster corner
trials have a limit of twice its frame count in native steps, checked
between work chunks. Only a faster complete clean lap replaces
the best commands. An existing cached lap is revalidated before the next
ordinary candidate. Live recovery, protected maneuvers and OWOOT keep
their existing speed limits. If contact breaks the match to the expected
car state, live guidance resumes with the normal grip estimate.

On a short landing before another stunt, the steering target may already
point at the next maneuver. The physical track observer can still confirm
four consecutive grounded ticks on the receiving road. UNIT must pass its
exit plane before accepting the landing. The next stunt cannot supply
the missing support ticks.

## Learning between races

UNIT saves route-search progress when a prepared race closes or the game shuts
down normally. The next race resumes the candidate sequence instead of starting
over. Separate caches belong to each track geometry, opponent-car physics,
transmission, frame-rate, and driving-rules combination. Road, terrain, obstacle,
car-physics, or OWOOT changes produce a different identity. Track names, horizons,
and notes do not affect the identity. Planner and physics revisions invalidate
incompatible caches. This planner uses learning algorithm version 2.
Earlier files stay on disk and UNIT starts a fresh search for this version.

The cache retains search progress, learned maneuver recipes, and the best clean
native-preview lap. On the next start, saved commands run through fresh native
physics to rebuild expected car states. They cannot control the live car until
that validation finishes. Remaining preparation time tests new candidates;
only a complete, penalty-free, faster native lap replaces the incumbent.
Failed, slower, or unfinished candidates retain the previous validated lap.
Live rechecks cannot replace it with partial controls from a later race state.
An incomplete first preview can still retain accepted maneuver recipes for
validation on a later start.

Preparation remains ten seconds. Repeated starts accumulate search work and can
improve the saved best lap, but every start need not improve it. Physical contact
with the player can change the actual race time. The existing racing-line model
and mandatory stunt alignment still apply; caching does not add the offline
ghost generator's per-section optimization.

Learning files use `.ULC` in the writable game/save directory. Browser and
Android builds use their existing saved-file persistence. Missing, incompatible,
corrupt, or unwritable caches do not prevent racing. Delete the corresponding
`.ULC` files to reset learning. Replays use recorded commands and do not train
or rewrite the cache.

Headless regressions disable persistence by default. The benchmark flag
`--unit-cache-dir /absolute/path/to/existing/directory` opts into an isolated
cache. Its diagnostics report loading, saving, continued search, and the best
native lap. A regression runs separate processes to check warm starts, continued
exploration, best-lap retention, key isolation, and corrupt-cache recovery.

## Replays and testing

UNIT races use CSRPL on both classic and CSTRK tracks. Classic tracks retain
classic physics. Recordings contain opponent number 7, the identifier `UNIT`,
and applied commands for every simulation frame. Playback, seeking, and ghosts
consume recorded commands without rerunning the planner. See
[CSRPL](csrpl-format.md). For older recordings, UNIT can also verify
physical crossings against the original classic guide. Resuming a race
inside a divided highway selects the nearer lane. A rewind discards future
plans even when the next tick repeats the most recent frame.

The native tests include clear-road Glacier laps with normal rules and OWOOT
using both the synchronous fallback and a live planner worker, car and
transmission variants, checkpoint rules, and planning isolation. Full-lap regressions for Branches,
Keukenhof, Ninh Binh, and DEFAULT park the human outside the track. These clear-road
runs require clean finishes, deterministic replays, and no prolonged unexplained
low-speed waits. Separate human-independence tests retain real car collisions.
Bounded native planning holds receive a
fixed tick allowance, renewed only after forward route and physical progress.
Raw stopped time and unexplained stalls are reported separately; repeated holds
cannot conceal a stall. The preserved HELENS, JOES, and SKIDS tracks
also exercise manual PMIN driving with OWOOT off. Their regressions require clean
finishes and deterministic replays; SKIDS additionally compares UNIT's time with
Skid's native lap and requires UNIT to be faster.
Additional SKIDS regressions start the player on the real grid, accelerate for
0.1 seconds, then brake to a stop. Both planner modes must finish cleanly with
verified replays while retaining normal car-to-car collision physics.

Synthetic classic tracks exercise a wide bend off the grid, a disconnected
ramp and a divided highway before a raised spiral. A separate OWOOT test
covers only the opening of a jump without a run-up. It checks that an
unsuccessful forecast releases the brake on time.

The benchmark compares actual PMIN physics and checks recorded states and random
seeds against playback:

```sh
python3 tools/scripts/test-unit-opponent.py out/sdl3-linux-x64/test-unit-race stunts src/restunts/tests/fixtures/unit/glacier.cstrk stunts/DEFAULT.TRK
```

Human-independence regressions compare UNIT's native controls and car states
with distant and in-path humans before physical contact, including prepared
routes and both planner modes. Paired native-grid cases retain UNIT's original
starting pose, park the baseline human outside the track, and let the encounter
human accelerate for three seconds before braking through recorded inputs.
They compare UNIT's decisions until the first physical contact in either run,
or throughout the full window if neither car makes contact. A finish after
contact is not required. All cases verify replay states. Planner tests
compare decisions for absent, invalid, stopped, slow, crossing, airborne, and
overlapping human snapshots on straight, curved, clearance, and stunt routes.
Actual collision effects after contact remain part of the shared physics.

The Ninh Binh bank regression also preserves a recorded McMurtry failure. The
headless harness can inspect it with `--source-replay FILE --replay-only`, or
replay an exact prefix and resume UNIT with `--branch-frame N`. Recorded cars,
transmissions, physics revision, rules, and player inputs remain intact. A branch
can request native preparation; only a frame-zero start may update durable
full-lap learning. Mid-race preparation cannot save a suffix as a learned lap.
The regression checks replay compatibility, receiving-road support before bank
commands are released, and clean complete laps from the recorded approach.

Add `--owoot` for OWOOT, or `--planner-sync` for ten-second single-threaded
preparation and bounded live planning. `--prepare-ms 0` exercises a replay
branch that starts without preparation. `--require-faster` requires both
opponents to finish and UNIT to finish sooner. The runner reports crashes
instead of treating them as completed laps. Prepared runs pace simulation by two
milliseconds per tick so the live worker receives CPU time; `--require-worker`
verifies that its proposals were actually applied to the car. Use that assertion
for scenarios that require live replanning; a completely verified lap can
use its cached commands throughout. The native harness also accepts
`--require-worker-search`, which requires one live worker and at least one
accepted proposal while allowing certified cached controls to remain in use.
The synchronous fallback runs without that pacing. Each run reports simulation cost separately from preparation and
intentional pacing, and checks UNIT's penalties independently against the native
route rules.
