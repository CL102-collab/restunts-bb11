#include "../c/video/video_framebuffer.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../c/externs.h"
#include "../c/restunts.h"
#include "../c/fileio.h"
#include "../c/memmgr.h"
#include "../c/platform.h"
#include "../c/frame/frame_render_private.h"
#include "../c/hires/frame_interpolation.h"
#include "../c/hires/presentation.h"
#include "../c/physics/physics_internal.h"
#include "../c/game_input.h"
#include "../c/keyboard.h"
#include "../c/race/race_resources.h"
#include "../c/race/race_internal.h"
#include "../c/replay/replay_viewer_private.h"
#include "../c/residue.h"
#include "../c/track/track_collision.h"
#include "../c/wheel_transform.h"
#include "../c/camera.h"
#include "../c/shape2d/shape2d.h"
#include "../c/track/track_objects.h"
#include "../c/fatal.h"
#include "../c/hires/hires.h"
#include "../c/crash_state.h"
#include "../c/hires/frame_adaptive.h"
#include "../c/hires/widescreen.h"
#include "../c/math/projection.h"
#include "../c/startup_internal.h"
#include "../c/ui/ui_dialog.h"
#include "../platform/sdl3/touch.h"
#include "../platform/sdl3/video_mode.h"

#define RENDER_REPLAY_ADAPTIVE_MODE 3
#define RENDER_REPLAY_SHORT_ARGUMENT_COUNT 7
#define RENDER_REPLAY_LONG_ARGUMENT_COUNT 9
#define RENDER_REPLAY_VGA_SEGMENT 0xA000U

static const legacy_char RENDER_REPLAY_VIDEO_MODE_PREFIX[] = "--videomode:";

#undef memcpy
#undef printf

/* Keep the production timer pump, but control its UI timestamp during exact
 * framebuffer comparisons. No wall-clock overlay may expire between snapshots. */
#define dos_timer_get_realtime_counter render_replay_realtime_counter
#define timer_get_delta render_replay_timer_delta
#define timer_get_counter render_replay_timer_counter
#include "../platform/sdl3/timer.c"
#undef timer_get_counter
#undef timer_get_delta
#undef dos_timer_get_realtime_counter

static legacy_u8 visual_clock_frozen;
static legacy_u32 visual_clock_ticks;
static legacy_u32 trackside_follow_samples;

legacy_u32 dos_timer_get_realtime_counter(void)
{
	legacy_u32 now = render_replay_realtime_counter();
	return visual_clock_frozen != 0 ? visual_clock_ticks : now;
}

extern struct MATRIX wheel_heading_rotation;
extern struct MATRIX plane_heading_rotation;
extern legacy_s16 cached_plane_heading;
extern legacy_s16 cached_wheel_heading;

struct RENDER_SCRATCH {
	struct TRACK_COLLISION_SNAPSHOT collision;
	struct LEGACY_EXECUTION_RESIDUE residue;
	struct VECTOR forward;
	struct VECTOR world;
	legacy_s16 plane;
	legacy_s16 heading;
	legacy_s16 pitch;
	legacy_s16 roll;
	legacy_s16 yaw;
	legacy_s16 render_headings;
};

static void capture_scratch(struct RENDER_SCRATCH *scratch)
{
	memset(scratch, 0, sizeof(*scratch));
	track_collision_capture(&scratch->collision);
	scratch->residue = legacy_execution_residue;
	scratch->forward = wheel_forward_travel;
	scratch->world = wheel_world_travel;
	scratch->plane = planindex_copy;
	scratch->heading = wheel_heading_offset;
	scratch->pitch = car_initial_pitch;
	scratch->roll = car_initial_roll;
	scratch->yaw = car_initial_yaw;
	scratch->render_headings = legacy_render_player_headings_active;
}

struct PHYSICS_SCRATCH {
	struct RENDER_SCRATCH render;
	struct MATRIX rotation;
	struct MATRIX wheel_rotation;
	struct MATRIX plane_rotation;
	legacy_s16 wheel_heading;
	legacy_s16 plane_heading;
	struct VECTORLONG position;
	struct VECTOR angles;
	struct POINT2D pole_bounds[2];
	struct POINT2D object_bounds[2];
	struct POINT2D auxiliary_bounds[2];
	legacy_s16 gravity[CARSTATE_WHEEL_COUNT];
	legacy_s16 contact_distance;
	legacy_u16 frame_rate;
	legacy_s16 checkpoint_interval;
	legacy_s16 ticks_per_frame;
	legacy_s8 *steering_table;
	legacy_u8 exit_request;
	legacy_u8 start_sequence;
	legacy_u8 replay_mode;
	legacy_s16 flag_animation;
};

static void capture_physics_scratch(struct PHYSICS_SCRATCH *scratch)
{
	memset(scratch, 0, sizeof(*scratch));
	capture_scratch(&scratch->render);
	scratch->rotation = car_to_world_rotation;
	scratch->wheel_rotation = wheel_heading_rotation;
	scratch->plane_rotation = plane_heading_rotation;
	scratch->wheel_heading = cached_wheel_heading;
	scratch->plane_heading = cached_plane_heading;
	scratch->position = (struct VECTORLONG){car_working_x, car_working_y, car_working_z};
	scratch->angles = (struct VECTOR){car_working_pitch, car_working_roll, car_working_yaw};
	memcpy(scratch->pole_bounds, start_finish_pole_bounds, sizeof(scratch->pole_bounds));
	memcpy(scratch->object_bounds, breakable_object_bounds, sizeof(scratch->object_bounds));
	memcpy(scratch->auxiliary_bounds, track_auxiliary_obstacle_bounds,
		   sizeof(scratch->auxiliary_bounds));
	memcpy(scratch->gravity, wheel_gravity_steps, sizeof(scratch->gravity));
	scratch->contact_distance = nextPosAndNormalIP;
	scratch->frame_rate = framespersec;
	scratch->checkpoint_interval = checkpoint_frame_interval;
	scratch->ticks_per_frame = timer_ticks_per_frame;
	scratch->steering_table = steerWhlRespTable_ptr;
	scratch->exit_request = race_exit_request;
	scratch->start_sequence = race_start_sequence_state;
	scratch->replay_mode = game_replay_mode;
	scratch->flag_animation = start_flag_animation;
}

