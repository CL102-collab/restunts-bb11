/* Startup timing, option handling, menu actions and race cleanup use traces
 * captured from the pre-refactor implementation with stubbed DOS endpoints. */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <setjmp.h>
#include "../c/restunts.c"
#include "../c/startup.c"
#include "extended-replay-test-stubs.h"
#undef printf
#undef strlen
#undef strcmp
#undef strcpy
#undef memcpy
void ghost_clear(void)
{
}

static legacy_u32 trace_hash = UINT32_C(2166136261);
static legacy_u32 timer_calls, status_calls;
static legacy_u32 geometry_ticks, clear_ticks, partial_ticks;
static legacy_s16 audio_failure;
static legacy_u16 valid_game_version = 1;
static legacy_u16 startup_error_calls, startup_cleanup_calls;
static legacy_u16 startup_audio_calls, startup_video_calls;
static legacy_s16 startup_exit_status;
static jmp_buf exit_jump;
legacy_u8 fps_display_enabled;
legacy_u8 mph_display_enabled;
static legacy_u8 expected_fps_display_enabled;
static legacy_u32 startup_fps_reset_calls;

void frame_fps_reset(void)
{
	++startup_fps_reset_calls;
}

legacy_s16 dos_write_stderr(const legacy_s8 *text, legacy_u16 length)
{
	assert(text != NULL);
	return length;
}

#ifdef RESTUNTS_SDL3
legacy_u8 renderer_active;
static legacy_s32 startup_render_enabled;
static legacy_s32 startup_widescreen_enabled;
static legacy_u32 startup_widescreen_calls;
static legacy_u32 startup_widescreen_before_video_calls;

void widescreen_set_enabled(legacy_s32 enabled)
{
	assert(enabled == 0 || enabled == 1);
	startup_widescreen_enabled = enabled;
	startup_widescreen_before_video_calls = startup_video_calls;
	++startup_widescreen_calls;
}

static legacy_s32 startup_render_scale = HIRES_SCALE;
static legacy_u16 expected_hypervision_preset;
static legacy_u8 expected_hypervision_enabled;
static legacy_s32 startup_audio_driver_loaded;
static legacy_u8 startup_configured_sound_mode;
static legacy_u8 startup_configured_sound_disabled;
static const legacy_char *startup_configured_rom_directory;
static const legacy_char *startup_configured_mt32_model;
static legacy_u8 startup_video_mode = SDL3_VIDEO_MODE_VGA;
static legacy_u32 startup_video_mode_set_calls;
static legacy_u32 startup_video_mode_before_video_calls;

void sdl3_video_set_startup_mode(legacy_u8 mode)
{
	assert(mode == SDL3_VIDEO_MODE_VGA || mode == SDL3_VIDEO_MODE_EGA || mode == SDL3_VIDEO_MODE_CGA
#ifndef __DJGPP__
		   || mode == SDL3_VIDEO_MODE_TANDY
#endif
	);
	startup_video_mode = mode;
	startup_video_mode_before_video_calls = startup_video_calls;
	++startup_video_mode_set_calls;
}

void sdl3_audio_configure(legacy_u8 mode, const legacy_char *directory, const legacy_char *model,
						  legacy_u8 disabled)
{
	startup_configured_sound_mode = mode;
	startup_configured_sound_disabled = disabled;
	startup_configured_rom_directory = directory;
	startup_configured_mt32_model = model;
}
static legacy_s32 startup_ogg_music_enabled;
static legacy_s32 expected_ogg_music_enabled;
static legacy_u32 startup_ogg_set_calls;
#ifdef STARTUP_MULTI_CORE_PREFIX
static legacy_u8 startup_multi_core_enabled = STARTUP_MULTI_CORE_OFF;
static legacy_u32 startup_multi_core_set_calls;

void hires_render_workers_set_enabled(legacy_u8 enabled)
{
	assert(enabled == STARTUP_MULTI_CORE_OFF || enabled == STARTUP_MULTI_CORE_ON);
	startup_multi_core_enabled = enabled;
	++startup_multi_core_set_calls;
}
#endif
#ifdef STARTUP_FULLSCREEN_PREFIX
static legacy_u8 startup_fullscreen_enabled = SDL3_STARTUP_FULLSCREEN_OFF;
static legacy_u32 startup_fullscreen_set_calls;
static legacy_u32 startup_fullscreen_before_video_calls;

void sdl3_video_set_startup_fullscreen(legacy_u8 enabled)
{
	assert(enabled == SDL3_STARTUP_FULLSCREEN_OFF || enabled == SDL3_STARTUP_FULLSCREEN_ON);
	startup_fullscreen_enabled = enabled;
	startup_fullscreen_before_video_calls = startup_video_calls;
	++startup_fullscreen_set_calls;
}
#endif
#ifdef STARTUP_VIRTUAL_KEYBOARD_OPTION
static legacy_u8 startup_virtual_keyboard_enabled;

void sdl3_soft_keyboard_enable(legacy_u8 enabled)
{
	startup_virtual_keyboard_enabled = enabled;
}
#endif
#ifdef STARTUP_INPUT_METHOD_PREFIX
static enum SDL3_DRIVING_INPUT startup_driving_mode;
static legacy_u8 startup_joystick_enabled;

void sdl3_input_set_driving_mode(enum SDL3_DRIVING_INPUT mode)
{
	startup_driving_mode = mode;
}

void dos_joystick_set_enabled(legacy_u8 enabled)
{
	startup_joystick_enabled = enabled;
}
#endif
#ifdef STARTUP_CONTROLLER_BINDINGS
static struct CONTROLLER_BINDINGS startup_applied_bindings;
static legacy_u32 startup_bindings_calls;

void sdl3_input_set_controller_bindings(const struct CONTROLLER_BINDINGS *bindings)
{
	++startup_bindings_calls;
	if (bindings == NULL) {
		controller_bindings_reset(&startup_applied_bindings);
	} else {
		startup_applied_bindings = *bindings;
	}
}
#endif
#ifndef __ANDROID__
static legacy_u8 startup_controller_vibration_enabled = 1;
static legacy_u32 startup_controller_vibration_set_calls;

void sdl3_controller_set_vibration_enabled(legacy_u8 enabled)
{
	assert(enabled == 0 || enabled == 1);
	startup_controller_vibration_enabled = enabled;
	++startup_controller_vibration_set_calls;
}
#endif
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
static legacy_u8 startup_control_layout_visible = STARTUP_CONTROL_LAYOUT_ON;
static legacy_u32 startup_control_layout_set_calls;

void sdl3_touch_set_layout_visible(legacy_u8 visible)
{
	assert(visible == STARTUP_CONTROL_LAYOUT_OFF || visible == STARTUP_CONTROL_LAYOUT_ON);
	startup_control_layout_visible = visible;
	++startup_control_layout_set_calls;
}
#endif

void sdl3_music_set_enabled(legacy_s32 enabled)
{
	assert(startup_audio_driver_loaded);
	startup_audio_driver_loaded = 0;
	startup_ogg_music_enabled = enabled;
	++startup_ogg_set_calls;
}

void hires_set_enabled(legacy_s32 enabled)
{
	startup_render_enabled = enabled;
	startup_render_scale = HIRES_SCALE;
}

void hires_set_render_scale(legacy_s32 scale)
{
	assert(startup_render_enabled != 0);
	startup_render_scale = scale;
}

static void check_startup_hypervision(void)
{
	if (expected_hypervision_enabled != 0) {
		assert(renderer_active != 0 && startup_render_enabled != 0);
		assert(frame_hires_adaptive.preset == expected_hypervision_preset);
		assert(startup_render_scale == frame_hires_adaptive_render_scale(&frame_hires_adaptive));
	}
}
#endif

static void trace(legacy_u32 value)
{
	for (legacy_u32 i = 0; i < 4; i++) {
		trace_hash = (trace_hash ^ (value & 255U)) * UINT32_C(16777619);
		value >>= 8;
	}
}
void kb_init_interrupt(void)
{
	trace(1);
}
void dos_kb_clear_numlock(void)
{
	trace(2);
}
legacy_s16 kb_call_readchar_callback(void)
{
	trace(3);
	return 0;
}
void kb_reg_callback(legacy_s16 code, void(far *callback)(void))
{
	void (*callbacks[])(void) = {show_graphic_levels_menu,	calibrate_joystick_driving,
								 select_keyboard_driving,	toggle_music_with_dialog,
								 show_pause_dialog,			show_exit_to_dos_dialog,
								 toggle_effects_with_dialog};
	trace(4);
	trace(code);
	for (legacy_u32 i = 0; i < 7; i++) {
		if (callback == callbacks[i]) {
			trace(i);
			return;
		}
	}
	assert(0);
}
void show_graphic_levels_menu(void)
{
	assert(0);
}
void calibrate_joystick_driving(void)
{
	assert(0);
}
void select_keyboard_driving(void)
{
	assert(0);
}
void toggle_music_with_dialog(void)
{
	assert(0);
}
void show_pause_dialog(void)
{
	assert(0);
}
void show_exit_to_dos_dialog(void)
{
	assert(0);
}
void toggle_effects_with_dialog(void)
{
	assert(0);
}
void init_video_geometry_flags(void)
{
	trace(5);
}
void mmgr_init_conventional_arena(void)
{
	trace(6);
}
legacy_u16 file_game_version_matches(void)
{
	return valid_game_version;
}
void dos_show_startup_error(const legacy_s8 *message)
{
	assert(strstr((const legacy_char *)message, "Broderbund Stunts 1.1 (Feb 12 1991)") != 0);
	startup_error_calls++;
}
void call_exitlist(void)
{
	startup_cleanup_calls++;
}
void audio_allocate_car_state_records(void)
{
	startup_audio_calls++;
	trace(7);
}
void dos_video_set_mode_13h(void)
{
#ifdef RESTUNTS_SDL3
	assert(startup_video_mode_before_video_calls == startup_video_calls);
	assert(startup_widescreen_before_video_calls == startup_video_calls);
#endif
#ifdef STARTUP_FULLSCREEN_PREFIX
	assert(startup_fullscreen_before_video_calls == startup_video_calls);
#endif
	startup_video_calls++;
#ifdef RESTUNTS_SDL3
	check_startup_hypervision();
#endif
	assert(fps_display_enabled == expected_fps_display_enabled);
	trace(8);
}
void dos_video_set_mode4(void)
{
	trace(9);
}
void dos_timer_setup_interrupt(void)
{
	trace(10);
}
void sprite_select_screen_and_clear(void)
{
	trace(11);
}
legacy_s16 dos_mouse_init(legacy_s16 width, legacy_s16 height)
{
	trace(12);
	trace(width);
	trace(height);
	return 0;
}
legacy_s16 audio_load_dos_driver(const legacy_s8 *name, legacy_s16 a, legacy_s16 b)
{
	trace(13);
	trace(name[0]);
	trace(name[1]);
	trace(a);
	trace(b);
#ifdef RESTUNTS_SDL3
	startup_audio_driver_loaded = audio_failure == 0;
	/* Mirror real driver initialization resetting the source preference. */
	startup_ogg_music_enabled = 0;
#endif
	return audio_failure;
}
void dos_timer_shutdown(void)
{
	trace(14);
}
void dos_process_exit(legacy_s16 status)
{
	startup_exit_status = status;
	trace(15);
	trace(status);
	longjmp(exit_jump, 1);
}
legacy_s16 audio_toggle_music(void)
{
	trace(16);
	return 0;
}
legacy_s16 audio_toggle_effects(void)
{
	trace(17);
	return 0;
}
legacy_s16 show_disk_error_dialog(void)
{
	assert(0);
	return 0;
}
void dos_set_critical_error_handler(legacy_s16(far *callback)(void))
{
	assert(callback == show_disk_error_dialog);
	trace(18);
}
void load_palandcursor(void)
{
	trace(19);
}
void sprite_select_screen(void)
{
	trace(20);
}
void sprite_set_target_clip_bounds(legacy_u16 left, legacy_u16 right, legacy_u16 top,
								   legacy_u16 bottom)
{
	trace(21);
	trace(left);
	trace(right);
	trace(top);
	trace(bottom);
}
void sprite_clear_target(legacy_u8 color)
{
	trace(22);
	trace(color);
}
legacy_u32 timer_get_delta_alt(void)
{
	trace(23);
	switch (timer_calls++) {
		case 0:
			return 99;
		case 1:
			return clear_ticks;
		case 2:
			return partial_ticks;
		default:
			assert(timer_calls == 4);
			return geometry_ticks;
	}
}
legacy_s16 dos_video_get_status(void)
{
	trace(24);
	return status_calls++ & 1;
}
legacy_s16 _rand(void)
{
	trace(25);
	return 19;
}
legacy_s16 get_kevinrandom(void)
{
	trace(26);
	return 21;
}
static legacy_u32 menu_scenario, menu_calls, intro_calls, game_calls, score_calls;
static legacy_s32 expected_initial_intro_calls = -1;
static legacy_u8 menu_track_data[REPLAY_TRACK_SIZE];
static legacy_s8 backup_memory[REPLAY_TRACK_SIZE + 162];
static legacy_s8 menu_resource[64];
static legacy_u8 checkpoint_memory[32];

