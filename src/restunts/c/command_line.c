#include "command_line.h"
#include "platform.h"

#ifndef RESTUNTS_GIT_HASH
#define RESTUNTS_GIT_HASH "source-archive"
#endif
#ifndef RESTUNTS_BUILD_DATE
#define RESTUNTS_BUILD_DATE __DATE__
#endif

#define COMMAND_LINE_GIT_HASH_LENGTH 7U
#define COMMAND_LINE_FIRST_OPTION_INDEX 1
#define COMMAND_LINE_DATA_DIRECTORY_ARGUMENT_COUNT 2

#if defined(RESTUNTS_SDL3) || defined(RESTUNTS_AMIGA)
#define COMMAND_LINE_NEWLINE "\n"
#else
#define COMMAND_LINE_NEWLINE "\r\n"
#endif

static const legacy_s8 command_line_version_prefix[] =
	"Chocolate Stunts (Restunts)" COMMAND_LINE_NEWLINE "Version ";
static const legacy_s8 command_line_revision[] = RESTUNTS_GIT_HASH;
static const legacy_s8 command_line_version_suffix[] =
	" (" RESTUNTS_BUILD_DATE ")" COMMAND_LINE_NEWLINE;

static const legacy_s8 command_line_help[] = COMMAND_LINE_NEWLINE
#if defined(RESTUNTS_SDL3) || defined(RESTUNTS_AMIGA)
	"Usage: restunts [--data-dir DIR] [options]" COMMAND_LINE_NEWLINE
#elif defined(RESTUNTS_DOS16) && defined(RESTUNTS_FULL)
	"Usage: restunts.exe [--data-dir DIR] [options]" COMMAND_LINE_NEWLINE
#else
	"Usage: restunts.exe [options]" COMMAND_LINE_NEWLINE
#endif
	COMMAND_LINE_NEWLINE "  --help, -h       Show this help and exit." COMMAND_LINE_NEWLINE
	"  --version, -v    Show the build version and exit." COMMAND_LINE_NEWLINE
#if defined(RESTUNTS_SDL3) && !defined(__DJGPP__)
	"  --licenses       Show dependency notices and exit; use alone." COMMAND_LINE_NEWLINE
#endif
	COMMAND_LINE_NEWLINE
#if defined(RESTUNTS_SDL3) || defined(RESTUNTS_AMIGA) ||                                           \
	(defined(RESTUNTS_DOS16) && defined(RESTUNTS_FULL))
	"  --data-dir DIR   Read game data and saves in DIR; must be first." COMMAND_LINE_NEWLINE
#endif
	"  --nointro        Skip the startup intro." COMMAND_LINE_NEWLINE
	"  --nosound        Alias for /ns; overrides sound mode regardless of "
	"order." COMMAND_LINE_NEWLINE
#ifdef RESTUNTS_SDL3
#ifdef __DJGPP__
	"  --videomode:vga|ega|cga  Select classic graphics; default VGA; supply "
#else
	"  --videomode:vga|ega|cga|tandy  Select classic graphics; default VGA; supply "
#endif
	"once." COMMAND_LINE_NEWLINE
#ifdef __DJGPP__
	"  --soundmode:pc-speaker|adlib|mt-32  Select original synthesized audio; default "
#else
	"  --soundmode:pc-speaker|tandy|adlib|mt-32  Select original synthesized audio; default "
#endif
	"adlib." COMMAND_LINE_NEWLINE
#if !defined(__DJGPP__)
	"  --mt-32-rom-dir DIR  Folder containing user-supplied MT-32 ROM images." COMMAND_LINE_NEWLINE
	"  --mt-32-model ID  Choose a detected ROM set; required when several "
	"exist." COMMAND_LINE_NEWLINE "  --list-mt-32-roms DIR  List complete ROM sets as JSON without "
	"starting the game." COMMAND_LINE_NEWLINE
#endif
	"  --widescreen:on|off  Enable widescreen HyperVision races/replays; default "
	"off." COMMAND_LINE_NEWLINE
	"  --ogg:on|off     Start with Ogg replacements enabled/disabled; supply "
	"once." COMMAND_LINE_NEWLINE
#ifndef __DJGPP__
	"  --multi-core:on|off  Enable/disable multi-core rendering; supply once." COMMAND_LINE_NEWLINE
#endif
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__) && !defined(__DJGPP__)
	"  --fullscreen:on|off  Start fullscreen/windowed; supply once." COMMAND_LINE_NEWLINE
	"  --virtual-keyboard  Show the in-game keyboard when editing text." COMMAND_LINE_NEWLINE
#endif
#if !defined(__ANDROID__) && !defined(__DJGPP__)
	"  --input-method:keyboard|joystick|mouse  Select initial driving input; default "
	"keyboard; supply once." COMMAND_LINE_NEWLINE
	"  --controller-bindings:PROFILE  Apply a profile from the Controller bindings "
	"dialog." COMMAND_LINE_NEWLINE