static void interpolate_and_check(struct GAMESTATE *result, const struct GAMESTATE *previous,
								  legacy_u32 fraction)
{
	struct GAMESTATE saved = state;
	struct GAMESTATE saved_previous = *previous;
	struct GAMEINFO saved_config = gameconfig;
	struct GAMESTATE checkpoints[GAMESTATE_CHECKPOINT_COUNT];
	struct PHYSICS_SCRATCH before;
	struct PHYSICS_SCRATCH after;
	legacy_s8 seed_before[GAMESTATE_RANDOM_SEED_SIZE];
	legacy_s8 seed_after[GAMESTATE_RANDOM_SEED_SIZE];
	memcpy(checkpoints, cvxptr, sizeof(checkpoints));
	get_kevinrandom_seed(seed_before);
	capture_physics_scratch(&before);
	frame_hires_interpolate_state(result, &state, previous, fraction);
	/* Choosing another stationary trackside camera must not move the independent
	 * helicopter camera ahead of its interpolated car. Exercise real replay cuts. */
	struct GAMESTATE same_trackside = state;
	memcpy(same_trackside.game_trackside_camera_index, previous->game_trackside_camera_index,
		   sizeof(same_trackside.game_trackside_camera_index));
	struct GAMESTATE continuous;
	frame_hires_interpolate_state(&continuous, &same_trackside, previous, fraction);
	assert(memcmp(result->game_follow_camera_position, continuous.game_follow_camera_position,
				  sizeof(result->game_follow_camera_position)) == 0);
	assert(memcmp(result->game_trackside_camera_index, state.game_trackside_camera_index,
				  sizeof(result->game_trackside_camera_index)) == 0);
	if (fraction < FRAME_INTERPOLATION_ONE &&
		memcmp(state.game_trackside_camera_index, previous->game_trackside_camera_index,
			   sizeof(state.game_trackside_camera_index)) != 0) {
		trackside_follow_samples++;
	}
	get_kevinrandom_seed(seed_after);
	capture_physics_scratch(&after);
	assert(memcmp(&saved, &state, sizeof(state)) == 0);
	assert(memcmp(&saved_previous, previous, sizeof(*previous)) == 0);
	assert(memcmp(&saved_config, &gameconfig, sizeof(gameconfig)) == 0);
	assert(memcmp(checkpoints, cvxptr, sizeof(checkpoints)) == 0);
	assert(memcmp(seed_before, seed_after, sizeof(seed_before)) == 0);
	assert(memcmp(&before, &after, sizeof(before)) == 0);
	assert(result->game_frame == state.game_frame);
	/* Repeated presentations must depend only on the two authoritative snapshots. */
	struct GAMESTATE repeated;
	frame_hires_interpolate_state(&repeated, &state, previous, fraction);
	assert(memcmp(result, &repeated, sizeof(repeated)) == 0);
}

static void check_linear_blend(legacy_s32 value, legacy_s32 previous, legacy_s32 current,
							   legacy_s32 last)
{
	if (previous <= current) {
		assert(value >= previous && value <= current && value >= last);
	} else {
		assert(value <= previous && value >= current && value <= last);
	}
}

static legacy_s32 angle_difference(legacy_s16 previous, legacy_s16 current)
{
	return ((legacy_u16)(current - previous + ANGLE_HALF_TURN) & ANGLE_MASK) -
		   (legacy_s32)ANGLE_HALF_TURN;
}

static void check_angle_blend(legacy_s16 value, legacy_s16 previous, legacy_s16 current,
							  legacy_s16 last)
{
	check_linear_blend(angle_difference(previous, value), 0, angle_difference(previous, current),
					   angle_difference(previous, last));
}

static void check_car_blend(const struct CARSTATE *result, const struct CARSTATE *current,
							const struct CARSTATE *previous, const struct CARSTATE *last)
{
	if (current->car_crashBmpFlag != previous->car_crashBmpFlag) {
		assert(memcmp(result, current, sizeof(*result)) == 0);
		return;
	}
	check_linear_blend(result->car_position.lx, previous->car_position.lx, current->car_position.lx,
					   last->car_position.lx);
	check_linear_blend(result->car_position.ly, previous->car_position.ly, current->car_position.ly,
					   last->car_position.ly);
	check_linear_blend(result->car_position.lz, previous->car_position.lz, current->car_position.lz,
					   last->car_position.lz);
	check_angle_blend(result->car_rotate.x, previous->car_rotate.x, current->car_rotate.x,
					  last->car_rotate.x);
	check_angle_blend(result->car_rotate.y, previous->car_rotate.y, current->car_rotate.y,
					  last->car_rotate.y);
	check_angle_blend(result->car_rotate.z, previous->car_rotate.z, current->car_rotate.z,
					  last->car_rotate.z);
	check_linear_blend(result->car_steeringAngle, previous->car_steeringAngle,
					   current->car_steeringAngle, last->car_steeringAngle);
	for (legacy_u16 wheel = 0; wheel < CARSTATE_WHEEL_COUNT; wheel++) {
		check_linear_blend(
			result->car_suspension_deflection[wheel], previous->car_suspension_deflection[wheel],
			current->car_suspension_deflection[wheel], last->car_suspension_deflection[wheel]);
	}
}