static void trace_text(const legacy_s8 *text)
{
	while (*text) {
		trace((legacy_u8)*text++);
	}
	trace(0);
}
void *_memcpy(void *destination, const void *source, legacy_u16 count)
{
	return memcpy(destination, source, count);
}
void dos_install_divide_error_handler(void)
{
	trace(30);
}
void init_row_tables(void)
{
	trace(31);
}
void far *file_load_resfile(const legacy_s8 *name)
{
	trace(32);
	trace_text(name);
	return menu_resource;
}
void far *file_load_resource(legacy_s16 type, const legacy_s8 *name)
{
	trace(33);
	trace(type);
	trace_text(name);
	return menu_resource;
}
void font_set_fontdef(void)
{
	trace(34);
}
void init_polyinfo(void)
{
	trace(35);
}
void init_trackdata(void)
{
	trace(36);
}
void reset_race_loop_state(void)
{
	trace(37);
}
void init_kevinrandom(const legacy_s8 *seed)
{
	trace(38);
	trace_text(seed);
}
legacy_s16 input_do_checking(legacy_s16 ticks)
{
	trace(39);
	trace(ticks);
	return 0;
}
void mouse_draw_opaque_check(void)
{
	trace(40);
}
void ensure_file_exists(legacy_s16 disk)
{
	trace(41);
	trace(disk);
}
void file_build_path(const legacy_s8 *directory, const legacy_s8 *name, const legacy_s8 *ext,
					 legacy_s8 *destination)
{
	trace(42);
	trace_text(directory);
	trace_text(name);
	trace_text(ext);
	strcpy((legacy_char *)destination, "fixture.trk");
}
void far *file_read_fatal(const legacy_s8 *name, void far *destination)
{
	trace(43);
	trace_text(name);
	assert(destination == menu_track_data);
	return destination;
}
legacy_s16 run_intro_looped(void)
{
#ifdef RESTUNTS_SDL3
	check_startup_hypervision();
	assert(startup_ogg_music_enabled == expected_ogg_music_enabled);
#endif
	assert(fps_display_enabled == expected_fps_display_enabled);
	trace(44);
	assert(intro_calls < 3);
	if (expected_initial_intro_calls >= 0) {
		intro_calls++;
		return menu_calls == 0 ? 0 : 27;
	}
	return ++intro_calls == 1 ? 0 : 27;
}
legacy_s8 far *locate_text_res(legacy_s8 far *resource, const legacy_s8 *name)
{
	assert(resource == menu_resource);
	trace(45);
	trace_text(name);
	return menu_resource;
}
legacy_u16 show_dialog(legacy_s16 type, legacy_s16 save, void far *text, legacy_u16 x, legacy_u16 y,
					   legacy_s16 color, legacy_s16 *flags, legacy_s16 selected)
{
	assert(text == menu_resource);
	assert(flags == 0);
	trace(46);
	trace(type);
	trace(save);
	trace(x);
	trace(y);
	trace(color);
	trace(selected);
	return 1;
}
void dos_audio_shutdown(void)
{
	trace(47);
}
void kb_exit_handler(void)
{
	trace(48);
}
void dos_kb_set_numlock(void)
{
	trace(49);
}
void dos_video_set_mode7(void)
{
	trace(50);
}
void file_load_audiores(const legacy_s8 *song, const legacy_s8 *voice, const legacy_s8 *id)
{
	trace(51);
	trace_text(song);
	trace_text(voice);
	trace_text(id);
	is_audioloaded = 1;
}
legacy_s8 run_menu(void)
{
	/* The menu now owns music loading as well as its deferred playback. */
	if (is_audioloaded == 0) {
		file_load_audiores("skidslct", "skidms", "SLCT");
	}
#ifdef RESTUNTS_SDL3
	check_startup_hypervision();
#endif
#ifdef RESTUNTS_SDL3
	assert(startup_ogg_music_enabled == expected_ogg_music_enabled);
#endif
	assert(fps_display_enabled == expected_fps_display_enabled);
	legacy_u32 call = menu_calls++;
	trace(52);
	assert(menu_calls < 10);
	if (expected_initial_intro_calls >= 0) {
		assert(menu_calls == 1);
		assert(intro_calls == (legacy_u32)expected_initial_intro_calls);
		if (expected_initial_intro_calls == 0) {
			/* A zero Y makes the waiting dialog draw above the screen. */
			assert(waitflag == 180);
		}
		assert(is_audioloaded != 0);
		return -1;
	}
	if (menu_scenario & 1) {
		idle_expired = 1;
	}
	static const legacy_s8 actions[] = {1, 2, 3, 4, 7, 0, -1};
	return actions[call];
}
void audio_unload(void)
{
	trace(53);
	is_audioloaded = 0;
}
void check_input(void)
{
	trace(54);
}
void show_waiting(void)
{
	trace(55);
}
void run_car_menu(legacy_s8 *id, legacy_s8 *material, legacy_s8 *transmission, legacy_u16 opponent)
{
	trace(56);
	trace(id[0]);
	trace(*material);
	trace(*transmission);
	trace(opponent);
	*material = 3;
}
void run_opponent_menu(void)
{
	trace(57);
	gameconfig.game_opponenttype = 2;
}
void run_tracks_menu(legacy_s16 reload)
{
	trace(58);
	trace(reload);
}
legacy_u16 run_option_menu(void)
{
	trace(59);
	return menu_scenario & 2;
}
legacy_s16 track_setup(void)
{
	trace(60);
	return menu_scenario & 4;
}
const legacy_s8 *file_find(const legacy_s8 *query)
{
#ifdef RESTUNTS_SDL3
	/* The new format fallback probes the already-present legacy fixture.
	 * Keep that admission check outside the historical menu trace. */
	if (strcmp((const legacy_char *)query, "fixture.trk") == 0) {
		return query;
	}
#endif
	trace(61);
	trace_text(query);
	return menu_scenario & 4 ? 0 : (legacy_s8 *)"tedit.trk";
}
void fatal_error(const legacy_s8 *format, ...)
{
	(void)format;
	assert(0);
}
void far *mmgr_alloc_resbytes(const legacy_s8 *name, legacy_s32 size)
{
	trace(62);
	trace_text(name);
	trace(size);
	return checkpoint_memory;
}
void init_game_state(legacy_s16 mode)
{
	trace(63);
	trace(mode);
}
void run_game(void)
{
	trace(64);
	trace(gameconfig.game_recordedframes);
	trace(replay_recording_flags);
	assert(++game_calls < 8);
	gameconfig.game_recordedframes = 77;
	replay_recording_flags = menu_scenario & 8 ? 0 : 1;
	menu_track_data[0] = 222;
	track_directory[0] = 'X';
	replay_directory[0] = 'Y';
}
legacy_u16 end_hiscore(void)
{
	trace(65);
	return score_calls++ < 2 ? score_calls - 1 : 2;
}
void mmgr_release(void far *pointer)
{
	assert(pointer == checkpoint_memory);
	trace(66);
}

static void test_menu_lifecycle(void)
{
	legacy_s8 *arguments[] = {(legacy_s8 *)"game"};
	for (menu_scenario = 0; menu_scenario < 16; menu_scenario++) {
		trace(1000 + menu_scenario);
		memset(&gameconfig, 0, sizeof(gameconfig));
		for (legacy_u32 i = 0; i < REPLAY_TRACK_SIZE; i++) {
			menu_track_data[i] = (legacy_u8)i;
		}
		track_element_map = menu_track_data;
		track_and_directory_backup = backup_memory;
		memset(track_directory, 0, 81);
		memset(replay_directory, 0, 81);
		track_directory[0] = 'A';
		replay_directory[0] = 'B';
		menu_calls = intro_calls = game_calls = score_calls = 0;
		timer_calls = status_calls = 0;
		audio_failure = 0;
		is_audioloaded = 0;
		replay_recording_flags = 0;
		geometry_ticks = 55;
		clear_ticks = 15;
		partial_ticks = 16;
		trace(run_main_menu_loop(1, arguments));
		trace(menu_calls);
		trace(intro_calls);
		trace(game_calls);
		trace(score_calls);
		for (legacy_u32 i = 0; i < REPLAY_TRACK_SIZE; i++) {
			trace(menu_track_data[i]);
		}
		trace(track_directory[0]);
		trace(replay_directory[0]);
		trace(gameconfig.game_recordedframes);
		trace(gameconfigcopy.game_recordedframes);
	}
}

