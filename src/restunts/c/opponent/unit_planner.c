#include "unit_planner_internal.h"
#include "unit_shortcut.h"
#include "../corner_pace.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#if !defined(__DJGPP__) && (!defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)) &&       \
	!defined(RESTUNTS_UNIT_SYNC_ONLY)
#define UNIT_PLANNER_THREADS 1
#include <SDL3/SDL_mutex.h>
#include <SDL3/SDL_thread.h>
#include <SDL3/SDL_timer.h>
#if defined(__EMSCRIPTEN__)
#include <emscripten/threading.h>
#endif
#endif

#define UNIT_DEFAULT_PROFILE_LOOKAHEAD 1.0
#define UNIT_WORKER_SEED 0x554E4954U
#define UNIT_WORKER_SEED_STEP 2654435761U
#define UNIT_PROFILE_PAIR_BIT 2U
#define UNIT_PROFILE_HALF_BLOCK 8U
#define UNIT_RECENT_FRAME_LIMIT 2U
#define UNIT_RECENT_POSE_DISTANCE 384.0
#define UNIT_SYNC_WORK_LIMIT 16U
#define UNIT_SYNC_CANDIDATE_STRIDE 5U
#define UNIT_CORNER_TRIAL_SPREAD 0.25
#define UNIT_BROWSER_WORKERS 7U
#define UNIT_SEARCH_SAMPLE_MAXIMUM ((legacy_u64) - 1)

struct UNIT_WORKER {
	struct UNIT_PLANNER *planner;
	struct UNIT_EVALUATION evaluation;
	legacy_u8 warmed, sampled, evaluating;
#ifdef UNIT_PLANNER_THREADS
	SDL_Thread *thread;
#endif
};

enum UNIT_GUIDANCE_POLICY {
	UNIT_GUIDANCE_LIVE,
	UNIT_GUIDANCE_NATIVE_PREVIEW,
	UNIT_GUIDANCE_LIVE_RECHECK
};

struct UNIT_PLANNER {
	struct UNIT_ROUTE_POINT *points;
	struct UNIT_CAR_LIMITS limits;
	struct UNIT_PROFILE route_profile, search_profile;
	struct UNIT_PLANNER_STATS stats;
	struct UNIT_REQUEST request, published_request;
	struct UNIT_ROLLOUT published;
	struct UNIT_WORKER synchronous, *workers;
	legacy_f64 route_score;
	legacy_u64 geometry_generation, next_sample, completed_samples;
	legacy_u32 search_seed;
	legacy_u32 count, worker_count, request_serial, published_serial;
	legacy_u32 completed_request_serial;
	legacy_u32 sync_candidate;
	legacy_s32 requested_workers;
	legacy_u8 owoot, startup, stopping, have_request, allow_threads, guidance_policy;
#ifdef UNIT_PLANNER_THREADS
	SDL_Mutex *mutex;
	SDL_Condition *condition;
#endif
};

/* Planner lifecycle and native preview branches belong to the game thread;
 * workers consume copied geometry but never create or replace a planner. */
static legacy_u64 unit_geometry_generation;

static void planner_clear_reserved_profile(struct UNIT_PROFILE *profile)
{
	profile->clearance_passing = 0;
	profile->overtake_offset = 0.0;
}

static void planner_lock(struct UNIT_PLANNER *planner)
{
#ifdef UNIT_PLANNER_THREADS
	if (planner->mutex) {
		SDL_LockMutex(planner->mutex);
	}
#else
	(void)planner;
#endif
}

static void planner_unlock(struct UNIT_PLANNER *planner)
{
#ifdef UNIT_PLANNER_THREADS
	if (planner->mutex) {
		SDL_UnlockMutex(planner->mutex);
	}
#else
	(void)planner;
#endif
}

static legacy_int finite_limits(const struct UNIT_CAR_LIMITS *limits)
{
	if (!limits || !isfinite(limits->max_speed) || limits->max_speed <= 0.0 ||
		!isfinite(limits->acceleration) || limits->acceleration <= 0.0 ||
		!isfinite(limits->braking) || limits->braking <= 0.0 ||
		!isfinite(limits->lateral_acceleration) || limits->lateral_acceleration <= 0.0 ||
		!isfinite(limits->half_width) || limits->half_width < 0.0 ||
		!isfinite(limits->half_length) || limits->half_length < 0.0 ||
		!isfinite(limits->wheelbase) || limits->wheelbase < 0.0) {
		return 0;
	}
	for (legacy_u32 surface = 0;
		 surface < sizeof(limits->surface_grip) / sizeof(limits->surface_grip[0]); surface++) {
		if (!isfinite(limits->surface_grip[surface]) || limits->surface_grip[surface] < 0.0) {
			return 0;
		}
	}
	return 1;
}