static void check_state_blend(const struct GAMESTATE *result, const struct GAMESTATE *previous,
							  const struct GAMESTATE *last)
{
	check_car_blend(&result->playerstate, &state.playerstate, &previous->playerstate,
					&last->playerstate);
	check_car_blend(&result->opponentstate, &state.opponentstate, &previous->opponentstate,
					&last->opponentstate);
	for (legacy_u16 car = 0; car < GAMESTATE_CAR_VECTOR_COUNT; car++) {
		const struct VECTOR *value = &result->game_follow_camera_position[car];
		const struct VECTOR *start = &previous->game_follow_camera_position[car];
		const struct VECTOR *end = &state.game_follow_camera_position[car];
		const struct VECTOR *last_value = &last->game_follow_camera_position[car];
		const struct CARSTATE *current_car =
			car == PLAYER_CAR_INDEX ? &state.playerstate : &state.opponentstate;
		const struct CARSTATE *previous_car =
			car == PLAYER_CAR_INDEX ? &previous->playerstate : &previous->opponentstate;
		if (current_car->car_crashBmpFlag != previous_car->car_crashBmpFlag) {
			assert(memcmp(value, end, sizeof(*value)) == 0);
		} else {
			check_linear_blend(value->x, start->x, end->x, last_value->x);
			check_linear_blend(value->y, start->y, end->y, last_value->y);
			check_linear_blend(value->z, start->z, end->z, last_value->z);
		}
	}
}

static void render_and_check(const struct GAMESTATE *snapshot)
{
	struct GAMESTATE saved = state;
	struct GAMEINFO saved_config = gameconfig;
	legacy_s8 seed_before[GAMESTATE_RANDOM_SEED_SIZE];
	legacy_s8 seed_after[GAMESTATE_RANDOM_SEED_SIZE];
	struct RENDER_SCRATCH before;
	struct RENDER_SCRATCH after;
	get_kevinrandom_seed(seed_before);
	capture_scratch(&before);
	sprite_select_render_window();
	if (snapshot != NULL) {
		hires_update_frame_snapshot(0, &rect_windshield, snapshot, NULL, NULL);
	} else if (renderer_active != 0) {
		hires_update_frame_snapshot(0, &rect_windshield, &saved, NULL, NULL);
	} else {
		update_frame(0, &rect_windshield);
	}
	frame_present(&rect_windshield);
	get_kevinrandom_seed(seed_after);
	assert(memcmp(&saved, &state, sizeof(state)) == 0);
	assert(memcmp(&saved_config, &gameconfig, sizeof(gameconfig)) == 0);
	assert(memcmp(seed_before, seed_after, sizeof(seed_before)) == 0);
	if (snapshot != NULL || renderer_active != 0) {
		capture_scratch(&after);
		assert(memcmp(&before, &after, sizeof(before)) == 0);
	}
	if (full_redraw_frames_remaining != 0) {
		full_redraw_frames_remaining--;
	}
}

static legacy_u8 *capture_snapshot_pixels(const struct GAMESTATE *snapshot, size_t *size)
{
	/* Redraw completely so the comparison includes cockpit overlays and car visibility. */
	full_redraw_frames_remaining = 1;
	render_and_check(snapshot);
	legacy_s32 width;
	legacy_s32 height;
	const legacy_u8 *pixels =
		video_framebuffer(dos_memory_make_pointer(RENDER_REPLAY_VGA_SEGMENT, 0), &width, &height);
	assert(pixels != NULL);
	*size = (size_t)width * height;
	legacy_u8 *copy = malloc(*size);
	assert(copy != NULL);
	memcpy(copy, pixels, *size);
	return copy;
}

enum {
	RENDER_REPLAY_DIALOG_WIDTH = HIRES_MAX_WIDTH,
	RENDER_REPLAY_DIALOG_HEIGHT = 720,
	RENDER_REPLAY_DIALOG_OPEN_POLLS = 2,
	RENDER_REPLAY_DIALOG_CLOSE_POLLS = 1
};

enum RACE_DIALOG_STAGE {
	RACE_DIALOG_PARENT_OPEN,
	RACE_DIALOG_CHILD_OPEN,
	RACE_DIALOG_PARENT_RESTORED,
	RACE_DIALOG_DONE
};

struct RACE_DIALOG_TEST {
	enum RACE_DIALOG_STAGE stage;
	legacy_u16 polls_remaining;
	legacy_u8 *background_pixels;
	size_t pixel_count;
	legacy_u8 nested;
};

static struct RACE_DIALOG_TEST *race_dialog_test;

static const legacy_u8 *race_dialog_pixels(void)
{
	legacy_s32 width, height;
	const legacy_u8 *pixels =
		video_framebuffer(dos_memory_make_pointer(RENDER_REPLAY_VGA_SEGMENT, 0), &width, &height);
	assert(pixels != NULL);
	assert(widescreen_active());
	assert(width == RENDER_REPLAY_DIALOG_WIDTH && height == RENDER_REPLAY_DIALOG_HEIGHT);
	assert(hires_render_scale() == HIRES_MEDIUM_SCALE);
	return pixels;
}