static void test_startup_intro_option(void)
{
	static legacy_s8 *arguments[][5] = {
		{(legacy_s8 *)"game", (legacy_s8 *)"--nointro"},
		{(legacy_s8 *)"game", (legacy_s8 *)"/ns", (legacy_s8 *)"--nointro", (legacy_s8 *)"/sSB"},
		{(legacy_s8 *)"game", (legacy_s8 *)"--nointro", (legacy_s8 *)"/ns", (legacy_s8 *)"/nd"},
		{(legacy_s8 *)"game", (legacy_s8 *)"--nointro", (legacy_s8 *)"--nointro"},
		{(legacy_s8 *)"game", (legacy_s8 *)"/no"},
		{(legacy_s8 *)"game", (legacy_s8 *)"--nointrox"},
		{(legacy_s8 *)"game", (legacy_s8 *)"nointro"},
		{(legacy_s8 *)"game", (legacy_s8 *)"/nointro"},
		{(legacy_s8 *)"game", (legacy_s8 *)"-nointro"},
		{(legacy_s8 *)"game", (legacy_s8 *)"--NOINTRO"},
		{(legacy_s8 *)"game"},
	};
	static const legacy_s16 counts[] = {2, 4, 4, 3, 2, 2, 2, 2, 2, 2, 1};
	for (legacy_u32 scenario = 0; scenario < sizeof(counts) / sizeof(counts[0]); scenario++) {
		expected_initial_intro_calls = scenario < 4 ? 0 : 1;
		waitflag = 0;
		menu_calls = intro_calls = game_calls = score_calls = 0;
		timer_calls = status_calls = 0;
		audio_failure = 0;
		is_audioloaded = 0;
		track_element_map = menu_track_data;
		geometry_ticks = 55;
		clear_ticks = 15;
		partial_ticks = 16;
		assert(run_main_menu_loop(counts[scenario], arguments[scenario]) == 1);
		assert(menu_calls == 1);
		assert(intro_calls == (legacy_u32)expected_initial_intro_calls + 1);
		assert(game_calls == 0);
	}
	expected_initial_intro_calls = -1;
}

static void test_startup_physics_options(void)
{
	legacy_s8 *arguments[] = {
		(legacy_s8 *)"game",	 (legacy_s8 *)"--nointro", (legacy_s8 *)"--PG:OFF",
		(legacy_s8 *)"--LC:OFF", (legacy_s8 *)"--LCB:OFF", (legacy_s8 *)"--pg:on",
		(legacy_s8 *)"--lc:on",	 (legacy_s8 *)"--lcb:on",  (legacy_s8 *)"--LCB:OFF"};
	static const legacy_s16 counts[] = {2, 3, 4, 5, 6, 7, 8, 9, 2};
	static const legacy_u16 expected_speeds[] = {17757, 15573, 15573, 15573, 17757,
												 17757, 17757, 17757, 17757};
	static const legacy_s16 expected_crossings[] = {100, 100, 0, 0, 0, 100, 100, 100, 100};
	const legacy_s16 cornering_angle = -7;
	const legacy_u8 cornering_shift = 2;
	const legacy_s16 original_cornering_response = -2;
	const legacy_s16 symmetric_cornering_response = -1;
	const legacy_s16 expected_cornering_responses[] = {
		original_cornering_response,  original_cornering_response,	original_cornering_response,
		symmetric_cornering_response, symmetric_cornering_response, symmetric_cornering_response,
		original_cornering_response,  symmetric_cornering_response, original_cornering_response};
	for (legacy_u32 scenario = 0; scenario < sizeof(counts) / sizeof(counts[0]); scenario++) {
		timer_calls = status_calls = 0;
		audio_failure = 0;
		init_main(counts[scenario], arguments);

		/* An Indy-mass car must decelerate under net drag only with --pg:off. */
		struct SIMD simd = {0};
		struct CARSTATE car = {0};
		legacy_s16 drag[64] = {0};
		drag[16000U >> 10] = 512;
		simd.car_mass = 15;
		simd.num_gears = 5;
		simd.idle_rpm = 1000;
		simd.max_rpm = 12000;
		simd.aerorestable = drag;
		car.car_transmission = TRANSMISSION_MANUAL;
		car.car_current_gear = 1;
		car.car_currpm = 1000;
		car.car_gearratio = 4096;
		car.car_gearratioshr8 = 16;
		car.car_sumSurfRearWheels = 2;
		car.car_sumSurfAllWheels = 4;
		car.car_rev_speed = car.car_actual_speed = 16000;
		framespersec = GAME_FRAME_RATE_NORMAL;
		update_car_speed(INPUT_ACCELERATE_FLAG, PLAYER_CAR_INDEX, &car, &simd);
		assert(car.car_actual_speed == expected_speeds[scenario]);

		/* Collision mode must be configured independently of the power gear option. */
		struct VECTOR first = {100, 200, -100};
		struct VECTOR second = {-100, -200, 100};
		struct VECTOR result;
		interpolate_collision_at_z(&first, &second, &result, 0);
		assert(result.x == expected_crossings[scenario]);
		assert(result.y == expected_crossings[scenario] * 2);
		assert(result.z == 0);

		/* Cornering mode must stay independent of the power gear and collision options. */
		assert(scale_cornering_angle(cornering_angle, cornering_shift) ==
			   expected_cornering_responses[scenario]);
	}
}

static void test_startup_owoot_options(void)
{
	static legacy_s8 *arguments[][3] = {
		{(legacy_s8 *)"game"},
		{(legacy_s8 *)"game", (legacy_s8 *)"--owoot"},
		{(legacy_s8 *)"game", (legacy_s8 *)"--owoot:on"},
		{(legacy_s8 *)"game", (legacy_s8 *)"--OWOOT:OFF"},
		{(legacy_s8 *)"game", (legacy_s8 *)"--owoot:off", (legacy_s8 *)"--owoot:on"},
		{(legacy_s8 *)"game", (legacy_s8 *)"--owoot:on", (legacy_s8 *)"--owoot:off"},
		{(legacy_s8 *)"game", (legacy_s8 *)"--owoot:off", (legacy_s8 *)"--owoot"},
		{(legacy_s8 *)"game", (legacy_s8 *)"--owoot:on", (legacy_s8 *)"--owoot:invalid"},
		{(legacy_s8 *)"game"},
	};
	static const legacy_s16 counts[] = {1, 2, 2, 2, 3, 3, 3, 3, 1};
	static const legacy_s16 expected_enabled[] = {0, 1, 1, 0, 1, 0, 1, 1, 0};
	owoot_enabled = 1;
	for (legacy_u32 scenario = 0; scenario < sizeof(counts) / sizeof(counts[0]); scenario++) {
		timer_calls = status_calls = 0;
		audio_failure = 0;
		init_main(counts[scenario], arguments[scenario]);
		assert(owoot_enabled == expected_enabled[scenario]);
	}
}

static void reset_startup_hypervision(void)
{
#ifdef RESTUNTS_SDL3
	renderer_active = 0;
	startup_render_enabled = 0;
	startup_render_scale = HIRES_SCALE;
	expected_hypervision_preset = FRAME_HIRES_ADAPTIVE_PRESET_AUTO;
	expected_hypervision_enabled = 0;
	frame_hires_adaptive_reset(&frame_hires_adaptive);
#endif
	timer_calls = status_calls = 0;
	audio_failure = 0;
}

static void expect_startup_option_error(legacy_s16 count, legacy_s8 *arguments[])
{
	reset_startup_hypervision();
#ifdef RESTUNTS_SDL3
	legacy_u32 before_video_mode_calls = startup_video_mode_set_calls;
	legacy_u32 before_widescreen_calls = startup_widescreen_calls;
	legacy_s32 before_widescreen_enabled = startup_widescreen_enabled;
	legacy_u8 before_video_mode = startup_video_mode;
#endif
#ifdef STARTUP_MULTI_CORE_PREFIX
	legacy_u32 before_multi_core_calls = startup_multi_core_set_calls;
	legacy_u8 before_multi_core_enabled = startup_multi_core_enabled;
#endif
#ifdef STARTUP_FULLSCREEN_PREFIX
	legacy_u32 before_fullscreen_calls = startup_fullscreen_set_calls;
	legacy_u8 before_fullscreen_enabled = startup_fullscreen_enabled;
#endif
#ifdef STARTUP_INPUT_METHOD_PREFIX
	enum SDL3_DRIVING_INPUT before_driving_mode = startup_driving_mode;
	legacy_u8 before_joystick_enabled = startup_joystick_enabled;
	legacy_s8 before_mouse_enabled = mouse_driving_enabled;
#endif
#ifdef STARTUP_CONTROLLER_BINDINGS
	legacy_u32 before_bindings_calls = startup_bindings_calls;
#endif
#if defined(RESTUNTS_SDL3) && !defined(__ANDROID__)
	legacy_u32 before_vibration_calls = startup_controller_vibration_set_calls;
	legacy_u8 before_vibration_enabled = startup_controller_vibration_enabled;
#endif
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
	legacy_u32 before_layout_calls = startup_control_layout_set_calls;
	legacy_u8 before_layout_visible = startup_control_layout_visible;
#endif
	startup_exit_status = EXIT_SUCCESS;
	if (setjmp(exit_jump) == 0) {
		init_main(count, arguments);
		assert(0);
	}
	assert(startup_exit_status == EXIT_FAILURE);
	/* Validate all arguments before enabling rendering or starting the timer. */
#ifdef RESTUNTS_SDL3
	assert(startup_render_enabled == 0 && renderer_active == 0);
	assert(frame_hires_adaptive.preset == FRAME_HIRES_ADAPTIVE_PRESET_AUTO);
	assert(startup_video_mode_set_calls == before_video_mode_calls);
	assert(startup_widescreen_calls == before_widescreen_calls);
	assert(startup_widescreen_enabled == before_widescreen_enabled);
	assert(startup_video_mode == before_video_mode);
#endif
	assert(timer_calls == 0);
#ifdef STARTUP_MULTI_CORE_PREFIX
	assert(startup_multi_core_set_calls == before_multi_core_calls);
	assert(startup_multi_core_enabled == before_multi_core_enabled);
#endif
#ifdef STARTUP_FULLSCREEN_PREFIX
	assert(startup_fullscreen_set_calls == before_fullscreen_calls);
	assert(startup_fullscreen_enabled == before_fullscreen_enabled);
#endif
#ifdef STARTUP_INPUT_METHOD_PREFIX
	assert(startup_driving_mode == before_driving_mode);
	assert(startup_joystick_enabled == before_joystick_enabled);
	assert(mouse_driving_enabled == before_mouse_enabled);
#endif
#ifdef STARTUP_CONTROLLER_BINDINGS
	assert(startup_bindings_calls == before_bindings_calls);
#endif
#if defined(RESTUNTS_SDL3) && !defined(__ANDROID__)
	assert(startup_controller_vibration_set_calls == before_vibration_calls);
	assert(startup_controller_vibration_enabled == before_vibration_enabled);
#endif
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
	assert(startup_control_layout_set_calls == before_layout_calls);
	assert(startup_control_layout_visible == before_layout_visible);
#endif
}

