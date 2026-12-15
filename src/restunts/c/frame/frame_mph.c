#include "frame_internal.h"
#ifdef RESTUNTS_SDL3
#include "../hires/widescreen.h"
#endif
#include "../video/video_color.h"
#include "frame_fps.h"
#include "../game_input.h"
#include "../ui/ui_text.h"
#include "../shape2d/shape2d.h"
#include "../shape2d/shape2d_internal.h"
#include "../externs.h"
#include "../platform.h"
#include "../video/video_frame.h"
#include "../memmgr.h"

enum {
	MPH_TEXT_SCREEN_WIDTH = 320,
	MPH_TEXT_SCREEN_HEIGHT = 200,
	MPH_TEXT_BOTTOM_MARGIN = 3,
	MPH_TEXT_SHADOW_SIZE = 1,
	MPH_TEXT_MAX_DIGITS = 3,
	MPH_TEXT_NUMBER_BASE = 10,
	MPH_TEXT_SPEED_SHIFT = LEGACY_BYTE_BITS,
	MPH_TEXT_SHADOW_COLOR = 0,
	MPH_TEXT_BUFFER_SIZE = MPH_TEXT_MAX_DIGITS + sizeof(" MPH"),
	MPH_TEXT_LINE_COUNT = 2,
	MPH_TEXT_PAGE_COUNT = 2,
	MPH_TEXT_SPRITE_FLAGS = 15,
	MPH_TEXT_PARAGRAPH_BYTES = 16,
	MPH_GEAR_SPACE_DIVISOR = 2,
	MPH_RPM_GREEN_COUNT = 8,
	MPH_RPM_BAR_COUNT = MPH_RPM_GREEN_COUNT + 2,
	MPH_RPM_BARS_PER_GLYPH = 2,
	MPH_RPM_BAR_GAP = 1,
	MPH_RPM_MIN_SLOT_WIDTH = 1 + MPH_RPM_BAR_GAP,
	MPH_RPM_GREEN = 2,
	MPH_RPM_RED = 4
};

static struct SPRITE far *mph_background[MPH_TEXT_PAGE_COUNT];
static struct SPRITE mph_target[MPH_TEXT_PAGE_COUNT];
static legacy_u8 mph_background_valid[MPH_TEXT_PAGE_COUNT];
static legacy_u16 mph_background_width;
static legacy_u16 mph_background_height;
static legacy_u16 mph_page_count;

static legacy_u16 frame_mph_format_number(legacy_s8 *text, legacy_u16 value)
{
	legacy_s8 digits[MPH_TEXT_MAX_DIGITS];
	legacy_u16 count = 0;
	do {
		digits[count++] = (legacy_s8)('0' + value % MPH_TEXT_NUMBER_BASE);
		value /= MPH_TEXT_NUMBER_BASE;
	} while (value != 0);
	for (legacy_u16 i = 0; i < count; i++) {
		text[i] = digits[count - i - 1U];
	}
	text[count] = 0;
	return count;
}

static legacy_s16 frame_mph_gauge_width(void)
{
	legacy_s16 width =
		font_text_width((const legacy_s8 *)"U") * (MPH_RPM_BAR_COUNT / MPH_RPM_BARS_PER_GLYPH);
	legacy_s16 minimum_width = MPH_RPM_BAR_COUNT * MPH_RPM_MIN_SLOT_WIDTH;
	return width < minimum_width ? minimum_width : width;
}