enum REPLAY_MENU_STAGE {
	REPLAY_MENU_OPEN,
	REPLAY_DISPLAY_OPTIONS_OPEN,
	REPLAY_CHILD_DIALOG_OPEN,
	REPLAY_MENU_DONE
};

struct REPLAY_MENU_TEST {
	enum REPLAY_PAUSE_ACTION action;
	enum REPLAY_MENU_STAGE stage;
	legacy_u16 polls_remaining;
	const legacy_u8 *scene_pixels;
	size_t pixel_count;
};

static struct REPLAY_MENU_TEST *replay_menu_test;

static void check_centered_dialog_pixels(const legacy_u8 *pixels, const legacy_u8 *background,
										 size_t pixel_count)
{
	assert(memcmp(pixels, background, pixel_count) != 0);
	const size_t width = RENDER_REPLAY_DIALOG_WIDTH;
	const size_t artwork_width =
		RENDER_REPLAY_DIALOG_HEIGHT * WIDESCREEN_ASPECT_WIDTH / WIDESCREEN_ASPECT_HEIGHT;
	const size_t margin = (width - artwork_width) / 2U;
	for (size_t row = 0; row < pixel_count; row += width) {
		const size_t right = row + width - margin;
		assert(memcmp(pixels + row, background + row, margin) == 0);
		assert(memcmp(pixels + right, background + right, margin) == 0);
	}
}

static void replay_menu_test_input(legacy_u8 text_input)
{
	struct REPLAY_MENU_TEST *test = replay_menu_test;
	if (test == NULL || test->stage == REPLAY_MENU_DONE) {
		return;
	}
	const legacy_u8 editing_name =
		test->stage == REPLAY_CHILD_DIALOG_OPEN && test->action == REPLAY_PAUSE_ACTION_SAVE;
	if (text_input != editing_name) {
		return;
	}
	if (test->polls_remaining != 0) {
		test->polls_remaining--;
		return;
	}

	assert(widescreen_overlay_visible(WIDESCREEN_OVERLAY_DIALOG));
	check_centered_dialog_pixels(race_dialog_pixels(), test->scene_pixels, test->pixel_count);
	if (test->stage == REPLAY_CHILD_DIALOG_OPEN) {
		test->stage = REPLAY_MENU_DONE;
		sdl3_input_queue_key(KEY_ESCAPE);
		return;
	}
	legacy_u16 movement_count;
	if (test->stage == REPLAY_MENU_OPEN) {
		/* Wrap backward from Return to Replay. These choices are always enabled here. */
		movement_count = REPLAY_PAUSE_OPTION_COUNT - test->action;
		for (legacy_u16 move = 0; move < movement_count; move++) {
			sdl3_input_queue_key(KEY_UP);
		}
		test->stage = test->action == REPLAY_PAUSE_ACTION_DISPLAY_OPTIONS
						  ? REPLAY_DISPLAY_OPTIONS_OPEN
						  : REPLAY_CHILD_DIALOG_OPEN;
	} else {
		movement_count = REPLAY_MODE_ACTION_DETAIL - REPLAY_DIALOG_INITIAL_CHOICE;
		for (legacy_u16 move = 0; move < movement_count; move++) {
			sdl3_input_queue_key(KEY_DOWN);
		}
		test->stage = REPLAY_CHILD_DIALOG_OPEN;
	}
	/* Accepting a choice drains input before the next dialog polls. The
	 * filename editor instead reads keys after setting its first deadline. */
	test->polls_remaining =
		test->action == REPLAY_PAUSE_ACTION_SAVE
			? 0
			: movement_count + RENDER_REPLAY_DIALOG_CLOSE_POLLS + RENDER_REPLAY_DIALOG_OPEN_POLLS;
	sdl3_input_queue_key(KEY_ENTER);
}

legacy_u32 timer_get_counter(void)
{
	legacy_u32 counter = render_replay_timer_counter();
	replay_menu_test_input(1);
	return counter;
}

legacy_u32 timer_get_delta(void)
{
	legacy_u32 delta = render_replay_timer_delta();
	replay_menu_test_input(0);
	struct RACE_DIALOG_TEST *test = race_dialog_test;
	if (test == NULL || test->stage == RACE_DIALOG_DONE) {
		return delta;
	}
	if (test->polls_remaining > 0) {
		test->polls_remaining--;
		return delta;
	}

	const legacy_u8 *pixels = race_dialog_pixels();
	switch (test->stage) {
		case RACE_DIALOG_PARENT_OPEN:
			memcpy(test->background_pixels, pixels, test->pixel_count);
			test->stage = RACE_DIALOG_CHILD_OPEN;
			test->polls_remaining = RENDER_REPLAY_DIALOG_OPEN_POLLS;
			sdl3_input_queue_key(CALLBACK_DOS_HELP_KEY);
			break;
		case RACE_DIALOG_CHILD_OPEN:
			assert(widescreen_overlay_visible(test->nested ? WIDESCREEN_OVERLAY_NESTED_DIALOG
														   : WIDESCREEN_OVERLAY_DIALOG));
			check_centered_dialog_pixels(pixels, test->background_pixels, test->pixel_count);
			test->stage = test->nested ? RACE_DIALOG_PARENT_RESTORED : RACE_DIALOG_DONE;
			test->polls_remaining = RENDER_REPLAY_DIALOG_CLOSE_POLLS;
			sdl3_input_queue_key(KEY_ESCAPE);
			break;
		case RACE_DIALOG_PARENT_RESTORED:
			assert(memcmp(pixels, test->background_pixels, test->pixel_count) == 0);
			test->stage = RACE_DIALOG_DONE;
			sdl3_input_queue_key(KEY_ESCAPE);
			break;
		case RACE_DIALOG_DONE:
			break;
	}
	return delta;
}