#define STARTUP_TEST_GEOMETRY_TICKS 55U
#define STARTUP_TEST_CLEAR_TICKS 15U
#define STARTUP_TEST_PARTIAL_TICKS 16U

#ifdef RESTUNTS_SDL3
static void test_startup_hypervision_options(void)
{
	static const struct {
		const legacy_s8 *argument;
		enum FRAME_HIRES_ADAPTIVE_PRESET preset;
		enum FRAME_HIRES_ADAPTIVE_QUALITY quality;
		legacy_s32 scale;
	} cases[] = {{"--hv:auto", FRAME_HIRES_ADAPTIVE_PRESET_AUTO, FRAME_HIRES_ADAPTIVE_FULL_VIEW,
				  HIRES_SCALE},
				 {"--hv:full", FRAME_HIRES_ADAPTIVE_PRESET_FULL, FRAME_HIRES_ADAPTIVE_FULL_VIEW,
				  HIRES_SCALE},
				 {"--hv:high", FRAME_HIRES_ADAPTIVE_PRESET_HIGH, FRAME_HIRES_ADAPTIVE_LARGE_VIEW,
				  HIRES_SCALE},
				 {"--hv:medium", FRAME_HIRES_ADAPTIVE_PRESET_MEDIUM,
				  FRAME_HIRES_ADAPTIVE_HALF_RESOLUTION, HIRES_MEDIUM_SCALE},
				 {"--hv:low", FRAME_HIRES_ADAPTIVE_PRESET_LOW,
				  FRAME_HIRES_ADAPTIVE_MINIMUM_RESOLUTION, HIRES_MINIMUM_SCALE},
				 {"--HV:AuTo", FRAME_HIRES_ADAPTIVE_PRESET_AUTO, FRAME_HIRES_ADAPTIVE_FULL_VIEW,
				  HIRES_SCALE},
				 {"--HV:FuLl", FRAME_HIRES_ADAPTIVE_PRESET_FULL, FRAME_HIRES_ADAPTIVE_FULL_VIEW,
				  HIRES_SCALE},
				 {"--hV:LoW", FRAME_HIRES_ADAPTIVE_PRESET_LOW,
				  FRAME_HIRES_ADAPTIVE_MINIMUM_RESOLUTION, HIRES_MINIMUM_SCALE}};
	for (legacy_u16 index = 0; index < sizeof(cases) / sizeof(cases[0]); index++) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)"/sSB",
								  (legacy_s8 *)cases[index].argument, (legacy_s8 *)"--pg:off",
								  (legacy_s8 *)"--nointro"};
		reset_startup_hypervision();
		/* Explicit startup selection must replace any previous adaptive state. */
		frame_hires_adaptive_set_preset(&frame_hires_adaptive, FRAME_HIRES_ADAPTIVE_PRESET_LOW);
		expected_hypervision_preset = cases[index].preset;
		expected_hypervision_enabled = 1;
		expected_initial_intro_calls = index % 2U;
		menu_calls = intro_calls = game_calls = score_calls = 0;
		is_audioloaded = 0;
		track_element_map = menu_track_data;
		geometry_ticks = STARTUP_TEST_GEOMETRY_TICKS;
		clear_ticks = STARTUP_TEST_CLEAR_TICKS;
		partial_ticks = STARTUP_TEST_PARTIAL_TICKS;
		legacy_s16 count = sizeof(arguments) / sizeof(arguments[0]);
		if (expected_initial_intro_calls != 0) {
			count--;
		}
		assert(run_main_menu_loop(count, arguments) == 1);
		assert(menu_calls == 1 && intro_calls == (legacy_u32)expected_initial_intro_calls + 1U);
		assert(game_calls == 0);
		assert(startup_options.hires_specified != 0);
		assert(frame_hires_adaptive.quality == cases[index].quality);
		assert(startup_render_scale == cases[index].scale);
		assert(audiodriverstring[0] == 'a' && audiodriverstring[1] == 'd');
	}
	expected_initial_intro_calls = -1;

	/* Any two preset arguments conflict, including identical repetitions. */
	for (legacy_u16 first = 0; first < sizeof(cases) / sizeof(cases[0]); first++) {
		for (legacy_u16 second = 0; second < sizeof(cases) / sizeof(cases[0]); second++) {
			legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[first].argument,
									  (legacy_s8 *)"--nointro",
									  (legacy_s8 *)cases[second].argument};
			expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
		}
	}
	static const legacy_s8 *invalid[] = {"--hv:",		  "--hv:autox", "--hv:off",
										 "--hv:veryhigh", "--hv:fullx", "--hv:low:high",
										 "--HV:unknown"};
	for (legacy_u16 index = 0; index < sizeof(invalid) / sizeof(invalid[0]); index++) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)invalid[index]};
		expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
	}

	/* Unrecognized options, including the removed ss: and hv: forms, leave rendering off. */
	static const legacy_s8 *ignored[] = {
		"",			 "s",			"ss",		 "ssfull",		"h",
		"hv",		 "hvfull",		"ss:",		 "ss:full",		"ss:high",
		"ss:medium", "ss:low",		"SS:FuLl",	 "sS:LoW",		"ss:auto",
		"ss:off",	 "ss:veryhigh", "ss:fullx",	 "ss:low:high", "SS:unknown",
		"hv:full",	 "hv:high",		"hv:medium", "hv:low",		"HV:FuLl",
		"hV:LoW",	 "hv:",			"hv:off",	 "hv:invalid",	"--hv",
		"--hvfull"};
	for (legacy_u16 index = 0; index < sizeof(ignored) / sizeof(ignored[0]); index++) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)ignored[index]};
		reset_startup_hypervision();
		init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(startup_render_enabled == 0 && renderer_active == 0);
		assert(startup_options.hires_preset == FRAME_HIRES_ADAPTIVE_PRESET_AUTO);
		assert(startup_options.hires_specified == 0);
	}
}

static void test_startup_sound_options(void)
{
	legacy_s8 *arguments[] = {(legacy_s8 *)"game",
							  (legacy_s8 *)"--soundmode:mt-32",
							  (legacy_s8 *)"--mt-32-rom-dir",
							  (legacy_s8 *)"/some folder/roms",
							  (legacy_s8 *)"--mt-32-model",
							  (legacy_s8 *)"mt32_1_07"};
	startup_parse_options(sizeof(arguments) / sizeof(arguments[0]), arguments, &startup_options);
	assert(startup_options.sound_mode == STARTUP_SOUND_MT32);
	assert(strcmp(startup_options.mt32_rom_directory, "/some folder/roms") == 0);
	assert(strcmp(startup_options.mt32_model, "mt32_1_07") == 0);
	/* A Unix ROM path must be consumed as data, not mistaken for legacy /sXX. */
	audiodriverstring[0] = 'a';
	audiodriverstring[1] = 'd';
	startup_parse_options(sizeof(arguments) / sizeof(arguments[0]), arguments, &startup_options);
	assert(audiodriverstring[0] == 'a' && audiodriverstring[1] == 'd');

	legacy_s8 *equals[] = {(legacy_s8 *)"game", (legacy_s8 *)"--SOUNDMODE:MT-32",
						   (legacy_s8 *)"--mt-32-rom-dir=/roms",
						   (legacy_s8 *)"--mt-32-model=mt32_2_07"};
	startup_parse_options(sizeof(equals) / sizeof(equals[0]), equals, &startup_options);
	assert(startup_options.sound_mode == STARTUP_SOUND_MT32);
	assert(strcmp(startup_options.mt32_rom_directory, "/roms") == 0);
	assert(strcmp(startup_options.mt32_model, "mt32_2_07") == 0);
	static const legacy_s8 *speaker_modes[] = {"--soundmode:pc-speaker", "--SOUNDMODE:PC-SPEAKER"};
	for (legacy_u16 index = 0; index < sizeof(speaker_modes) / sizeof(speaker_modes[0]); index++) {
		legacy_s8 *speaker[] = {(legacy_s8 *)"game", (legacy_s8 *)speaker_modes[index],
								(legacy_s8 *)"--ogg:on"};
		reset_startup_hypervision();
		init_main(sizeof(speaker) / sizeof(speaker[0]), speaker);
		assert(startup_options.sound_mode == STARTUP_SOUND_PC_SPEAKER);
		assert(startup_configured_sound_mode == STARTUP_SOUND_PC_SPEAKER);
		assert(!startup_configured_sound_disabled && startup_ogg_music_enabled);
		assert(startup_configured_rom_directory == NULL && startup_configured_mt32_model == NULL);
	}
#ifndef __DJGPP__
	static const legacy_s8 *tandy_modes[] = {"--soundmode:tandy", "--SOUNDMODE:TANDY"};
	for (legacy_u16 index = 0; index < sizeof(tandy_modes) / sizeof(tandy_modes[0]); index++) {
		legacy_s8 *tandy[] = {(legacy_s8 *)"game", (legacy_s8 *)"--soundmode:adlib",
							  (legacy_s8 *)tandy_modes[index], (legacy_s8 *)"--ogg:on"};
		reset_startup_hypervision();
		init_main(sizeof(tandy) / sizeof(tandy[0]), tandy);
		assert(startup_options.sound_mode == STARTUP_SOUND_TANDY);
		assert(startup_configured_sound_mode == STARTUP_SOUND_TANDY);
		assert(!startup_configured_sound_disabled && startup_ogg_music_enabled);
		assert(startup_configured_rom_directory == NULL && startup_configured_mt32_model == NULL);
	}
	for (legacy_u16 position = 1; position < 3; position++) {
		legacy_s8 *tandy_muted[] = {(legacy_s8 *)"game", (legacy_s8 *)"--soundmode:tandy",
									(legacy_s8 *)"--nosound", (legacy_s8 *)"--ogg:on"};
		tandy_muted[position] = (legacy_s8 *)"--nosound";
		tandy_muted[3U - position] = (legacy_s8 *)"--soundmode:tandy";
		reset_startup_hypervision();
		init_main(sizeof(tandy_muted) / sizeof(tandy_muted[0]), tandy_muted);
		assert(startup_configured_sound_mode == STARTUP_SOUND_TANDY);
		assert(startup_configured_sound_disabled && !startup_ogg_music_enabled);
	}
#else
	legacy_s8 *unsupported_tandy[] = {(legacy_s8 *)"game", (legacy_s8 *)"--soundmode:tandy"};
	expect_startup_option_error(sizeof(unsupported_tandy) / sizeof(unsupported_tandy[0]),
								unsupported_tandy);
#endif
	legacy_s8 *speaker_last[] = {(legacy_s8 *)"game", (legacy_s8 *)"--soundmode:mt-32",
								 (legacy_s8 *)"--soundmode:adlib",
								 (legacy_s8 *)"--soundmode:pc-speaker"};
	startup_parse_options(sizeof(speaker_last) / sizeof(speaker_last[0]), speaker_last,
						  &startup_options);
	assert(startup_options.sound_mode == STARTUP_SOUND_PC_SPEAKER);

	static const legacy_s8 *mute_flags[] = {"--nosound", "/ns"};
	for (legacy_u16 mute = 0; mute < sizeof(mute_flags) / sizeof(mute_flags[0]); mute++) {
		for (legacy_u16 position = 0; position < 3; position++) {
			legacy_s8 *order[] = {(legacy_s8 *)"game", (legacy_s8 *)"--soundmode:pc-speaker",
								  (legacy_s8 *)"--soundmode:adlib",
								  (legacy_s8 *)"--soundmode:mt-32"};
			order[position + 1] = (legacy_s8 *)mute_flags[mute];
			startup_parse_options(sizeof(order) / sizeof(order[0]), order, &startup_options);
			assert(startup_options.sound_disabled);
		}
	}
	legacy_s8 *muted[] = {(legacy_s8 *)"game", (legacy_s8 *)"--nosound",
						  (legacy_s8 *)"--soundmode:mt-32", (legacy_s8 *)"--ogg:on"};
	reset_startup_hypervision();
	init_main(sizeof(muted) / sizeof(muted[0]), muted);
	assert(startup_configured_sound_mode == STARTUP_SOUND_MT32);
	assert(startup_configured_sound_disabled);
	assert(startup_configured_rom_directory == NULL && startup_configured_mt32_model == NULL);
	assert(startup_ogg_music_enabled == 0);
	for (legacy_u16 position = 1; position < 3; position++) {
		legacy_s8 *speaker_muted[] = {(legacy_s8 *)"game", (legacy_s8 *)"--soundmode:pc-speaker",
									  (legacy_s8 *)"--nosound", (legacy_s8 *)"--ogg:on"};
		speaker_muted[position] = (legacy_s8 *)"--nosound";
		speaker_muted[3U - position] = (legacy_s8 *)"--soundmode:pc-speaker";
		reset_startup_hypervision();
		init_main(sizeof(speaker_muted) / sizeof(speaker_muted[0]), speaker_muted);
		assert(startup_configured_sound_mode == STARTUP_SOUND_PC_SPEAKER);
		assert(startup_configured_sound_disabled && !startup_ogg_music_enabled);
	}

	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	startup_parse_options(sizeof(defaults) / sizeof(defaults[0]), defaults, &startup_options);
	assert(!startup_options.sound_disabled && startup_options.sound_mode == STARTUP_SOUND_ADLIB);
	assert(startup_options.mt32_rom_directory == NULL && startup_options.mt32_model == NULL);
	static const legacy_s8 *invalid[] = {"--soundmode:",  "--soundmode:opl3", "--mt-32-rom-dir",
										 "--mt-32-model", "--mt-32-rom-dir=", "--mt-32-model="};
	for (legacy_u16 index = 0; index < sizeof(invalid) / sizeof(invalid[0]); index++) {
		legacy_s8 *bad[] = {(legacy_s8 *)"game", (legacy_s8 *)invalid[index]};
		expect_startup_option_error(sizeof(bad) / sizeof(bad[0]), bad);
	}
}