static legacy_int finite_vehicle(const struct UNIT_VEHICLE *vehicle)
{
	return vehicle && isfinite(vehicle->x) && isfinite(vehicle->y) && isfinite(vehicle->z) &&
		   isfinite(vehicle->yaw) && isfinite(vehicle->speed) && vehicle->speed >= 0.0 &&
		   isfinite(vehicle->vx) && isfinite(vehicle->vz) && isfinite(vehicle->half_width) &&
		   isfinite(vehicle->half_length) && vehicle->half_width >= 0.0 &&
		   vehicle->half_length >= 0.0 && isfinite(vehicle->steering) &&
		   isfinite(vehicle->steering_rate) && vehicle->steering_rate >= 0.0 &&
		   isfinite(vehicle->vy);
}

/* Work is deliberately resumable: a browser pump, stop request or startup
 * deadline never has to wait for a complete large track to be evaluated. */
static void startup_step(struct UNIT_WORKER *worker)
{
	struct UNIT_PLANNER *planner = worker->planner;
	if (!worker->evaluating) {
		planner_lock(planner);
		struct UNIT_PROFILE profile = planner->search_profile;
		worker->sampled = worker->warmed;
		if (worker->sampled) {
			if (planner->next_sample == UNIT_SEARCH_SAMPLE_MAXIMUM) {
				planner_unlock(planner);
				return;
			}
			/* One serialized RNG stream survives worker-count and race changes.
			 * A claimed sample is consumed even if its bounded job is canceled. */
			unit_planner_profile(&planner->search_seed, &profile);
			planner->next_sample++;
		}
		unit_planner_evaluation_begin(&worker->evaluation, planner->count, &profile);
		worker->evaluating = 1U;
		planner_unlock(planner);
	}
	if (!unit_planner_evaluation_step(&worker->evaluation, planner->points, &planner->limits,
									  planner->owoot)) {
		return;
	}
	planner_lock(planner);
	if (planner->stats.route_candidates < UNIT_SEARCH_SAMPLE_MAXIMUM) {
		planner->stats.route_candidates++;
	}
	if (worker->sampled) {
		planner->completed_samples++;
	}
	if (worker->evaluation.score < planner->route_score) {
		planner->route_score = worker->evaluation.score;
		planner->search_profile = worker->evaluation.profile;
		planner->route_profile = worker->evaluation.profile;
	}
	/* Every startup proposal evaluates the complete immutable geometry. */
	planner->stats.opening_candidates = planner->stats.route_candidates;
	planner->stats.opening_ready = planner->stats.route_ready = 1U;
	worker->evaluating = 0U;
	worker->warmed = 1U;
	planner_unlock(planner);
}

static void publish_rollout(struct UNIT_PLANNER *planner, const struct UNIT_REQUEST *request,
							legacy_u32 serial, const struct UNIT_ROLLOUT *result)
{
	planner_lock(planner);
	planner->stats.live_candidates++;
	if (serial == planner->request_serial &&
		(serial != planner->published_serial || result->score < planner->published.score)) {
		planner->published = *result;
		planner->published_request = *request;
		planner->published_serial = serial;
	}
	planner_unlock(planner);
}

#ifdef UNIT_PLANNER_THREADS
static legacy_int SDLCALL planner_worker(void *argument)
{
	struct UNIT_WORKER *worker = argument;
	struct UNIT_PLANNER *planner = worker->planner;
	legacy_u32 completed_serial = 0U;
	if (RESTUNTS_UNIT_TEST_FIXED_WORK) {
		planner_lock(planner);
		completed_serial = planner->completed_request_serial;
		planner_unlock(planner);
	}
	for (;;) {
		planner_lock(planner);
		while (!planner->startup && !planner->stopping &&
			   (!planner->have_request || completed_serial == planner->request_serial)) {
			SDL_WaitCondition(planner->condition, planner->mutex);
		}
		legacy_u8 stopping = planner->stopping;
		legacy_u8 startup = planner->startup;
		struct UNIT_REQUEST request = planner->request;
		struct UNIT_PROFILE profile = planner->route_profile;
		legacy_u32 serial = planner->request_serial;
		planner_unlock(planner);
		if (stopping) {
			return 0;
		}
		if (startup) {
			startup_step(worker);
			continue;
		}
		for (legacy_u32 candidate = 0U; candidate < UNIT_PLANNER_LIVE_CANDIDATES; candidate++) {
			struct UNIT_ROLLOUT result;
			if (unit_planner_rollout(planner->points, planner->count, &planner->limits,
									 planner->owoot, &profile, &request, candidate, &result)) {
				publish_rollout(planner, &request, serial, &result);
			}
			planner_lock(planner);
			legacy_u8 stale = planner->stopping || serial != planner->request_serial;
			if (!stale && candidate + 1U == UNIT_PLANNER_LIVE_CANDIDATES) {
				planner->completed_request_serial = serial;
			}
			planner_unlock(planner);
			if (stale) {
				break;
			}
		}
		completed_serial = serial;
	}
}
#endif