static void check_replay_menu_dialogs(const legacy_u8 *scene_pixels, size_t scene_size)
{
	static const enum REPLAY_PAUSE_ACTION actions[] = {
		REPLAY_PAUSE_ACTION_LOAD, REPLAY_PAUSE_ACTION_SAVE, REPLAY_PAUSE_ACTION_DISPLAY_OPTIONS};
	legacy_s8 saved_replaybar = replaybar_enabled;
	replaybar_enabled = 0;
	assert(replay_recorded_frames() != 0 && elapsed_time1 == 0);
	for (size_t index = 0; index < sizeof(actions) / sizeof(actions[0]); index++) {
		struct REPLAY_MENU_TEST test = {actions[index], REPLAY_MENU_OPEN,
										RENDER_REPLAY_DIALOG_OPEN_POLLS, scene_pixels, scene_size};
		replay_menu_test = &test;
		replay_pause_menu();
		replay_menu_test = NULL;
		assert(test.stage == REPLAY_MENU_DONE);
		assert(!widescreen_overlay_visible(WIDESCREEN_OVERLAY_DIALOG));
		mouse_draw_opaque_check();
		assert(memcmp(race_dialog_pixels(), scene_pixels, scene_size) == 0);
	}
	replaybar_enabled = saved_replaybar;
}

static void check_widescreen_race_dialogs(void)
{
	widescreen_set_enabled(1);
	widescreen_set_racing(1);
	widescreen_set_output_size(RENDER_REPLAY_DIALOG_WIDTH, RENDER_REPLAY_DIALOG_HEIGHT);
	rect_windshield.right = widescreen_logical_width();
	rect_windshield.bottom = widescreen_logical_height();
	projection_center_x = rect_windshield.right / 2;
	hires_set_render_scale(HIRES_MEDIUM_SCALE);
	widescreen_begin_frame();

	size_t scene_size;
	legacy_u8 *scene_pixels = capture_snapshot_pixels(&state, &scene_size);
	assert(scene_size == (size_t)RENDER_REPLAY_DIALOG_WIDTH * RENDER_REPLAY_DIALOG_HEIGHT);

	/* The real P and Ctrl+Q callbacks run while the timer hook inspects the dialog. */
	static const legacy_u16 dialog_keys[] = {'p', CALLBACK_DOS_HELP_KEY};
	for (size_t index = 0; index < sizeof(dialog_keys) / sizeof(dialog_keys[0]); index++) {
		struct RACE_DIALOG_TEST test = {RACE_DIALOG_CHILD_OPEN, RENDER_REPLAY_DIALOG_OPEN_POLLS,
										scene_pixels, scene_size, 0};
		race_dialog_test = &test;
		sdl3_input_queue_key(dialog_keys[index]);
		assert(dos_kb_get_char() == 0);
		race_dialog_test = NULL;

		assert(test.stage == RACE_DIALOG_DONE);
		assert(!widescreen_overlay_visible(WIDESCREEN_OVERLAY_DIALOG));
		mouse_draw_opaque_check();
		assert(memcmp(race_dialog_pixels(), scene_pixels, scene_size) == 0);
	}

	/* Let the entry polls finish before sending Ctrl+Q and Escape. The
	 * confirmation's final poll drains input before reinstating its parent. */
	struct RACE_DIALOG_TEST test = {RACE_DIALOG_PARENT_OPEN, RENDER_REPLAY_DIALOG_OPEN_POLLS,
									malloc(scene_size), scene_size, 1};
	assert(test.background_pixels != NULL);
	race_dialog_test = &test;
	static legacy_s8 replay_menu[] = "Replay options]}[Continue][Save Replay]";
	assert(show_race_dialog(DIALOG_TYPE_MENU, DIALOG_NO_BACKGROUND_SAVE, replay_menu,
							DIALOG_AUTO_POSITION, DIALOG_AUTO_POSITION, dialog_border_color, NULL,
							0) == DIALOG_FAILURE_RESULT);
	race_dialog_test = NULL;

	assert(test.stage == RACE_DIALOG_DONE);
	assert(memcmp(scene_pixels, test.background_pixels, scene_size) != 0);
	mouse_draw_opaque_check();
	assert(memcmp(race_dialog_pixels(), scene_pixels, scene_size) == 0);
	free(test.background_pixels);
	check_replay_menu_dialogs(scene_pixels, scene_size);
	free(scene_pixels);
	widescreen_set_racing(0);
	widescreen_set_enabled(0);
}

static legacy_u32 queue_cloud_at_bearing(legacy_s16 bearing)
{
	struct FRAME_CAMERA camera = {0};
	camera.yaw = (legacy_s16)((legacy_u16)(bearing - cloud_heading_offsets[0] - run_game_random) &
							  ANGLE_MASK);
	/* Keep the other clouds behind the camera so the queued primitives and bounds
	 * belong to the same authored cloud for every heading. */
	for (legacy_u16 cloud = 1; cloud < FRAME_DISTANT_SHAPE_COUNT; cloud++) {
		cloud_heading_offsets[cloud] = cloud_heading_offsets[0] + ANGLE_HALF_TURN - bearing;
	}
	frame_setup_projection(&camera, &rect_windshield);
	frame_cloud_rect = empty_rect;
	frame_draw_clouds(&camera, FRAME_SLOW_VIDEO_TRANSFORM_FLAG);
	return shape3d_queued_primitive_count();
}