static void test_startup_ogg_music_options(void)
{
	static const struct {
		const legacy_s8 *argument;
		legacy_s32 enabled;
	} cases[] = {{"--ogg:on", 1}, {"--ogg:off", 0}, {"--OGG:On", 1}, {"--oGg:OfF", 0}};
	for (legacy_u16 index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[index].argument,
								  (legacy_s8 *)"/ns", (legacy_s8 *)"--hv:low",
								  (legacy_s8 *)"--nointro"};
		reset_startup_hypervision();
		expected_hypervision_preset = FRAME_HIRES_ADAPTIVE_PRESET_LOW;
		expected_hypervision_enabled = 1;
		expected_ogg_music_enabled = 0;
		expected_initial_intro_calls = index % 2U;
		menu_calls = intro_calls = game_calls = score_calls = 0;
		is_audioloaded = 0;
		track_element_map = menu_track_data;
		geometry_ticks = STARTUP_TEST_GEOMETRY_TICKS;
		clear_ticks = STARTUP_TEST_CLEAR_TICKS;
		partial_ticks = STARTUP_TEST_PARTIAL_TICKS;
		legacy_s16 count = sizeof(arguments) / sizeof(arguments[0]);
		if (expected_initial_intro_calls != 0) {
			--count;
		}
		legacy_u32 before = startup_ogg_set_calls;
		assert(run_main_menu_loop(count, arguments) == 1);
		assert(startup_ogg_set_calls == before + 1U);
		assert(startup_options.ogg_music_specified);
		assert(startup_options.ogg_music_enabled == cases[index].enabled);
		assert(menu_calls == 1 && intro_calls == (legacy_u32)expected_initial_intro_calls + 1U);
	}
	expected_initial_intro_calls = -1;
	expected_ogg_music_enabled = 0;

	/* Repeated startup must return to the default rather than retain the last
	 * session or an earlier explicit --ogg:on preference. */
	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	reset_startup_hypervision();
	startup_ogg_music_enabled = 1;
	init_main(sizeof(defaults) / sizeof(defaults[0]), defaults);
	assert(startup_ogg_music_enabled == 0);
	assert(!startup_options.ogg_music_enabled && !startup_options.ogg_music_specified);

	for (legacy_u16 first = 0; first < sizeof(cases) / sizeof(cases[0]); ++first) {
		for (legacy_u16 second = 0; second < sizeof(cases) / sizeof(cases[0]); ++second) {
			legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[first].argument,
									  (legacy_s8 *)"--nointro",
									  (legacy_s8 *)cases[second].argument};
			legacy_u32 before = startup_ogg_set_calls;
			expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
			assert(startup_ogg_set_calls == before);
		}
	}
	static const legacy_s8 *invalid[] = {"--ogg:",	  "--ogg:auto",	  "--ogg:1",
										 "--ogg:onx", "--ogg:off:on", "--OGG:unknown"};
	for (legacy_u16 index = 0; index < sizeof(invalid) / sizeof(invalid[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)invalid[index]};
		legacy_u32 before = startup_ogg_set_calls;
		expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(startup_ogg_set_calls == before);
	}
}

#endif

static void test_startup_multi_core_options(void)
{
#ifdef STARTUP_MULTI_CORE_PREFIX
	static const struct {
		const legacy_s8 *argument;
		legacy_u8 enabled;
	} cases[] = {{"--multi-core:on", STARTUP_MULTI_CORE_ON},
				 {"--multi-core:off", STARTUP_MULTI_CORE_OFF},
				 {"--MULTI-CORE:On", STARTUP_MULTI_CORE_ON},
				 {"--mUlTi-CoRe:OfF", STARTUP_MULTI_CORE_OFF}};
	for (legacy_u16 index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[index].argument};
		reset_startup_hypervision();
		startup_multi_core_enabled = cases[index].enabled == STARTUP_MULTI_CORE_ON
										 ? STARTUP_MULTI_CORE_OFF
										 : STARTUP_MULTI_CORE_ON;
		legacy_u32 before = startup_multi_core_set_calls;
		init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(startup_multi_core_set_calls == before + 1U);
		assert(startup_multi_core_enabled == cases[index].enabled);
		assert(startup_options.multi_core_enabled == cases[index].enabled);
		assert(startup_options.multi_core_specified != 0);
	}
	/* A new startup without the option clears the previous session's choice. */
	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	reset_startup_hypervision();
	startup_multi_core_enabled = STARTUP_MULTI_CORE_OFF;
	legacy_u32 before = startup_multi_core_set_calls;
	init_main(sizeof(defaults) / sizeof(defaults[0]), defaults);
	assert(startup_multi_core_set_calls == before + 1U);
	assert(startup_multi_core_enabled == STARTUP_MULTI_CORE_ON);
	assert(startup_options.multi_core_enabled == STARTUP_MULTI_CORE_ON);
	assert(startup_options.multi_core_specified == 0);
	for (legacy_u16 first = 0; first < sizeof(cases) / sizeof(cases[0]); ++first) {
		for (legacy_u16 second = 0; second < sizeof(cases) / sizeof(cases[0]); ++second) {
			legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[first].argument,
									  (legacy_s8 *)"--nointro",
									  (legacy_s8 *)cases[second].argument};
			expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
		}
	}
	static const legacy_s8 *invalid[] = {"--multi-core:",		"--multi-core:auto",
										 "--multi-core:1",		"--multi-core:onx",
										 "--multi-core:off:on", "--MULTI-CORE:unknown"};
	for (legacy_u16 index = 0; index < sizeof(invalid) / sizeof(invalid[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)invalid[index]};
		expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
	}
	/* No platform setting changes until every later option has validated. */
	legacy_s8 *later_invalid[] = {(legacy_s8 *)"game", (legacy_s8 *)"--multi-core:on",
								  (legacy_s8 *)"--fps:invalid"};
	expect_startup_option_error(sizeof(later_invalid) / sizeof(later_invalid[0]), later_invalid);
#else
	/* Unsupported platforms ignore multi-core options. */
	legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)"--multi-core:on",
							  (legacy_s8 *)"--multi-core:off", (legacy_s8 *)"--multi-core:invalid"};
	reset_startup_hypervision();
	init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
#endif
}