#endif
#ifndef __ANDROID__
	"  --controller-vibration:on|off  Enable/disable controller vibration; supply "
	"once." COMMAND_LINE_NEWLINE
#endif
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
	"  --control-layout:on|off  Show/hide the touch controls; supply once." COMMAND_LINE_NEWLINE
#endif
#endif
	"  --fps:on|off     Start with FPS display enabled/disabled; supply "
	"once." COMMAND_LINE_NEWLINE
	"  --mph:on|off     Show MPH while driving (Shift+F11); default off; "
	"supply once." COMMAND_LINE_NEWLINE
	"  --dashboard:on|off  Show/hide the dashboard when starting a drive; "
	"default on; supply once." COMMAND_LINE_NEWLINE COMMAND_LINE_NEWLINE
	"  --pg:on|off      Enable/disable the original power gear bug." COMMAND_LINE_NEWLINE
	"  --lc:on|off      Enable/disable original collision behavior." COMMAND_LINE_NEWLINE
	"  --lcb:on|off     Enable/disable the original left corner bias." COMMAND_LINE_NEWLINE
	"  --dws:on|off     Enable/disable original Dual-Way Switching." COMMAND_LINE_NEWLINE
	"  --cfg:on|off     Enable/disable Chicane fast-grass." COMMAND_LINE_NEWLINE
	"  --amigagrass     Use original Amiga grass grip (stock cars)." COMMAND_LINE_NEWLINE
	"  --owoot[:on|off] Enable/disable One Wheel On/Over Track rules." COMMAND_LINE_NEWLINE
	"                   --owoot is shorthand for "
	"--owoot:on." COMMAND_LINE_NEWLINE COMMAND_LINE_NEWLINE
#ifdef RESTUNTS_SDL3
	"  --hv:auto        Enable HyperVision with automatic quality." COMMAND_LINE_NEWLINE
	"  --hv:full        Lock HyperVision: full track at 1280x800." COMMAND_LINE_NEWLINE
	"  --hv:high        Lock HyperVision: large visibility mask at 1280x800." COMMAND_LINE_NEWLINE
	"  --hv:medium      Lock HyperVision: large visibility mask at 640x400." COMMAND_LINE_NEWLINE
	"  --hv:low         Lock HyperVision: large visibility mask at 320x200." COMMAND_LINE_NEWLINE
	"                   Supply exactly one preset." COMMAND_LINE_NEWLINE COMMAND_LINE_NEWLINE
#endif
	"  /ns              Start with music and sound effects disabled." COMMAND_LINE_NEWLINE
#ifdef RESTUNTS_SDL3
	"  /sXX             Legacy selection; use --soundmode for native audio." COMMAND_LINE_NEWLINE
	"  /h               Legacy video switch; use --videomode for classic "
	"graphics." COMMAND_LINE_NEWLINE
#elif defined(RESTUNTS_AMIGA)
	"  /sXX             Legacy selection; Amiga uses Paula with AdLib "
	"instruments." COMMAND_LINE_NEWLINE
	"  /h               Legacy switch; Amiga always uses 320x200, 32 colors." COMMAND_LINE_NEWLINE
#else
	"  /sXX             Load DOS audio driver XX15.DRV." COMMAND_LINE_NEWLINE
	"                   IDs: AD (AdLib), PC (PC speaker), MT (MT-32), "
	"TD." COMMAND_LINE_NEWLINE "                   SB selects AdLib FM for "
	"Sound Blaster cards." COMMAND_LINE_NEWLINE "  /h               Request legacy Hercules/mode-4 "
	"initialization." COMMAND_LINE_NEWLINE
#endif
	"  /nd              Recognized legacy switch with no "
	"effect." COMMAND_LINE_NEWLINE COMMAND_LINE_NEWLINE
	"Defaults: intro and sound on; --pg:on, --lc:on, --lcb:on, --dws:on, --cfg:on; "
	"--owoot:off." COMMAND_LINE_NEWLINE
	"With --cfg:off, chicane off-road areas use the terrain surface." COMMAND_LINE_NEWLINE
	"Amiga grass grip starts off; enable with --amigagrass." COMMAND_LINE_NEWLINE
#ifdef RESTUNTS_SDL3
	"Video mode starts at VGA; HyperVision always uses VGA graphics." COMMAND_LINE_NEWLINE
	"HyperVision starts off. F12 and Shift+F12 change it during play." COMMAND_LINE_NEWLINE
#ifndef __DJGPP__
	"Multi-core rendering starts on." COMMAND_LINE_NEWLINE
#endif
	"Ogg music starts off. Shift+F10 switches music sources outside races." COMMAND_LINE_NEWLINE
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__) && !defined(__DJGPP__)
	"Fullscreen starts off. Alt+Enter toggles fullscreen during play." COMMAND_LINE_NEWLINE