static void check_widescreen_clouds(void)
{
	enum {
		CLOUD_OUTPUT_HEIGHT = 720,
		CLOUD_3_2_WIDTH = 1080,
		CLOUD_16_9_WIDTH = 1280,
		CLOUD_3_2_EDGE_ANGLE = 108,
		CLOUD_16_9_EDGE_ANGLE = 122,
		CLOUD_3_2_OFFSCREEN_ANGLE = 128,
		CLOUD_20_9_EDGE_ANGLE = 138,
		CLOUD_20_9_OFFSCREEN_ANGLE = 160
	};
	static const struct {
		legacy_s32 width;
		legacy_s16 edge_angle, offscreen_angle;
	} views[] = {{CLOUD_3_2_WIDTH, CLOUD_3_2_EDGE_ANGLE, CLOUD_3_2_OFFSCREEN_ANGLE},
				 {CLOUD_16_9_WIDTH, CLOUD_16_9_EDGE_ANGLE, CLOUD_20_9_EDGE_ANGLE},
				 {HIRES_MAX_WIDTH, CLOUD_20_9_EDGE_ANGLE, CLOUD_20_9_OFFSCREEN_ANGLE}};
	static const legacy_s16 directions[] = {-1, 1};
	legacy_s16 saved_offsets[FRAME_DISTANT_SHAPE_COUNT];
	memcpy(saved_offsets, cloud_heading_offsets, sizeof(saved_offsets));
	struct RACE_VIEWPORT_CACHE viewport = {0};
	widescreen_set_enabled(1);
	widescreen_set_racing(1);
	for (size_t view = 0; view < sizeof(views) / sizeof(views[0]); view++) {
		widescreen_set_output_size(views[view].width, CLOUD_OUTPUT_HEIGHT);
		race_update_viewport(&viewport, 0);
		assert(widescreen_active());
		for (size_t side = 0; side < sizeof(directions) / sizeof(directions[0]); side++) {
			legacy_s16 direction = directions[side];
			/* The cloud touches the actual viewport edge, beyond the 4:3 view.
			 * At 20:9 the center also lies beyond the legacy angular cutoff. */
			assert(queue_cloud_at_bearing(direction * views[view].edge_angle) > 0);
			if (direction < 0) {
				assert(frame_cloud_rect.left == rect_windshield.left);
			} else {
				assert(frame_cloud_rect.right == rect_windshield.right);
			}
			assert(queue_cloud_at_bearing(direction * views[view].offscreen_angle) == 0);
		}
		assert(queue_cloud_at_bearing(ANGLE_HALF_TURN) == 0);
	}
	widescreen_set_racing(0);
	widescreen_set_enabled(0);
	race_update_viewport(&viewport, 0);
	assert(queue_cloud_at_bearing(0) > 0);
	assert(queue_cloud_at_bearing(CLOUD_20_9_EDGE_ANGLE) == 0);
	memcpy(cloud_heading_offsets, saved_offsets, sizeof(saved_offsets));
	polyinfo_reset();
}

static void check_authoritative_event_visuals(void)
{
	assert(visual_clock_frozen == 0);
	visual_clock_ticks = dos_timer_get_realtime_counter();
	visual_clock_frozen = 1;
	struct GAMESTATE saved = state;
	legacy_s8 saved_camera = cameramode;
	legacy_s8 saved_follow = followOpponentFlag;
	static const legacy_s8 events[] = {CRASH_EVENT_NONE, CRASH_EVENT_COLLISION, CRASH_EVENT_WATER};
	static const legacy_s8 cameras[] = {CAMERA_MODE_COCKPIT, CAMERA_MODE_CUSTOM};
	for (legacy_u16 camera = 0; camera < sizeof(cameras) / sizeof(cameras[0]); camera++) {
		cameramode = cameras[camera];
		for (legacy_u16 target = 0; target < (gameconfig.game_opponenttype != 0 ? 2U : 1U);
			 target++) {
			followOpponentFlag = (legacy_s8)target;
			for (legacy_u16 confirmed = 0; confirmed < sizeof(events) / sizeof(events[0]);
				 confirmed++) {
				state.playerstate.car_crashBmpFlag = events[confirmed];
				state.opponentstate.car_crashBmpFlag = events[confirmed];
				state.game_pEndFrame = state.game_oEndFrame = state.game_frame - 3;
				struct GAMESTATE presentation = state;
				size_t expected_size;
				legacy_u8 *expected = capture_snapshot_pixels(&presentation, &expected_size);
				for (legacy_u16 old_event = 0; old_event < sizeof(events) / sizeof(events[0]);
					 old_event++) {
					struct GAMESTATE previous = state;
					previous.playerstate.car_crashBmpFlag = events[old_event];
					previous.opponentstate.car_crashBmpFlag = events[old_event];
					previous.game_pEndFrame = previous.game_oEndFrame = state.game_frame;
					if (events[old_event] != events[confirmed]) {
						/* A confirmed crash must snap both cars even at the old endpoint. */
						previous.playerstate.car_position.ly += 128;
						previous.opponentstate.car_position.ly += 128;
					}
					interpolate_and_check(&presentation, &previous, 0);
					assert(memcmp(&presentation.playerstate, &state.playerstate,
								  sizeof(state.playerstate)) == 0);
					assert(memcmp(&presentation.opponentstate, &state.opponentstate,
								  sizeof(state.opponentstate)) == 0);
					size_t actual_size;
					legacy_u8 *actual = capture_snapshot_pixels(&presentation, &actual_size);
					assert(actual_size == expected_size);
					assert(memcmp(actual, expected, actual_size) == 0);
					free(actual);
				}
				free(expected);
			}
		}
	}
	state = saved;
	cameramode = saved_camera;
	followOpponentFlag = saved_follow;
	visual_clock_frozen = 0;
}