static void test_startup_video_mode_options(void)
{
#ifdef RESTUNTS_SDL3
	static const struct {
		const legacy_s8 *argument;
		legacy_u8 mode;
	} cases[] = {
		{"--videomode:vga", SDL3_VIDEO_MODE_VGA},	  {"--videomode:ega", SDL3_VIDEO_MODE_EGA},
		{"--videomode:cga", SDL3_VIDEO_MODE_CGA},	  {"--VIDEOMODE:VgA", SDL3_VIDEO_MODE_VGA},
		{"--vIdEoMoDe:EgA", SDL3_VIDEO_MODE_EGA},	  {"--VideoMode:CgA", SDL3_VIDEO_MODE_CGA},
#ifndef __DJGPP__
		{"--videomode:tandy", SDL3_VIDEO_MODE_TANDY}, {"--VideoMode:TaNdY", SDL3_VIDEO_MODE_TANDY},
#endif
	};
	for (legacy_u16 index = 0; index < sizeof(cases) / sizeof(cases[0]); index++) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[index].argument};
		reset_startup_hypervision();
		legacy_u32 before = startup_video_mode_set_calls;
		init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(startup_video_mode_set_calls == before + 1U);
		assert(startup_video_mode == cases[index].mode);
		assert(startup_options.video_mode == cases[index].mode);
		assert(startup_options.video_mode_specified != 0);
		assert(startup_render_enabled == 0 && renderer_active == 0);
	}
	/* The classic choice survives a HyperVision startup, independently of its
	 * quality preset, so disabling HyperVision can restore that choice. */
	legacy_s8 *hypervision[] = {(legacy_s8 *)"game", (legacy_s8 *)"--videomode:cga",
								(legacy_s8 *)"--hv:low"};
	reset_startup_hypervision();
	expected_hypervision_preset = FRAME_HIRES_ADAPTIVE_PRESET_LOW;
	expected_hypervision_enabled = 1;
	init_main(sizeof(hypervision) / sizeof(hypervision[0]), hypervision);
	assert(startup_video_mode == SDL3_VIDEO_MODE_CGA);
	assert(startup_options.video_mode == SDL3_VIDEO_MODE_CGA);
	assert(startup_options.hires_preset == FRAME_HIRES_ADAPTIVE_PRESET_LOW);
	check_startup_hypervision();

	/* A new launch without a video option always returns to VGA. */
	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	reset_startup_hypervision();
	startup_video_mode = SDL3_VIDEO_MODE_CGA;
	legacy_u32 before = startup_video_mode_set_calls;
	init_main(sizeof(defaults) / sizeof(defaults[0]), defaults);
	assert(startup_video_mode_set_calls == before + 1U);
	assert(startup_video_mode == SDL3_VIDEO_MODE_VGA);
	assert(startup_options.video_mode == SDL3_VIDEO_MODE_VGA);
	assert(startup_options.video_mode_specified == 0);

#ifdef __DJGPP__
	legacy_s8 *unsupported_tandy[] = {(legacy_s8 *)"game", (legacy_s8 *)"--videomode:tandy"};
	expect_startup_option_error(sizeof(unsupported_tandy) / sizeof(unsupported_tandy[0]),
								unsupported_tandy);
#endif
	static const legacy_s8 *invalid[] = {"--videomode:",		"--videomode:auto",
										 "--videomode:1",		"--videomode:vgax",
										 "--videomode:cga:ega", "--VIDEOMODE:unknown"};
	for (legacy_u16 index = 0; index < sizeof(invalid) / sizeof(invalid[0]); index++) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)invalid[index]};
		expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
	}
	for (legacy_u16 first = 0; first < sizeof(cases) / sizeof(cases[0]); first++) {
		for (legacy_u16 second = 0; second < sizeof(cases) / sizeof(cases[0]); second++) {
			legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[first].argument,
									  (legacy_s8 *)"--nointro",
									  (legacy_s8 *)cases[second].argument};
			expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
		}
	}
	legacy_s8 *later_invalid[] = {(legacy_s8 *)"game", (legacy_s8 *)"--videomode:ega",
								  (legacy_s8 *)"--fps:invalid"};
	expect_startup_option_error(sizeof(later_invalid) / sizeof(later_invalid[0]), later_invalid);
#else
	/* Original DOS16 and Amiga builds do not interpret SDL3 video modes. */
	legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)"--videomode:ega",
							  (legacy_s8 *)"--videomode:cga", (legacy_s8 *)"--videomode:invalid"};
	reset_startup_hypervision();
	init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
#endif
}

static void test_startup_widescreen_options(void)
{
#ifdef RESTUNTS_SDL3
	static const struct {
		const legacy_s8 *argument;
		legacy_u8 enabled;
	} cases[] = {{"--widescreen:on", 1},
				 {"--widescreen:off", 0},
				 {"--WIDESCREEN:On", 1},
				 {"--WiDeScReEn:OfF", 0}};
	for (legacy_u16 index = 0; index < sizeof(cases) / sizeof(cases[0]); index++) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[index].argument};
		reset_startup_hypervision();
		legacy_u32 before = startup_widescreen_calls;
		init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(startup_widescreen_calls == before + 1U);
		assert(startup_widescreen_enabled == cases[index].enabled);
		assert(startup_options.widescreen_specified != 0);
	}
	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	reset_startup_hypervision();
	startup_widescreen_enabled = 1;
	init_main(sizeof(defaults) / sizeof(defaults[0]), defaults);
	assert(startup_widescreen_enabled == 0 && startup_options.widescreen_specified == 0);
	static const legacy_s8 *invalid[] = {"--widescreen:", "--widescreen:auto", "--widescreen:1"};
	for (legacy_u16 index = 0; index < sizeof(invalid) / sizeof(invalid[0]); index++) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)invalid[index]};
		expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
	}
	for (legacy_u16 first = 0; first < sizeof(cases) / sizeof(cases[0]); first++) {
		for (legacy_u16 second = 0; second < sizeof(cases) / sizeof(cases[0]); second++) {
			legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[first].argument,
									  (legacy_s8 *)cases[second].argument};
			expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
		}
	}
#endif
}

static void test_startup_fullscreen_options(void)
{
#ifdef STARTUP_FULLSCREEN_PREFIX
	static const struct {
		const legacy_s8 *argument;
		legacy_u8 enabled;
	} cases[] = {{"--fullscreen:on", SDL3_STARTUP_FULLSCREEN_ON},
				 {"--fullscreen:off", SDL3_STARTUP_FULLSCREEN_OFF},
				 {"--FULLSCREEN:On", SDL3_STARTUP_FULLSCREEN_ON},
				 {"--fUlLsCrEeN:OfF", SDL3_STARTUP_FULLSCREEN_OFF}};
	for (legacy_u16 index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[index].argument};
		reset_startup_hypervision();
		startup_fullscreen_enabled = cases[index].enabled == SDL3_STARTUP_FULLSCREEN_ON
										 ? SDL3_STARTUP_FULLSCREEN_OFF
										 : SDL3_STARTUP_FULLSCREEN_ON;
		legacy_u32 before = startup_fullscreen_set_calls;
		init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(startup_fullscreen_set_calls == before + 1U);
		assert(startup_fullscreen_enabled == cases[index].enabled);
		assert(startup_options.fullscreen_enabled == cases[index].enabled);
		assert(startup_options.fullscreen_specified != 0);
	}
	/* A new startup without the option clears the previous session's choice. */
	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	reset_startup_hypervision();
	startup_fullscreen_enabled = SDL3_STARTUP_FULLSCREEN_ON;
	legacy_u32 before = startup_fullscreen_set_calls;
	init_main(sizeof(defaults) / sizeof(defaults[0]), defaults);
	assert(startup_fullscreen_set_calls == before + 1U);
	assert(startup_fullscreen_enabled == SDL3_STARTUP_FULLSCREEN_OFF);
	assert(startup_options.fullscreen_enabled == SDL3_STARTUP_FULLSCREEN_OFF);
	assert(startup_options.fullscreen_specified == 0);
	for (legacy_u16 first = 0; first < sizeof(cases) / sizeof(cases[0]); ++first) {
		for (legacy_u16 second = 0; second < sizeof(cases) / sizeof(cases[0]); ++second) {
			legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[first].argument,
									  (legacy_s8 *)"--nointro",
									  (legacy_s8 *)cases[second].argument};
			expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
		}
	}
	static const legacy_s8 *invalid[] = {"--fullscreen:",		"--fullscreen:auto",
										 "--fullscreen:1",		"--fullscreen:onx",
										 "--fullscreen:off:on", "--FULLSCREEN:unknown"};
	for (legacy_u16 index = 0; index < sizeof(invalid) / sizeof(invalid[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)invalid[index]};
		expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
	}
	/* No platform setting changes until every later option has validated. */
	legacy_s8 *later_invalid[] = {(legacy_s8 *)"game", (legacy_s8 *)"--fullscreen:on",
								  (legacy_s8 *)"--fps:invalid"};
	expect_startup_option_error(sizeof(later_invalid) / sizeof(later_invalid[0]), later_invalid);
#else
	/* Other platforms keep their existing fullscreen policies and parser behavior. */
	legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)"--fullscreen:on",
							  (legacy_s8 *)"--fullscreen:off", (legacy_s8 *)"--fullscreen:invalid"};
	reset_startup_hypervision();
	init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
#endif
}

#ifdef STARTUP_VIRTUAL_KEYBOARD_OPTION
static void test_startup_virtual_keyboard_option(void)
{
	legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)"--virtual-keyboard"};
	reset_startup_hypervision();
	init_main(2, arguments);
	assert(startup_virtual_keyboard_enabled);
	reset_startup_hypervision();
	init_main(1, arguments);
	assert(!startup_virtual_keyboard_enabled);
}
#endif

static void test_startup_input_method_options(void)
{
#ifdef STARTUP_INPUT_METHOD_PREFIX
	static const struct {
		const legacy_s8 *argument;
		enum SDL3_DRIVING_INPUT mode;
	} cases[] = {{"--input-method:joystick", SDL3_DRIVING_JOYSTICK},
				 {"--input-method:mouse", SDL3_DRIVING_MOUSE},
				 {"--input-method:keyboard", SDL3_DRIVING_KEYBOARD},
				 {"--INPUT-METHOD:Mouse", SDL3_DRIVING_MOUSE}};
	for (legacy_u16 index = 0; index < sizeof(cases) / sizeof(cases[0]); index++) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[index].argument,
								  (legacy_s8 *)"--controller-vibration:off"};
		reset_startup_hypervision();
		init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(startup_driving_mode == cases[index].mode);
		assert(startup_joystick_enabled == (cases[index].mode == SDL3_DRIVING_JOYSTICK));
		assert(mouse_driving_enabled == (cases[index].mode == SDL3_DRIVING_MOUSE));
		assert(startup_controller_vibration_enabled == 0);
		assert(startup_options.input_method_specified != 0);
	}
	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	reset_startup_hypervision();
	init_main(sizeof(defaults) / sizeof(defaults[0]), defaults);
	assert(startup_driving_mode == SDL3_DRIVING_KEYBOARD);
	assert(startup_joystick_enabled == 0 && mouse_driving_enabled == 0);
	assert(startup_options.input_method_specified == 0);

	static const legacy_s8 *invalid[] = {"--input-method:", "--input-method:controller"};
	for (legacy_u16 index = 0; index < sizeof(invalid) / sizeof(invalid[0]); index++) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)invalid[index]};
		expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
	}
	legacy_s8 *duplicate[] = {(legacy_s8 *)"game", (legacy_s8 *)"--input-method:mouse",
							  (legacy_s8 *)"--input-method:joystick"};
	expect_startup_option_error(sizeof(duplicate) / sizeof(duplicate[0]), duplicate);
	legacy_s8 *later_invalid[] = {(legacy_s8 *)"game", (legacy_s8 *)"--input-method:mouse",
								  (legacy_s8 *)"--fps:invalid"};
	expect_startup_option_error(sizeof(later_invalid) / sizeof(later_invalid[0]), later_invalid);