static void stop_workers(struct UNIT_PLANNER *planner)
{
#ifdef UNIT_PLANNER_THREADS
	planner_lock(planner);
	planner->stopping = 1U;
	if (planner->condition) {
		SDL_BroadcastCondition(planner->condition);
	}
	planner_unlock(planner);
	for (legacy_u32 index = 0; index < planner->worker_count; index++) {
		SDL_WaitThread(planner->workers[index].thread, NULL);
		free(planner->workers[index].evaluation.speeds);
	}
#endif
	free(planner->workers);
	planner->workers = NULL;
	planner->worker_count = 0U;
	planner->stats.workers = 0U;
	planner->stopping = 0U;
}

static void start_workers(struct UNIT_PLANNER *planner, legacy_u32 count)
{
#ifdef UNIT_PLANNER_THREADS
	if (RESTUNTS_UNIT_TEST_FIXED_WORK && planner->startup) {
		return;
	}
	if (!count || !planner->allow_threads) {
		return;
	}
	planner->workers = calloc(count, sizeof(*planner->workers));
	if (!planner->workers) {
		return;
	}
	for (legacy_u32 index = 0; index < count; index++) {
		struct UNIT_WORKER *worker = &planner->workers[index];
		worker->planner = planner;
		if (planner->startup) {
			worker->evaluation.speeds = malloc(planner->count * sizeof(*worker->evaluation.speeds));
			if (!worker->evaluation.speeds) {
				break;
			}
		}
		worker->thread = SDL_CreateThread(planner_worker, "UNIT planner", worker);
		if (!worker->thread) {
			free(worker->evaluation.speeds);
			worker->evaluation.speeds = NULL;
			break;
		}
		planner->worker_count++;
	}
	if (!planner->worker_count) {
		/* A depleted browser pool or thread allocation failure leaves the
		 * bounded synchronous fallback active. Resume may retry later, so no
		 * unused allocation may survive and be overwritten by that retry. */
		free(planner->workers);
		planner->workers = NULL;
	}
	planner->stats.workers = planner->worker_count;
#else
	(void)planner;
	(void)count;
#endif
}

static legacy_int same_route_point(const struct UNIT_ROUTE_POINT *a,
								   const struct UNIT_ROUTE_POINT *b)
{
	return a->x == b->x && a->y == b->y && a->z == b->z && a->route_index == b->route_index &&
		   a->route_point == b->route_point && a->half_width == b->half_width &&
		   a->surface == b->surface && a->stunt == b->stunt &&
		   a->banked_corner == b->banked_corner && a->bank_support == b->bank_support &&
		   a->clearance_only == b->clearance_only && a->speed_limit == b->speed_limit &&
		   a->speed_floor == b->speed_floor && a->fallback_speed_limit == b->fallback_speed_limit &&
		   a->shortcut_safe == b->shortcut_safe && a->height_unspecified == b->height_unspecified &&
		   a->align_center == b->align_center;
}