legacy_s16 frame_mph_initialize(void)
{
	/* Size both lines for the race HUD font, including variable-width digits. */
	font_set_fontdef();
	legacy_s16 maximum_width = 0;
	legacy_s8 text[MPH_TEXT_BUFFER_SIZE];
	for (legacy_u16 speed = 0; speed <= (LEGACY_U16_MAX >> MPH_TEXT_SPEED_SHIFT); speed++) {
		legacy_u16 count = frame_mph_format_number(text, speed);
		copy_string(text + count, " MPH");
		legacy_s16 width = font_text_width(text);
		if (width > maximum_width) {
			maximum_width = width;
		}
	}
	legacy_s16 widest_gear = 0;
	for (legacy_u16 gear = 0; gear < SIMD_GEAR_RATIO_COUNT; gear++) {
		frame_mph_format_number(text, gear);
		legacy_s16 width = font_text_width(text);
		if (width > widest_gear) {
			widest_gear = width;
		}
	}
	legacy_s16 gauge_line_width = widest_gear + frame_mph_gauge_width() +
								  font_text_width((const legacy_s8 *)" ") / MPH_GEAR_SPACE_DIVISOR;
	if (gauge_line_width > maximum_width) {
		maximum_width = gauge_line_width;
	}
	mph_background_width = maximum_width + MPH_TEXT_SHADOW_SIZE;
	mph_background_height = MPH_TEXT_LINE_COUNT * (font_glyph_height + MPH_TEXT_SHADOW_SIZE);
	if (mph_background_width > MPH_TEXT_SCREEN_WIDTH ||
		mph_background_height > MPH_TEXT_SCREEN_HEIGHT || maximum_width <= 0) {
		return 1;
	}
	legacy_u16 pages = video_uses_page_flipping != 0 ? MPH_TEXT_PAGE_COUNT : 1;
	/* sprite_make_wnd rounds down to paragraphs, then reserves one extra. Check
	 * both pages before allocating so race setup can report insufficient memory. */
	legacy_u32 paragraphs =
		((legacy_u32)mph_background_width * mph_background_height + SHAPE2D_HEADER_SIZE) /
			MPH_TEXT_PARAGRAPH_BYTES +
		1U;
	if (mmgr_get_res_ofs_diff_scaled() < paragraphs * MPH_TEXT_PARAGRAPH_BYTES * pages) {
		return 1;
	}
	mph_page_count = pages;
	for (legacy_u16 page = 0; page < mph_page_count; page++) {
		mph_background[page] =
			sprite_make_wnd(mph_background_width, mph_background_height, MPH_TEXT_SPRITE_FLAGS);
		mph_background_valid[page] = 0;
	}
	return 0;
}

void frame_mph_shutdown(void)
{
	while (mph_page_count != 0) {
		legacy_u16 page = --mph_page_count;
		/* Capture uses the measured HUD size; freeing uses the allocated row table. */
		shape2d_put_word((legacy_u8 far *)mph_background[page]->sprite_bitmapptr +
							 offsetof(struct SHAPE2D, height),
						 mph_background_height);
		sprite_free_wnd(mph_background[page]);
		mph_background[page] = 0;
		mph_background_valid[page] = 0;
	}
}

static legacy_u16 frame_mph_page(void)
{
	return video_uses_page_flipping != 0 ? (legacy_u16)frame_buffer_index : 0;
}

void frame_mph_restore_text(void)
{
	legacy_u16 page = frame_mph_page();
#ifdef RESTUNTS_SDL3
	if (widescreen_active()) {
		if (page < mph_page_count) {
			mph_background_valid[page] = 0;
		}
		return;
	}
#endif
	if (page >= mph_page_count || mph_background_valid[page] == 0) {
		return;
	}
	mph_background_valid[page] = 0;
	struct SPRITE saved_context[SPRITE_STATE_COUNT];
	sprite_save_context(saved_context);
	/* Without page flipping, frame entry targets the render window while the
	 * completed HUD lives on the display. Restore exactly the captured target. */
	sprite_select_target(&mph_target[page]);
	mouse_draw_opaque_check();
	sprite_shape_to_1_alt(mph_background[page]->sprite_bitmapptr);
	mouse_draw_transparent_check();
	sprite_restore_context(saved_context);
}

static legacy_u16 frame_mph_lit_bars(const struct CARSTATE *car, const struct SIMD *simd)
{
	if (simd == 0) {
		return 0;
	}
	legacy_u16 rpm = (legacy_u16)car->car_currpm;
	legacy_u16 max_rpm = (legacy_u16)simd->max_rpm;
	if (max_rpm != 0 && rpm >= max_rpm) {
		return MPH_RPM_BAR_COUNT;
	}
	legacy_u16 upshift_rpm = (legacy_u16)simd->upshift_rpm;
	if (upshift_rpm == 0 || (max_rpm != 0 && upshift_rpm > max_rpm)) {
		upshift_rpm = max_rpm;
	}
	if (upshift_rpm == 0) {
		return 0;
	}
	/* Automatic transmission requests an upshift only above this threshold. */
	if (rpm > upshift_rpm) {
		return MPH_RPM_GREEN_COUNT + 1U;
	}
	return (legacy_u16)(((legacy_u32)rpm * MPH_RPM_GREEN_COUNT + upshift_rpm - 1U) / upshift_rpm);
}