#else
	legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)"--input-method:joystick",
							  (legacy_s8 *)"--input-method:invalid"};
	reset_startup_hypervision();
	init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
#endif
}

#ifdef STARTUP_CONTROLLER_BINDINGS
static void test_startup_controller_bindings(void)
{
	struct CONTROLLER_BINDINGS bindings;
	controller_bindings_reset(&bindings);
	bindings.actions[CONTROLLER_CONTEXT_RACE][CONTROLLER_CONTROL_SOUTH] = CONTROLLER_ACTION_PAUSE;
	bindings.actions[CONTROLLER_CONTEXT_MENU][CONTROLLER_CONTROL_RIGHT_TRIGGER] =
		CONTROLLER_ACTION_HYPERVISION;
	legacy_char argument[sizeof(CONTROLLER_BINDINGS_OPTION_PREFIX) - 1U +
						 CONTROLLER_BINDINGS_TEXT_CAPACITY] = CONTROLLER_BINDINGS_OPTION_PREFIX;
	controller_bindings_encode(&bindings,
							   argument + sizeof(CONTROLLER_BINDINGS_OPTION_PREFIX) - 1U);
	legacy_s8 *valid[] = {(legacy_s8 *)"game", (legacy_s8 *)argument};
	reset_startup_hypervision();
	legacy_u32 before = startup_bindings_calls;
	init_main(sizeof(valid) / sizeof(valid[0]), valid);
	assert(startup_bindings_calls == before + 1U);
	assert(memcmp(&bindings, &startup_applied_bindings, sizeof(bindings)) == 0);
	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	reset_startup_hypervision();
	init_main(sizeof(defaults) / sizeof(defaults[0]), defaults);
	assert(controller_bindings_are_default(&startup_applied_bindings));
	legacy_s8 *invalid[] = {(legacy_s8 *)"game", (legacy_s8 *)"--controller-bindings:1:0"};
	expect_startup_option_error(sizeof(invalid) / sizeof(invalid[0]), invalid);
	legacy_s8 *duplicate[] = {(legacy_s8 *)"game", (legacy_s8 *)argument, (legacy_s8 *)argument};
	expect_startup_option_error(sizeof(duplicate) / sizeof(duplicate[0]), duplicate);
	legacy_s8 *later_invalid[] = {(legacy_s8 *)"game", (legacy_s8 *)argument,
								  (legacy_s8 *)"--fps:invalid"};
	expect_startup_option_error(sizeof(later_invalid) / sizeof(later_invalid[0]), later_invalid);
}
#endif

static void test_startup_mph_display_options(void)
{
	static const struct {
		const legacy_s8 *argument;
		legacy_u8 enabled;
	} cases[] = {{"--mph:on", FRAME_MPH_DISPLAY_ON},
				 {"--mph:off", FRAME_MPH_DISPLAY_OFF},
				 {"--MPH:On", FRAME_MPH_DISPLAY_ON},
				 {"--mPh:OfF", FRAME_MPH_DISPLAY_OFF}};
	for (legacy_u16 index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[index].argument};
		reset_startup_hypervision();
		mph_display_enabled = cases[index].enabled == FRAME_MPH_DISPLAY_OFF ? FRAME_MPH_DISPLAY_ON
																			: FRAME_MPH_DISPLAY_OFF;
		init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(mph_display_enabled == cases[index].enabled);
		assert(startup_options.mph_display_enabled == cases[index].enabled);
		assert(startup_options.mph_display_specified);
	}

	/* A new launch restores its option instead of retaining the session toggle. */
	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	mph_display_enabled = FRAME_MPH_DISPLAY_ON;
	reset_startup_hypervision();
	init_main(sizeof(defaults) / sizeof(defaults[0]), defaults);
	assert(mph_display_enabled == FRAME_MPH_DISPLAY_OFF);
	assert(startup_options.mph_display_enabled == FRAME_MPH_DISPLAY_OFF);
	assert(!startup_options.mph_display_specified);

	static const legacy_s8 *invalid[] = {"--mph:",	  "--mph:auto",	  "--mph:1",
										 "--mph:onx", "--mph:off:on", "--MPH:unknown"};
	for (legacy_u16 index = 0; index < sizeof(invalid) / sizeof(invalid[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)invalid[index]};
		mph_display_enabled = FRAME_MPH_DISPLAY_ON;
		expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(mph_display_enabled == FRAME_MPH_DISPLAY_ON);
	}
	for (legacy_u16 first = 0; first < sizeof(cases) / sizeof(cases[0]); ++first) {
		for (legacy_u16 second = 0; second < sizeof(cases) / sizeof(cases[0]); ++second) {
			legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[first].argument,
									  (legacy_s8 *)"--fps:off",
									  (legacy_s8 *)cases[second].argument};
			mph_display_enabled = FRAME_MPH_DISPLAY_ON;
			expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
			assert(mph_display_enabled == FRAME_MPH_DISPLAY_ON);
		}
	}
}

static void test_startup_dashboard_options(void)
{
	legacy_s8 *off[] = {(legacy_s8 *)"game", (legacy_s8 *)"--dashboard:off"};
	reset_startup_hypervision();
	init_main(sizeof(off) / sizeof(off[0]), off);
	assert(dashboard_startup_enabled == DASHBOARD_DISPLAY_OFF);
	assert(startup_options.dashboard_specified);

	legacy_s8 *on[] = {(legacy_s8 *)"game", (legacy_s8 *)"--DASHBOARD:On"};
	reset_startup_hypervision();
	init_main(sizeof(on) / sizeof(on[0]), on);
	assert(dashboard_startup_enabled == DASHBOARD_DISPLAY_ON);
	assert(startup_options.dashboard_specified);

	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	dashboard_startup_enabled = DASHBOARD_DISPLAY_OFF;
	reset_startup_hypervision();
	init_main(sizeof(defaults) / sizeof(defaults[0]), defaults);
	assert(dashboard_startup_enabled == DASHBOARD_DISPLAY_ON);
	assert(!startup_options.dashboard_specified);

	legacy_s8 *invalid[] = {(legacy_s8 *)"game", (legacy_s8 *)"--dashboard:auto"};
	expect_startup_option_error(sizeof(invalid) / sizeof(invalid[0]), invalid);
	legacy_s8 *duplicate[] = {(legacy_s8 *)"game", (legacy_s8 *)"--dashboard:on",
							  (legacy_s8 *)"--dashboard:off"};
	expect_startup_option_error(sizeof(duplicate) / sizeof(duplicate[0]), duplicate);
}

static void test_startup_fps_display_options(void)
{
	static const struct {
		const legacy_s8 *argument;
		enum FRAME_FPS_DISPLAY_MODE mode;
	} cases[] = {{"--fps:on", FRAME_FPS_DISPLAY_ON},
				 {"--fps:off", FRAME_FPS_DISPLAY_OFF},
				 {"--FPS:On", FRAME_FPS_DISPLAY_ON},
				 {"--fPs:OfF", FRAME_FPS_DISPLAY_OFF}};
	for (legacy_u16 index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game",	   (legacy_s8 *)cases[index].argument,
								  (legacy_s8 *)"/ns",	   (legacy_s8 *)"--hv:low",
								  (legacy_s8 *)"--ogg:on", (legacy_s8 *)"--nointro"};
		reset_startup_hypervision();
#ifdef RESTUNTS_SDL3
		expected_hypervision_preset = FRAME_HIRES_ADAPTIVE_PRESET_LOW;
		expected_hypervision_enabled = 1;
		expected_ogg_music_enabled = 0;
#endif
		expected_fps_display_enabled = cases[index].mode;
		fps_display_enabled = cases[index].mode == FRAME_FPS_DISPLAY_OFF ? FRAME_FPS_DISPLAY_ON
																		 : FRAME_FPS_DISPLAY_OFF;
		expected_initial_intro_calls = index % 2U;
		menu_calls = intro_calls = game_calls = score_calls = 0;
		is_audioloaded = 0;
		track_element_map = menu_track_data;
		geometry_ticks = STARTUP_TEST_GEOMETRY_TICKS;
		clear_ticks = STARTUP_TEST_CLEAR_TICKS;
		partial_ticks = STARTUP_TEST_PARTIAL_TICKS;
		legacy_s16 count = sizeof(arguments) / sizeof(arguments[0]);
		if (expected_initial_intro_calls != 0) {
			--count;
		}
		legacy_u32 before = startup_fps_reset_calls;
		assert(run_main_menu_loop(count, arguments) == 1);
		assert(startup_fps_reset_calls == before + 1U);
		assert(startup_options.fps_display_specified);
		assert(startup_options.fps_display_enabled == cases[index].mode);
		assert(fps_display_enabled == cases[index].mode);
		assert(menu_calls == 1 && intro_calls == (legacy_u32)expected_initial_intro_calls + 1U);
	}
	expected_initial_intro_calls = -1;
#ifdef RESTUNTS_SDL3
	expected_ogg_music_enabled = 0;
#endif
	expected_fps_display_enabled = FRAME_FPS_DISPLAY_OFF;

	/* Default startup clears a prior session's display choice and FPS samples. */
	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	reset_startup_hypervision();
	fps_display_enabled = FRAME_FPS_DISPLAY_ON;
	legacy_u32 before = startup_fps_reset_calls;
	init_main(sizeof(defaults) / sizeof(defaults[0]), defaults);
	assert(startup_fps_reset_calls == before + 1U);
	assert(fps_display_enabled == FRAME_FPS_DISPLAY_OFF);
	assert(startup_options.fps_display_enabled == FRAME_FPS_DISPLAY_OFF);
	assert(!startup_options.fps_display_specified);

	for (legacy_u16 first = 0; first < sizeof(cases) / sizeof(cases[0]); ++first) {
		for (legacy_u16 second = 0; second < sizeof(cases) / sizeof(cases[0]); ++second) {
			legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[first].argument,
									  (legacy_s8 *)"--hv:low", (legacy_s8 *)cases[second].argument};
			fps_display_enabled = FRAME_FPS_DISPLAY_ON;
			before = startup_fps_reset_calls;
			expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
			assert(startup_fps_reset_calls == before);
			assert(fps_display_enabled == FRAME_FPS_DISPLAY_ON);
		}
	}
	static const legacy_s8 *invalid[] = {"--fps:",	  "--fps:auto",	  "--fps:1",
										 "--fps:onx", "--fps:off:on", "--FPS:unknown"};
	for (legacy_u16 index = 0; index < sizeof(invalid) / sizeof(invalid[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)invalid[index]};
		fps_display_enabled = FRAME_FPS_DISPLAY_ON;
		before = startup_fps_reset_calls;
		expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(startup_fps_reset_calls == before);
		assert(fps_display_enabled == FRAME_FPS_DISPLAY_ON);
	}