static struct UNIT_PLANNER *planner_create(const struct UNIT_ROUTE_POINT *points, legacy_u32 count,
										   const struct UNIT_CAR_LIMITS *limits, legacy_u8 owoot,
										   legacy_s32 requested_workers, struct UNIT_PLANNER *seed)
{
	if (!points || count < 2U || count > UNIT_PLANNER_ROUTE_LIMIT || !finite_limits(limits)) {
		return NULL;
	}
	for (legacy_u32 index = 0; index < count; index++) {
		if (!isfinite(points[index].x) || !isfinite(points[index].y) ||
			!isfinite(points[index].z) || !isfinite(points[index].half_width) ||
			points[index].half_width < 0.0 || !isfinite(points[index].speed_limit) ||
			points[index].speed_limit < 0.0 || !isfinite(points[index].speed_floor) ||
			points[index].speed_floor < 0.0 || !isfinite(points[index].fallback_speed_limit) ||
			points[index].fallback_speed_limit < 0.0 || points[index].stunt > UNIT_STUNT_MAX) {
			return NULL;
		}
	}
	struct UNIT_PLANNER *planner = calloc(1U, sizeof(*planner));
	if (!planner) {
		return NULL;
	}
	planner->points = malloc(count * sizeof(*planner->points));
	planner->synchronous.evaluation.speeds = malloc(count * sizeof(legacy_f64));
	if (!planner->points || !planner->synchronous.evaluation.speeds) {
		unit_planner_destroy(planner);
		return NULL;
	}
	memcpy(planner->points, points, count * sizeof(*points));
	planner->geometry_generation = ++unit_geometry_generation;
	if (!planner->geometry_generation) {
		planner->geometry_generation = ++unit_geometry_generation;
	}
	planner->limits = *limits;
	planner->count = count;
	planner->owoot = !!owoot;
	planner->startup = 1U;
	planner->requested_workers = requested_workers;
	planner->route_score = HUGE_VAL;
	planner->route_profile.lookahead = UNIT_DEFAULT_PROFILE_LOOKAHEAD;
	planner->search_profile = planner->route_profile;
	planner->search_seed = UNIT_WORKER_SEED;
	if (seed) {
		legacy_u8 same_route = count == seed->count;
		for (legacy_u32 index = 0U; same_route && index < count; index++) {
			same_route = same_route_point(&planner->points[index], &seed->points[index]);
		}
		planner_lock(seed);
		planner->route_profile = seed->route_profile;
		planner->search_profile = seed->search_profile;
		planner->search_seed = seed->search_seed;
		planner->next_sample = seed->next_sample;
		planner->completed_samples = seed->completed_samples;
		if (same_route && seed->stats.route_ready) {
			planner->stats.opening_ready = planner->stats.route_ready = 1U;
			planner->stats.opening_candidates = seed->stats.opening_candidates;
			planner->stats.route_candidates = seed->stats.route_candidates;
			planner->route_score = seed->route_score;
		}
		planner_unlock(seed);
	}
	planner_clear_reserved_profile(&planner->route_profile);
	planner_clear_reserved_profile(&planner->search_profile);
	planner->synchronous.planner = planner;
	legacy_u32 workers = 0U;
#ifdef UNIT_PLANNER_THREADS
	planner->mutex = SDL_CreateMutex();
	planner->condition = SDL_CreateCondition();
	planner->allow_threads = requested_workers >= 0 && planner->mutex && planner->condition;
#if defined(__EMSCRIPTEN__)
	planner->allow_threads = planner->allow_threads && emscripten_has_threading_support();
#endif
	if (planner->allow_threads) {
		workers = requested_workers > 0 ? (legacy_u32)requested_workers
										: unit_planner_available_workers();
		if (workers > UNIT_PLANNER_MAX_WORKERS) {
			workers = UNIT_PLANNER_MAX_WORKERS;
		}
#if defined(__EMSCRIPTEN__)
		if (workers > UNIT_BROWSER_WORKERS) {
			workers = UNIT_BROWSER_WORKERS;
		}
#endif
		legacy_u32 memory_limit = UNIT_PLANNER_WORKER_MEMORY / (count * sizeof(legacy_f64));
		if (workers > memory_limit) {
			workers = memory_limit;
		}
	}
#else
	(void)requested_workers;
#endif
	if (seed) {
		stop_workers(seed);
	}
	start_workers(planner, workers);
	return planner;
}

struct UNIT_PLANNER *unit_planner_create(const struct UNIT_ROUTE_POINT *points, legacy_u32 count,
										 const struct UNIT_CAR_LIMITS *limits, legacy_u8 owoot,
										 legacy_s32 requested_workers)
{
	return planner_create(points, count, limits, owoot, requested_workers, NULL);
}