static void initialize_loaded_race(void)
{
	replay_filename[0] = 0;
	gameconfigcopy = gameconfig;
	assert(track_setup() == 0);
	cvxptr = mmgr_alloc_resbytes("cvx", sizeof(struct GAMESTATE) * GAMESTATE_CHECKPOINT_COUNT);
	init_game_state(-1);
	viewport_bottom_cache = -1;
	run_game_random = LEGACY_S16_SHL(get_kevinrandom(), 3U);
	replaybar_toggle = 0;
	is_in_replay = 1;
	idle_expired = 0;
	cameramode = CAMERA_MODE_COCKPIT;
	game_replay_mode = REPLAY_MODE_PLAYBACK;
	detail_level = 0;
	slow_video_mgmt = slow_video_mgmt_copy = 1;
	assert(setup_player_cars_without_dashboard() == 0);
	kbormouse = 0;
	replay_playback_speed = REPLAY_PLAYBACK_NORMAL;
	race_exit_request = 1;
	game_replay_mode_copy = -1;
	frame_buffer_index = dashboard_buffer_index = 0;
	recording_limit_warning_requested = 0;
	dashb_toggle = 0;
	followOpponentFlag = 0;
	framespersec = gameconfig.game_framespersec;
	start_flag_animation = 500;
	rect_windshield = (struct RECTANGLE){0, 320, 0, 200};
	set_projection(35, 200 / 6, 320, 200);
	restore_gamestate(0);
	init_rect_arrays();
	full_redraw_frames_remaining = 1;
	/* This is an ordinary live renderer, with no archived dump stack emulation. */
	shape3d_set_legacy_render_stack(NULL, 0, 0, NULL);
}

static void initialize_replay(const legacy_s8 *name)
{
	assert(file_load_replay("", name) == 0);
	initialize_loaded_race();
}