#ifdef RESTUNTS_SDL3
	/* A later invalid option must leave the display and sample state untouched. */
	static const legacy_s8 *other_invalid[] = {"--ogg:invalid", "--hv:invalid"};
	for (legacy_u16 index = 0; index < sizeof(other_invalid) / sizeof(other_invalid[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)"--fps:off",
								  (legacy_s8 *)other_invalid[index]};
		fps_display_enabled = FRAME_FPS_DISPLAY_ON;
		before = startup_fps_reset_calls;
		expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(startup_fps_reset_calls == before);
		assert(fps_display_enabled == FRAME_FPS_DISPLAY_ON);
	}
#endif
	static const legacy_s8 *ignored[] = {"", "--fps", "fps:on", "--fps=on", "--fpson"};
	for (legacy_u16 index = 0; index < sizeof(ignored) / sizeof(ignored[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)ignored[index]};
		reset_startup_hypervision();
		init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(fps_display_enabled == FRAME_FPS_DISPLAY_OFF);
		assert(!startup_options.fps_display_specified);
	}
}
#ifdef RESTUNTS_SDL3
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
static void test_startup_control_layout_options(void)
{
	static const struct {
		const legacy_s8 *argument;
		legacy_u8 visible;
	} cases[] = {{"--control-layout:off", STARTUP_CONTROL_LAYOUT_OFF},
				 {"--CONTROL-LAYOUT:On", STARTUP_CONTROL_LAYOUT_ON}};
	for (legacy_u16 index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[index].argument};
		reset_startup_hypervision();
		startup_control_layout_visible = cases[index].visible == STARTUP_CONTROL_LAYOUT_ON
											 ? STARTUP_CONTROL_LAYOUT_OFF
											 : STARTUP_CONTROL_LAYOUT_ON;
		legacy_u32 before = startup_control_layout_set_calls;
		init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(startup_control_layout_set_calls == before + 1U);
		assert(startup_control_layout_visible == cases[index].visible);
		assert(startup_options.control_layout_enabled == cases[index].visible);
		assert(startup_options.control_layout_specified != 0);
	}

	/* A later session without an explicit option restores the platform default. */
	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	reset_startup_hypervision();
#ifdef __EMSCRIPTEN__
	const legacy_u8 default_layout = STARTUP_CONTROL_LAYOUT_OFF;
	startup_control_layout_visible = STARTUP_CONTROL_LAYOUT_ON;
#else
	const legacy_u8 default_layout = STARTUP_CONTROL_LAYOUT_ON;
	startup_control_layout_visible = STARTUP_CONTROL_LAYOUT_OFF;
#endif
	legacy_u32 before = startup_control_layout_set_calls;
	init_main(sizeof(defaults) / sizeof(defaults[0]), defaults);
	assert(startup_control_layout_set_calls == before + 1U);
	assert(startup_control_layout_visible == default_layout);
	assert(startup_options.control_layout_enabled == default_layout);
	assert(startup_options.control_layout_specified == 0);

	static const legacy_s8 *invalid[] = {"--control-layout:", "--control-layout:auto"};
	for (legacy_u16 index = 0; index < sizeof(invalid) / sizeof(invalid[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)invalid[index]};
		expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
	}
	legacy_s8 *duplicate[] = {(legacy_s8 *)"game", (legacy_s8 *)"--control-layout:off",
							  (legacy_s8 *)"--control-layout:on"};
	expect_startup_option_error(sizeof(duplicate) / sizeof(duplicate[0]), duplicate);
	/* Validation of a later option must finish before touching the current layout. */
	legacy_s8 *later_invalid[] = {(legacy_s8 *)"game", (legacy_s8 *)"--control-layout:off",
								  (legacy_s8 *)"--fps:invalid"};
	expect_startup_option_error(sizeof(later_invalid) / sizeof(later_invalid[0]), later_invalid);
}
#endif
#endif

static void test_startup_controller_vibration_options(void)
{
#if defined(RESTUNTS_SDL3) && !defined(__ANDROID__)
	static const struct {
		const legacy_s8 *argument;
		legacy_u8 enabled;
	} cases[] = {{"--controller-vibration:on", 1},
				 {"--controller-vibration:off", 0},
				 {"--CONTROLLER-VIBRATION:On", 1},
				 {"--Controller-Vibration:OfF", 0}};
	for (legacy_u16 index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[index].argument};
		reset_startup_hypervision();
		startup_controller_vibration_enabled = !cases[index].enabled;
		legacy_u32 before = startup_controller_vibration_set_calls;
		init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(startup_controller_vibration_set_calls == before + 1U);
		assert(startup_controller_vibration_enabled == cases[index].enabled);
		assert(startup_options.controller_vibration_enabled == cases[index].enabled);
		assert(startup_options.controller_vibration_specified != 0);
	}

	/* A startup without the option restores On after an earlier Off session. */
	legacy_s8 *defaults[] = {(legacy_s8 *)"game"};
	reset_startup_hypervision();
	startup_controller_vibration_enabled = 0;
	legacy_u32 before = startup_controller_vibration_set_calls;
	init_main(sizeof(defaults) / sizeof(defaults[0]), defaults);
	assert(startup_controller_vibration_set_calls == before + 1U);
	assert(startup_controller_vibration_enabled == 1);
	assert(startup_options.controller_vibration_enabled == 1);
	assert(startup_options.controller_vibration_specified == 0);

	for (legacy_u16 first = 0; first < sizeof(cases) / sizeof(cases[0]); ++first) {
		for (legacy_u16 second = 0; second < sizeof(cases) / sizeof(cases[0]); ++second) {
			legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)cases[first].argument,
									  (legacy_s8 *)"--nointro",
									  (legacy_s8 *)cases[second].argument};
			expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
		}
	}
	static const legacy_s8 *invalid[] = {"--controller-vibration:", "--controller-vibration:auto",
										 "--controller-vibration:1", "--controller-vibration:onx",
										 "--controller-vibration:off:on"};
	for (legacy_u16 index = 0; index < sizeof(invalid) / sizeof(invalid[0]); ++index) {
		legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)invalid[index]};
		expect_startup_option_error(sizeof(arguments) / sizeof(arguments[0]), arguments);
	}
	/* A valid vibration value must not apply before all later options validate. */
	legacy_s8 *later_invalid[] = {(legacy_s8 *)"game", (legacy_s8 *)"--controller-vibration:off",
								  (legacy_s8 *)"--fps:invalid"};
	expect_startup_option_error(sizeof(later_invalid) / sizeof(later_invalid[0]), later_invalid);
#else
	/* Android uses its existing Vibration launcher setting.
	 * Other backends have no rumble option. */
	legacy_s8 *arguments[] = {(legacy_s8 *)"game", (legacy_s8 *)"--controller-vibration:off",
							  (legacy_s8 *)"--controller-vibration:on",
							  (legacy_s8 *)"--controller-vibration:invalid"};
	reset_startup_hypervision();
	init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
#endif
}

static void test_startup_game_version(void)
{
	legacy_s8 *arguments[] = {(legacy_s8 *)"game"};
	valid_game_version = 0;
	startup_error_calls = startup_cleanup_calls = 0;
	startup_audio_calls = startup_video_calls = 0;
	if (setjmp(exit_jump) == 0) {
		init_main(sizeof(arguments) / sizeof(arguments[0]), arguments);
		assert(0);
	}
	assert(startup_exit_status != 0);
	assert(startup_error_calls == 1 && startup_cleanup_calls == 1);
	assert(startup_audio_calls == 0 && startup_video_calls == 0);
	valid_game_version = 1;
}

int main(void)
{
	static legacy_s8 *arguments[][8] = {
		{(legacy_s8 *)"game"},
		{(legacy_s8 *)"game", (legacy_s8 *)"/h", (legacy_s8 *)"/ns", (legacy_s8 *)"/nd"},
		{(legacy_s8 *)"game", (legacy_s8 *)"/sSB", (legacy_s8 *)"/unknown"},
		{(legacy_s8 *)"game", (legacy_s8 *)"/ssb", (legacy_s8 *)"/sAD", (legacy_s8 *)"/s"},
		{(legacy_s8 *)"game", (legacy_s8 *)"/sxy", (legacy_s8 *)"/sSb", (legacy_s8 *)"ignore"},
	};
	static legacy_u32 boundaries[] = {0, 34, 35, 54, 55, 74, 75, 99, 100, 65535};
	static legacy_u32 scenario;
	static legacy_s16 counts[] = {1, 4, 3, 4, 4};
	for (scenario = 0; scenario < 110; scenario++) {
		trace(scenario);
		geometry_ticks = boundaries[scenario % 10];
		clear_ticks = 15;
		partial_ticks = (scenario & 1) ? 15 : 16;
		audio_failure = scenario >= 100;
		timer_calls = status_calls = 0;
		audiodriverstring[0] = 's';
		audiodriverstring[1] = 't';
		detail_level = slow_video_mgmt = -7;
		if (setjmp(exit_jump) == 0) {
			init_main(counts[scenario % 5], arguments[scenario % 5]);
			trace(27);
		}
		trace(timer_calls);
		trace(status_calls);
		trace(detail_level);
		trace(slow_video_mgmt);
		if (!audio_failure) {
			trace(framespersec);
			trace(configured_frame_rate);
			trace(slow_video_mgmt_copy);
			trace(video_uses_page_flipping);
			trace(video_page_count);
			trace(textresprefix);
		}
	}
	test_menu_lifecycle();
#ifdef STARTUP_RECORD_BASELINE
	printf("Startup fingerprint: %08" LEGACY_PRIx32 "\n", trace_hash);
#else
	assert(trace_hash == UINT32_C(0x00524607));
#endif
	test_startup_game_version();
	test_startup_intro_option();
	test_startup_physics_options();
	test_startup_owoot_options();
#ifdef RESTUNTS_SDL3
	test_startup_hypervision_options();
	test_startup_ogg_music_options();
	test_startup_sound_options();
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
	test_startup_control_layout_options();
#endif
#endif
	test_startup_fps_display_options();
	test_startup_mph_display_options();
	test_startup_dashboard_options();
	test_startup_multi_core_options();
	test_startup_video_mode_options();
	test_startup_fullscreen_options();
#ifdef STARTUP_VIRTUAL_KEYBOARD_OPTION
	test_startup_virtual_keyboard_option();
#endif
	test_startup_input_method_options();
#ifdef STARTUP_CONTROLLER_BINDINGS
	test_startup_controller_bindings();
#endif
	test_startup_widescreen_options();
	test_startup_controller_vibration_options();
	puts("startup option tests passed");
	return 0;
}