struct UNIT_PLANNER *unit_planner_clone_sync(struct UNIT_PLANNER *planner)
{
	if (!planner) {
		return NULL;
	}
	struct UNIT_PLANNER *clone =
		planner_create(planner->points, planner->count, &planner->limits, planner->owoot, -1, NULL);
	if (!clone) {
		return NULL;
	}
	planner_lock(planner);
	clone->geometry_generation = planner->geometry_generation;
	clone->route_profile = planner->route_profile;
	clone->search_profile = planner->search_profile;
	clone->route_score = planner->route_score;
	clone->search_seed = planner->search_seed;
	clone->next_sample = planner->next_sample;
	clone->completed_samples = planner->completed_samples;
	clone->stats.opening_ready = planner->stats.opening_ready;
	clone->stats.route_ready = planner->stats.route_ready;
	planner_unlock(planner);
	planner_clear_reserved_profile(&clone->route_profile);
	planner_clear_reserved_profile(&clone->search_profile);
	clone->startup = 0U;
	clone->guidance_policy = UNIT_GUIDANCE_NATIVE_PREVIEW;
	return clone;
}

void unit_planner_use_live_recheck_guidance(struct UNIT_PLANNER *planner)
{
	planner->guidance_policy = UNIT_GUIDANCE_LIVE_RECHECK;
}

static legacy_int valid_learning_profile(const struct UNIT_PLANNER_PROFILE *profile)
{
	return profile && isfinite(profile->lane) && isfinite(profile->apex) &&
		   isfinite(profile->lookahead) && profile->lookahead > 0.0 &&
		   fabs(profile->lane) <= UNIT_SHORTCUT_MAX_LANE_FRACTION &&
		   fabs(profile->apex) <= UNIT_SHORTCUT_MAX_LANE_FRACTION;
}

static legacy_int valid_learning(const struct UNIT_PLANNER_LEARNING *state)
{
	if (!state) {
		return 0;
	}
	struct UNIT_PLANNER_PROFILE profile = {state->lane, state->apex, state->lookahead};
	return isfinite(state->lane) && isfinite(state->apex) && isfinite(state->lookahead) &&
		   (!state->ready || valid_learning_profile(&profile)) && isfinite(state->score) &&
		   state->score >= 0.0 && state->ready <= 1U &&
		   state->completed_samples <= state->next_sample;
}

legacy_int unit_planner_export_learning(struct UNIT_PLANNER *planner,
										struct UNIT_PLANNER_LEARNING *state)
{
	if (!planner || !state) {
		return 0;
	}
	planner_lock(planner);
	legacy_u8 ready = isfinite(planner->route_score) && planner->route_score >= 0.0;
	*state = (struct UNIT_PLANNER_LEARNING){
		.lane = planner->search_profile.lane,
		.apex = planner->search_profile.apex,
		.lookahead = planner->search_profile.lookahead,
		.score = ready ? planner->route_score : 0.0,
		.next_sample = planner->next_sample,
		.completed_samples = planner->completed_samples,
		.seed = planner->search_seed,
		.ready = ready,
	};
	planner_unlock(planner);
	return 1;
}

legacy_int unit_planner_import_learning(struct UNIT_PLANNER *planner,
										const struct UNIT_PLANNER_LEARNING *state)
{
	if (!planner || !valid_learning(state) || !planner->startup ||
		planner->guidance_policy != UNIT_GUIDANCE_LIVE || planner->have_request) {
		return 0;
	}
	legacy_u32 workers = planner->worker_count;
	stop_workers(planner);
	planner_lock(planner);
	planner->route_profile =
		state->ready ? (struct UNIT_PROFILE){state->lane, state->apex, state->lookahead, 0U}
					 : (struct UNIT_PROFILE){0.0, 0.0, UNIT_DEFAULT_PROFILE_LOOKAHEAD, 0U};
	planner->search_profile = planner->route_profile;
	planner->route_score = state->ready ? state->score : HUGE_VAL;
	planner->search_seed = state->seed;
	planner->next_sample = state->next_sample;
	planner->completed_samples = state->completed_samples;
	planner->stats.route_candidates = planner->stats.opening_candidates = state->completed_samples;
	planner->stats.route_ready = planner->stats.opening_ready = state->ready;
	planner->synchronous.warmed = planner->synchronous.sampled = planner->synchronous.evaluating =
		0U;
	planner_unlock(planner);
	start_workers(planner, workers);
	return 1;
}

legacy_int unit_planner_export_profile(struct UNIT_PLANNER *planner,
									   struct UNIT_PLANNER_PROFILE *profile)
{
	if (!planner || !profile) {
		return 0;
	}
	planner_lock(planner);
	*profile = (struct UNIT_PLANNER_PROFILE){
		planner->route_profile.lane, planner->route_profile.apex, planner->route_profile.lookahead};
	planner_unlock(planner);
	return 1;
}