#endif
#ifndef __ANDROID__
	"Controller vibration starts on." COMMAND_LINE_NEWLINE
#endif
#elif defined(RESTUNTS_AMIGA)
	"Amiga 500+: 68000, ECS, 320x200, 32 colors, four Paula voices." COMMAND_LINE_NEWLINE
#else
	"AdLib is the default driver. F12 toggles SuperSight; no "
	"presets." COMMAND_LINE_NEWLINE
#endif
	"FPS display starts off. F11 toggles it during play." COMMAND_LINE_NEWLINE
	"Physics switches are case-insensitive; the last on/off value wins." COMMAND_LINE_NEWLINE
#ifdef RESTUNTS_SDL3
	"Video mode and widescreen options are case-insensitive." COMMAND_LINE_NEWLINE
	"HyperVision presets and Ogg music options are also case-insensitive." COMMAND_LINE_NEWLINE
#ifndef __DJGPP__
	"Multi-core rendering options are case-insensitive." COMMAND_LINE_NEWLINE
#endif
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__) && !defined(__DJGPP__)
	"Fullscreen options are case-insensitive." COMMAND_LINE_NEWLINE
#endif
#if !defined(__ANDROID__) && !defined(__DJGPP__)
	"Input method options are case-insensitive." COMMAND_LINE_NEWLINE
#endif
#ifndef __ANDROID__
	"Controller vibration options are case-insensitive." COMMAND_LINE_NEWLINE
#endif
#endif
	"FPS display options are case-insensitive." COMMAND_LINE_NEWLINE
	"Other switch names are case-sensitive; keep legacy names lowercase." COMMAND_LINE_NEWLINE
	"For example, /sAD uses lowercase s and a two-letter audio driver ID." COMMAND_LINE_NEWLINE
	"The first --help/-h or --version/-v request wins." COMMAND_LINE_NEWLINE;

static legacy_s16 command_line_matches(const legacy_s8 *argument, const legacy_char *option)
{
	while (*argument != 0 && *argument == *option) {
		argument++;
		option++;
	}
	return *argument == 0 && *option == 0;
}

static legacy_u16 command_line_revision_length(void)
{
	legacy_u16 length = 0;
	legacy_u8 is_hash = 1;
	while (command_line_revision[length] != 0) {
		legacy_s8 digit = command_line_revision[length++];
		if (!((digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f') ||
			  (digit >= 'A' && digit <= 'F'))) {
			is_hash = 0;
		}
	}
	return is_hash != 0 && length > COMMAND_LINE_GIT_HASH_LENGTH ? COMMAND_LINE_GIT_HASH_LENGTH
																 : length;
}

static legacy_s16 command_line_write(const legacy_s8 *text, legacy_u16 length)
{
	return dos_write_stdout(text, length) == (legacy_s16)length ? COMMAND_LINE_SUCCESS
																: COMMAND_LINE_FAILURE;
}

static legacy_s16 command_line_print_version(void)
{
	if (command_line_write(command_line_version_prefix, sizeof(command_line_version_prefix) - 1U) !=
			COMMAND_LINE_SUCCESS ||
		command_line_write(command_line_revision, command_line_revision_length()) !=
			COMMAND_LINE_SUCCESS ||
		command_line_write(command_line_version_suffix, sizeof(command_line_version_suffix) - 1U) !=
			COMMAND_LINE_SUCCESS) {
		return COMMAND_LINE_FAILURE;
	}
	return COMMAND_LINE_SUCCESS;
}

legacy_s16 command_line_print_info(legacy_s32 argc, legacy_s8 *argv[])
{
	legacy_s32 first_option = COMMAND_LINE_FIRST_OPTION_INDEX;
#if defined(RESTUNTS_SDL3) || defined(RESTUNTS_AMIGA) ||                                           \
	(defined(RESTUNTS_DOS16) && defined(RESTUNTS_FULL))
	if (argc > first_option && command_line_matches(argv[first_option], "--data-dir")) {
		first_option += COMMAND_LINE_DATA_DIRECTORY_ARGUMENT_COUNT;
	}
#endif
	for (legacy_s32 index = first_option; index < argc; index++) {
		legacy_s16 show_help =
			command_line_matches(argv[index], "--help") || command_line_matches(argv[index], "-h");
		if (show_help != 0 || command_line_matches(argv[index], "--version") ||
			command_line_matches(argv[index], "-v")) {
			if (command_line_print_version() != COMMAND_LINE_SUCCESS) {
				return COMMAND_LINE_FAILURE;
			}
			if (show_help != 0) {
				return command_line_write(command_line_help, sizeof(command_line_help) - 1U);
			}
			return COMMAND_LINE_SUCCESS;
		}
	}
	return COMMAND_LINE_CONTINUE;
}