legacy_s16 stuntsmain(legacy_s16 argc, legacy_s8 *argv[])
{
	legacy_s16 positional_argc = argc;
	legacy_u8 expected_video_mode = SDL3_VIDEO_MODE_VGA;
	if (argc == RENDER_REPLAY_SHORT_ARGUMENT_COUNT + 1 ||
		argc == RENDER_REPLAY_LONG_ARGUMENT_COUNT + 1) {
		const legacy_char *option = (const legacy_char *)argv[argc - 1];
		assert(strncmp(option, RENDER_REPLAY_VIDEO_MODE_PREFIX,
					   sizeof(RENDER_REPLAY_VIDEO_MODE_PREFIX) - 1U) == 0);
		const legacy_char *value = option + sizeof(RENDER_REPLAY_VIDEO_MODE_PREFIX) - 1U;
		if (strcmp(value, "ega") == 0) {
			expected_video_mode = SDL3_VIDEO_MODE_EGA;
		} else if (strcmp(value, "cga") == 0) {
			expected_video_mode = SDL3_VIDEO_MODE_CGA;
		} else if (strcmp(value, "tandy") == 0) {
			expected_video_mode = SDL3_VIDEO_MODE_TANDY;
		} else {
			assert(strcmp(value, "vga") == 0);
		}
		positional_argc--;
	}
	assert(positional_argc == RENDER_REPLAY_SHORT_ARGUMENT_COUNT ||
		   positional_argc == RENDER_REPLAY_LONG_ARGUMENT_COUNT);
	legacy_s16 mode = (legacy_s16)atoi((const legacy_char *)argv[3]);
	legacy_u16 limit = (legacy_u16)atoi((const legacy_char *)argv[4]);
	assert(mode >= 0 && mode <= RENDER_REPLAY_ADAPTIVE_MODE);
	legacy_u16 landing_start = (legacy_u16)atoi((const legacy_char *)argv[5]);
	legacy_u16 landing_end = (legacy_u16)atoi((const legacy_char *)argv[6]);
	legacy_u16 settling_start = positional_argc == RENDER_REPLAY_LONG_ARGUMENT_COUNT
									? (legacy_u16)atoi((const legacy_char *)argv[7])
									: 0;
	legacy_u16 settling_end = positional_argc == RENDER_REPLAY_LONG_ARGUMENT_COUNT
								  ? (legacy_u16)atoi((const legacy_char *)argv[8])
								  : 0;
	/* Preserve the optional real startup flag so parsing and renderer setup
	 * are exercised before comparing the authoritative replay output. */
	init_main(argc, argv);
	assert(sdl3_video_mode_selected == expected_video_mode);
	init_div0();
	init_row_tables();
	mainresptr = file_load_resfile("main");
	fontdefptr = file_load_resource(0, "fontdef.fnt");
	fontnptr = file_load_resource(0, "fontn.fnt");
	font_set_fontdef();
	init_polyinfo();
	init_trackdata();
	reset_race_loop_state();
	init_kevinrandom("kevin");
	initialize_replay(argv[1]);
	if (limit == 0 || limit > gameconfig.game_recordedframes) {
		limit = gameconfig.game_recordedframes;
	}
	legacy_u8 *recording = malloc(gameconfig.game_recordedframes);
	assert(recording != NULL);
	memcpy(recording, replay_input_buffer, gameconfig.game_recordedframes);
	FILE *output = fopen((const legacy_char *)argv[2], "wb");
	assert(output != NULL);
	struct GAMESTATE previous = state;
	legacy_u32 extra_frames = 0;
	legacy_u16 landing_interpolations = 0;
	legacy_u16 settling_interpolations = 0;
	for (legacy_u16 tick = 0; tick <= limit; tick++) {
		assert((legacy_u16)state.game_frame == tick);
		legacy_s16 enhanced = mode == 1 || mode == RENDER_REPLAY_ADAPTIVE_MODE ||
							  (mode == 2 && (tick / 17U) % 2U != 0);
		if (enhanced != renderer_active) {
			assert(handle_ingame_kb_shortcuts(KEY_F12) != 0);
		}
		if (mode == RENDER_REPLAY_ADAPTIVE_MODE) {
			/* Sweep every reduction and recovery state independently of host speed. */
			frame_hires_adaptive.quality = tick % (FRAME_HIRES_ADAPTIVE_MAX_QUALITY + 1U);
			hires_set_render_scale(frame_hires_adaptive_render_scale(&frame_hires_adaptive));
		}
		/* Cover each camera and both targets without modifying recorded input. */
		cameramode = (legacy_s8)((tick / 29U) % CAMERA_MODE_COUNT);
		if (settling_end != 0 && tick >= settling_start && tick <= settling_end) {
			cameramode = CAMERA_MODE_COCKPIT;
		}
		followOpponentFlag = gameconfig.game_opponenttype != 0 && (tick / 13U) % 2U != 0;
		if (enhanced != 0 && tick == 30) {
			check_authoritative_event_visuals();
		}
		if (enhanced != 0 && tick != 0) {
			legacy_u16 count = HIRES_PRESENTATION_RATE / gameconfig.game_framespersec;
			struct GAMESTATE last;
			interpolate_and_check(&last, &previous, 0);
			/* Match production: sample the completed interval in 60 Hz slots,
			 * starting at one third for 20 Hz physics and ending at its endpoint. */
			for (legacy_u16 frame = 1; frame <= count; frame++) {
				struct GAMESTATE interpolated;
				legacy_u32 fraction = (FRAME_INTERPOLATION_ONE * frame) / count;
				interpolate_and_check(&interpolated, &previous, fraction);
				/* Render poses, suspension and cameras may only move toward the
				 * next confirmed endpoint, including landings and loop exits. */
				check_state_blend(&interpolated, &previous, &last);
				if (frame == 1 && tick % 31U == 0 && tick < gameconfig.game_recordedframes) {
					legacy_s8 future_input = replay_input_buffer[tick];
					replay_input_buffer[tick] = (legacy_s8) ~(legacy_u8)future_input;
					struct GAMESTATE altered_future;
					interpolate_and_check(&altered_future, &previous, fraction);
					replay_input_buffer[tick] = future_input;
					assert(memcmp(&altered_future, &interpolated, sizeof(interpolated)) == 0);
				}
				if (frame < count && landing_end != 0 && tick >= landing_start &&
					tick <= landing_end) {
					/* Known poses above the level road cannot blend below it. */
					if (previous.playerstate.car_position.ly >= 0 &&
						state.playerstate.car_position.ly >= 0) {
						assert(interpolated.playerstate.car_position.ly >= 0);
					}
					landing_interpolations++;
				}
				if (frame < count && settling_end != 0 && tick >= settling_start &&
					tick <= settling_end) {
					settling_interpolations++;
				}
				render_and_check(&interpolated);
				last = interpolated;
				if (frame < count) {
					extra_frames++;
				}
			}
			assert(memcmp(&last, &state, sizeof(state)) == 0);
		} else {
			render_and_check(NULL);
		}
		legacy_u8 bytes[GAMESTATE_SERIALIZED_SIZE];
		assert(gamestate_serialize(bytes, &state) == sizeof(bytes));
		assert(fwrite(bytes, 1, sizeof(bytes), output) == sizeof(bytes));
		legacy_s8 seed[GAMESTATE_RANDOM_SEED_SIZE];
		get_kevinrandom_seed(seed);
		assert(fwrite(seed, 1, sizeof(seed), output) == sizeof(seed));
		assert(memcmp(recording, replay_input_buffer, gameconfig.game_recordedframes) == 0);
		if (tick < limit) {
			previous = state;
			update_gamestate();
		}
	}
	assert(mode == 0 ? extra_frames == 0 : extra_frames != 0);
	if (mode == 1 && landing_end != 0) {
		assert(landing_interpolations != 0);
	}
	if (mode == 1 && settling_end != 0) {
		assert(settling_interpolations != 0);
	}
	printf("mode %d: %" LEGACY_PRIu32 " interpolated extra frames (%u landing, %u loop exit, "
		   "%" LEGACY_PRIu32 " trackside-cut samples)\n",
		   mode, extra_frames, landing_interpolations, settling_interpolations,
		   trackside_follow_samples);
	assert(fclose(output) == 0);
	free(recording);
	if (mode == RENDER_REPLAY_ADAPTIVE_MODE && expected_video_mode == SDL3_VIDEO_MODE_VGA) {
		check_widescreen_race_dialogs();
		check_widescreen_clouds();
	}
	/* Match pixldump shutdown: this fixture never loaded dashboard resources. */
	call_exitlist();
	return 0;
}