struct UNIT_PLANNER *unit_planner_clone_profile(struct UNIT_PLANNER *planner,
												const struct UNIT_PLANNER_PROFILE *profile)
{
	if (!valid_learning_profile(profile)) {
		return NULL;
	}
	struct UNIT_PLANNER *clone = unit_planner_clone_sync(planner);
	if (clone) {
		clone->route_profile =
			(struct UNIT_PROFILE){profile->lane, profile->apex, profile->lookahead, 0U};
	}
	return clone;
}

struct UNIT_PLANNER *unit_planner_clone_learning(struct UNIT_PLANNER *planner,
												 const struct UNIT_PLANNER_LEARNING *state)
{
	if (!valid_learning(state)) {
		return NULL;
	}
	if (!state->ready) {
		return unit_planner_clone_sync(planner);
	}
	struct UNIT_PLANNER_PROFILE profile = {state->lane, state->apex, state->lookahead};
	return unit_planner_clone_profile(planner, &profile);
}

struct UNIT_PLANNER *unit_planner_clone_candidate(struct UNIT_PLANNER *planner, legacy_u64 sample,
												  const struct UNIT_PLANNER_PROFILE *incumbent)
{
	/* Consecutive seeds drift slowly across the apex range. Exchange
	 * alternate pairs between halves of each 16-sample block. The first
	 * four broad trials now cover both apex signs on each side of the
	 * road. XOR preserves every sample and leaves the corner sweep alone. */
	if (planner && !planner->owoot && !incumbent && (sample & UNIT_PROFILE_PAIR_BIT)) {
		sample ^= UNIT_PROFILE_HALF_BLOCK;
	}
	/* Indexed native exploration is independent of geometric-best publication
	 * and worker scheduling. Both index halves contribute to the stable seed. */
	legacy_u32 seed = UNIT_WORKER_SEED + (legacy_u32)sample * UNIT_WORKER_SEED_STEP;
	seed ^= (legacy_u32)(sample >> LEGACY_DWORD_BITS) * UNIT_WORKER_SEED;
	struct UNIT_PROFILE selected;
	unit_planner_profile(&seed, &selected);
	struct UNIT_PLANNER_PROFILE profile = {selected.lane, selected.apex, selected.lookahead};
	if (!incumbent || !planner || planner->owoot) {
		return unit_planner_clone_profile(planner, &profile);
	}
	/* Vary the incumbent's lane and apex within a quarter of the global
	 * search range after the initial sweep of empirical corner speeds. */
	profile = *incumbent;
	if (sample >= CORNER_PACE_SAMPLES) {
		profile.lane =
			unit_planner_clamp(profile.lane + UNIT_CORNER_TRIAL_SPREAD * selected.lane,
							   -UNIT_SHORTCUT_MAX_LANE_FRACTION, UNIT_SHORTCUT_MAX_LANE_FRACTION);
		profile.apex =
			unit_planner_clamp(profile.apex + UNIT_CORNER_TRIAL_SPREAD * selected.apex,
							   -UNIT_SHORTCUT_MAX_LANE_FRACTION, UNIT_SHORTCUT_MAX_LANE_FRACTION);
	}
	struct UNIT_PLANNER *trial = unit_planner_clone_profile(planner, &profile);
	if (trial) {
		trial->route_profile.corner_pace = (legacy_u8)(sample % CORNER_PACE_SAMPLES + 1U);
	}
	return trial;
}

struct UNIT_PLANNER *unit_planner_clone_continuation(struct UNIT_PLANNER *planner)
{
	if (!planner || planner->startup || planner->worker_count) {
		return NULL;
	}
	struct UNIT_PLANNER *clone = unit_planner_clone_sync(planner);
	if (!clone) {
		return NULL;
	}
	if (!unit_planner_restore_continuation(clone, planner)) {
		unit_planner_destroy(clone);
		return NULL;
	}
	return clone;
}