static void frame_mph_draw_gauge(legacy_s16 x, legacy_s16 y, legacy_s16 width, legacy_u16 lit_bars)
{
	legacy_s16 left = x;
	for (legacy_u16 bar = 0; bar < lit_bars; bar++) {
		/* Divide the whole width so an odd U advance does not shrink the gauge. */
		legacy_s16 right = x + width * (bar + 1U) / MPH_RPM_BAR_COUNT;
		legacy_s16 bar_width = right - left - MPH_RPM_BAR_GAP;
		/* Narrow slots still leave a gap, with the shadow directly below the bar. */
		legacy_s16 shadow_x = bar_width > MPH_TEXT_SHADOW_SIZE ? MPH_TEXT_SHADOW_SIZE : 0;
		bar_width -= shadow_x;
		legacy_s16 color = bar < MPH_RPM_GREEN_COUNT ? MPH_RPM_GREEN : MPH_RPM_RED;
		sprite_fill_rect(left + shadow_x, y + MPH_TEXT_SHADOW_SIZE, bar_width, font_glyph_height,
						 MPH_TEXT_SHADOW_COLOR);
		sprite_fill_rect(left, y, bar_width, font_glyph_height, color);
		left = right;
	}
}

struct RECTANGLE *frame_mph_draw_text(legacy_s16 screen_bottom)
{
	legacy_u16 page = frame_mph_page();
	if (mph_display_enabled == FRAME_MPH_DISPLAY_OFF || idle_expired != 0 ||
		page >= mph_page_count) {
		return &empty_rect;
	}
	/* Actual road speed is Q8 MPH; engine/rev speed also includes wheelspin. */
	const struct CARSTATE *car = frame_viewed_car_state();
	legacy_u16 speed = car->car_actual_speed >> MPH_TEXT_SPEED_SHIFT;
	legacy_s8 speed_text[MPH_TEXT_BUFFER_SIZE];
	legacy_u16 count = frame_mph_format_number(speed_text, speed);
	copy_string(speed_text + count, " MPH");
	legacy_s16 speed_x = REPLAY_TEXT_RIGHT_X - font_text_width(speed_text);
	legacy_s8 gear_text[MPH_TEXT_MAX_DIGITS + 1];
	frame_mph_format_number(gear_text, (legacy_u8)car->car_current_gear);
	legacy_s16 gauge_width = frame_mph_gauge_width();
	legacy_s16 gauge_x = REPLAY_TEXT_RIGHT_X - gauge_width;
	legacy_s16 gear_x = gauge_x - font_text_width(gear_text) -
						font_text_width((const legacy_s8 *)" ") / MPH_GEAR_SPACE_DIVISOR;
	legacy_s16 line_height = font_glyph_height + MPH_TEXT_SHADOW_SIZE;
	static struct RECTANGLE bounds;
	bounds.left = speed_x < gear_x ? speed_x : gear_x;
	bounds.right = REPLAY_TEXT_RIGHT_X + MPH_TEXT_SHADOW_SIZE;
	bounds.bottom = screen_bottom - MPH_TEXT_BOTTOM_MARGIN;
	bounds.top = bounds.bottom - MPH_TEXT_LINE_COUNT * line_height;
	legacy_s16 width = bounds.right - bounds.left;
	legacy_s16 height = bounds.bottom - bounds.top;
	if (bounds.left < 0 || bounds.top < 0 || width > mph_background_width ||
		height > mph_background_height) {
		return &empty_rect;
	}
	struct SPRITE saved_context[SPRITE_STATE_COUNT];
	sprite_save_context(saved_context);
	sprite_set_target_clip_bounds(0, MPH_TEXT_SCREEN_WIDTH, 0, MPH_TEXT_SCREEN_HEIGHT);
#ifdef RESTUNTS_SDL3
	legacy_s32 wide = widescreen_active();
	if (wide != 0) {
		widescreen_overlay_begin(WIDESCREEN_OVERLAY_RIGHT);
	} else
#endif
	{
		mph_target[page] = drawing_sprite;
		struct SHAPE2D far *background = mph_background[page]->sprite_bitmapptr;
		shape2d_put_word((legacy_u8 far *)background + offsetof(struct SHAPE2D, width), width);
		shape2d_put_word((legacy_u8 far *)background + offsetof(struct SHAPE2D, height), height);
		/* Restore the composed scene next frame, including behind falling RPM bars. */
		sprite_clear_shape_alt(background, bounds.left, bounds.top);
		mph_background_valid[page] = 1;
	}
	legacy_s16 gear_y = bounds.top + line_height;
	legacy_s16 text_color = VIDEO_UI_COLOR(dialog_fnt_colour);
	intro_draw_text(speed_text, speed_x, bounds.top, text_color, MPH_TEXT_SHADOW_COLOR);
	intro_draw_text(gear_text, gear_x, gear_y, text_color, MPH_TEXT_SHADOW_COLOR);
	frame_mph_draw_gauge(gauge_x, gear_y, gauge_width,
						 frame_mph_lit_bars(car, frame_viewed_car_simd(car)));
#ifdef RESTUNTS_SDL3
	if (wide != 0) {
		widescreen_overlay_end();
	}
#endif
	sprite_restore_context(saved_context);
	return &bounds;
}