legacy_int unit_planner_restore_continuation(struct UNIT_PLANNER *destination,
											 struct UNIT_PLANNER *source)
{
	if (!destination || !source || destination->startup || source->startup ||
		destination->worker_count || source->worker_count ||
		destination->geometry_generation != source->geometry_generation ||
		destination->count != source->count || destination->owoot != source->owoot) {
		return 0;
	}
	if (destination == source) {
		return 1;
	}
	/* Both owners are paused. Clone identity proves geometry/car/rule equality
	 * without rescanning an entire large track inside the native tick budget. */
	destination->route_profile = source->route_profile;
	destination->search_profile = source->search_profile;
	destination->route_score = source->route_score;
	destination->search_seed = source->search_seed;
	destination->next_sample = source->next_sample;
	destination->completed_samples = source->completed_samples;
	destination->sync_candidate = source->sync_candidate;
	destination->request = source->request;
	destination->published_request = source->published_request;
	destination->published = source->published;
	destination->request_serial = source->request_serial;
	destination->completed_request_serial = source->completed_request_serial;
	destination->published_serial = source->published_serial;
	destination->have_request = source->have_request;
	destination->stats = source->stats;
	planner_clear_reserved_profile(&destination->route_profile);
	planner_clear_reserved_profile(&destination->search_profile);
	destination->published.plan.overtaking = 0;
	return 1;
}

legacy_int unit_planner_adopt_profiles(struct UNIT_PLANNER *planner, struct UNIT_PLANNER *validated)
{
	if (!planner || !validated || planner->have_request || planner->count != validated->count ||
		planner->owoot != validated->owoot ||
		memcmp(&planner->limits, &validated->limits, sizeof(planner->limits))) {
		return 0;
	}
	for (legacy_u32 index = 0U; index < planner->count; index++) {
		if (!same_route_point(&planner->points[index], &validated->points[index])) {
			return 0;
		}
	}
	unit_planner_finish_startup(planner);
	planner_lock(validated);
	struct UNIT_PROFILE route = validated->route_profile;
	planner_clear_reserved_profile(&route);
	/* Only exact-state cached commands carry the validated faster pace. */
	route.corner_pace = CORNER_PACE_NORMAL;
	legacy_u8 opening_ready = validated->stats.opening_ready,
			  route_ready = validated->stats.route_ready;
	planner_unlock(validated);
	planner_lock(planner);
	planner->route_profile = route;
	planner->stats.opening_ready = opening_ready;
	planner->stats.route_ready = route_ready;
	planner_unlock(planner);
	return 1;
}

struct UNIT_PLANNER *unit_planner_rebuild(struct UNIT_PLANNER *planner,
										  const struct UNIT_ROUTE_POINT *points, legacy_u32 count)
{
	if (!planner || !planner->startup) {
		return NULL;
	}
	struct UNIT_PLANNER *replacement = planner_create(
		points, count, &planner->limits, planner->owoot, planner->requested_workers, planner);
	if (replacement) {
		unit_planner_destroy(planner);
	}
	return replacement;
}

void unit_planner_destroy(struct UNIT_PLANNER *planner)
{
	if (!planner) {
		return;
	}
	stop_workers(planner);
#ifdef UNIT_PLANNER_THREADS
	if (planner->condition) {
		SDL_DestroyCondition(planner->condition);
	}
	if (planner->mutex) {
		SDL_DestroyMutex(planner->mutex);
	}
#endif
	free(planner->synchronous.evaluation.speeds);
	free(planner->points);
	free(planner);
}

void unit_planner_finish_startup(struct UNIT_PLANNER *planner)
{
	if (!planner || !planner->startup) {
		return;
	}
	stop_workers(planner);
	planner->startup = 0U;
	start_workers(planner, 1U);
}

/* Fixed test work waits for the prior request before consuming proposals.
 * Workers still overlap the caller's rollout and current physics step. */
static void unit_planner_wait_fixed_work(struct UNIT_PLANNER *planner)
{
#ifdef UNIT_PLANNER_THREADS
	if (!RESTUNTS_UNIT_TEST_FIXED_WORK) {
		return;
	}
	for (;;) {
		planner_lock(planner);
		legacy_u8 pending = planner->worker_count && !planner->startup && planner->have_request &&
							planner->completed_request_serial != planner->request_serial;
		planner_unlock(planner);
		if (!pending) {
			return;
		}
		SDL_Delay(1U);
	}
#else
	(void)planner;
#endif
}

legacy_int unit_planner_pause_live(struct UNIT_PLANNER *planner)
{
	if (!planner || planner->startup) {
		return 0;
	}
	unit_planner_wait_fixed_work(planner);
	stop_workers(planner);
	return 1;
}

legacy_int unit_planner_resume_live(struct UNIT_PLANNER *planner)
{
	if (!planner || planner->startup) {
		return 0;
	}
	if (!planner->worker_count) {
		start_workers(planner, 1U);
	}
	return 1;
}

void unit_planner_work(struct UNIT_PLANNER *planner, legacy_u32 work_units)
{
	if (!planner || planner->worker_count || !planner->startup) {
		return;
	}
	if (work_units > UNIT_SYNC_WORK_LIMIT) {
		work_units = UNIT_SYNC_WORK_LIMIT;
	}
	for (legacy_u32 work = 0; work < work_units; work++) {
		startup_step(&planner->synchronous);
	}
}

legacy_int unit_planner_plan(struct UNIT_PLANNER *planner, const struct UNIT_VEHICLE *unit,
							 const struct UNIT_VEHICLE *player, legacy_u32 route_cursor,
							 legacy_u32 generation, struct UNIT_PLAN *plan)
{
	(void)player;
	if (!planner || !plan || !finite_vehicle(unit) || route_cursor >= planner->count) {
		return 0;
	}
	unit_planner_wait_fixed_work(planner);
	struct UNIT_REQUEST request = {0};
	request.unit = *unit;
	request.cursor = route_cursor;
	request.generation = generation;
	request.native_preview = planner->guidance_policy == UNIT_GUIDANCE_NATIVE_PREVIEW;
	planner_lock(planner);
	struct UNIT_PROFILE profile = planner->route_profile;
	struct UNIT_ROLLOUT published = planner->published;
	struct UNIT_REQUEST old_request = planner->published_request;
	legacy_u8 have_published = planner->published_serial != 0U;
	planner->request = request;
	planner->have_request = 1U;
	planner->completed_request_serial = 0U;
	legacy_u32 serial = ++planner->request_serial;
	if (!serial) {
		serial = ++planner->request_serial;
		planner->published_serial = 0U;
	}
#ifdef UNIT_PLANNER_THREADS
	if (planner->condition) {
		SDL_SignalCondition(planner->condition);
	}
#endif
	planner_unlock(planner);
	struct UNIT_ROLLOUT best;
	if (!unit_planner_rollout(planner->points, planner->count, &planner->limits, planner->owoot,
							  &profile, &request, 0U, &best)) {
		return 0;
	}
	legacy_u32 budget = planner->worker_count ? 0U : UNIT_PLANNER_SYNC_CANDIDATES;
	for (legacy_u32 work = 0; work < budget; work++) {
		legacy_u32 candidate = 1U + (planner->sync_candidate++ * UNIT_SYNC_CANDIDATE_STRIDE) %
										(UNIT_PLANNER_LIVE_CANDIDATES - 1U);
		struct UNIT_ROLLOUT result;
		if (unit_planner_rollout(planner->points, planner->count, &planner->limits, planner->owoot,
								 &profile, &request, candidate, &result)) {
			publish_rollout(planner, &request, serial, &result);
			if (result.score < best.score) {
				best = result;
			}
		}
	}
	legacy_f64 dx = old_request.unit.x - unit->x, dz = old_request.unit.z - unit->z;
	legacy_u32 cursor_distance = old_request.cursor > route_cursor
									 ? old_request.cursor - route_cursor
									 : route_cursor - old_request.cursor;
	legacy_u8 same_neighborhood = old_request.cursor < planner->count &&
								  cursor_distance < UNIT_PLANNER_LOCAL_POINTS &&
								  planner->points[old_request.cursor].route_index ==
									  planner->points[route_cursor].route_index;
	if (have_published && generation >= old_request.generation &&
		generation - old_request.generation <= UNIT_RECENT_FRAME_LIMIT && same_neighborhood &&
		dx * dx + dz * dz <= UNIT_RECENT_POSE_DISTANCE * UNIT_RECENT_POSE_DISTANCE) {
		/* Re-evaluate the worker's proposal at UNIT's current route position. */
		struct UNIT_ROLLOUT refreshed;
		if (unit_planner_rollout(planner->points, planner->count, &planner->limits, planner->owoot,
								 &profile, &request, published.candidate, &refreshed) &&
			refreshed.score < best.score) {
			best = refreshed;
			if (planner->worker_count) {
				best.plan.from_worker = 1U;
				planner_lock(planner);
				planner->stats.worker_accepted++;
				planner_unlock(planner);
			}
		}
	}
	*plan = best.plan;
	plan->overtaking = 0;
	return 1;
}

void unit_planner_stats(struct UNIT_PLANNER *planner, struct UNIT_PLANNER_STATS *stats)
{
	if (!stats) {
		return;
	}
	memset(stats, 0, sizeof(*stats));
	if (planner) {
		unit_planner_wait_fixed_work(planner);
		planner_lock(planner);
		*stats = planner->stats;
		planner_unlock(planner);
	}
}
