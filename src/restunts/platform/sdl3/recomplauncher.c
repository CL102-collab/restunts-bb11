#include <stdio.h>
#include <SDL3/SDL.h>
#include "../../c/command_line.h"
#include "../../c/fileio.h"
#include "../../c/memmgr.h"
#include "../../c/opponent/unit_learning_cache.h"
#include "recomplauncher.h"
#include "sdl3.h"

#define COPY_BUFFER_SIZE 32768U

static const legacy_char READY_FILE[] = ".stunts-ready";
static const legacy_char READY_TEXT[] = "Chocolate Stunts game data\n";
static const legacy_char GAME_DIRECTORY[] = "game";
static const legacy_char IMPORT_DIRECTORY[] = "chocolate-stunts-import";
static const legacy_char INVALID_GAME[] =
	"Select the folder containing the original Brøderbund Stunts 1.1 (Feb 12 1991) files.";

static legacy_u16 is_game_file(const legacy_char *filename)
{
	static const legacy_char *const extensions[] = {
		".3sh", ".cod", ".cshig", ".csrpl", ".cstrk", ".dif", ".drv", ".fnt",
		".h3d", ".hdr", ".hig",	  ".kms",	".p3s",	  ".pes", ".plb", ".pre",
		".psh", ".pvs", ".res",	  ".rpl",	".sfx",	  ".trk", ".vce", ".vsh"};
	const legacy_char *extension = SDL_strrchr(filename, '.');
	if (extension != NULL) {
		for (size_t index = 0; index < SDL_arraysize(extensions); ++index) {
			if (SDL_strcasecmp(extension, extensions[index]) == 0) {
				return 1;
			}
		}
	}
	return 0;
}

static legacy_u16 copy_file(const legacy_char *source, const legacy_char *destination)
{
	/* Create a writable copy, even when the player's original is read-only. */
	SDL_IOStream *input = SDL_IOFromFile(source, "rb");
	if (input == NULL) {
		return 0;
	}
	SDL_IOStream *output = SDL_IOFromFile(destination, "wb");
	legacy_u16 copied = 0;
	if (output != NULL) {
		legacy_u8 buffer[COPY_BUFFER_SIZE];
		size_t count;
		while ((count = SDL_ReadIO(input, buffer, sizeof(buffer))) != 0 &&
			   SDL_WriteIO(output, buffer, count) == count) {
		}
		copied = count == 0 && SDL_GetIOStatus(input) == SDL_IO_STATUS_EOF;
		copied = SDL_CloseIO(output) && copied;
	}
	return SDL_CloseIO(input) && copied;
}

static SDL_EnumerationResult SDLCALL copy_game_file(void *userdata, const legacy_char *directory,
													const legacy_char *filename)
{
	if (!is_game_file(filename)) {
		return SDL_ENUM_CONTINUE;
	}
	const legacy_char *stage = userdata;
	legacy_char *source = NULL;
	legacy_char *destination = NULL;
	SDL_PathInfo info;
	legacy_u16 copied =
		SDL_asprintf(&source, "%s%s", directory, filename) >= 0 && SDL_GetPathInfo(source, &info);
	if (copied && info.type == SDL_PATHTYPE_FILE) {
		copied = SDL_asprintf(&destination, "%s/%s", stage, filename) >= 0 &&
				 copy_file(source, destination);
	}
	if (!copied) {
		fprintf(stderr, "Cannot import %s: %s\n", filename, SDL_GetError());
	}
	SDL_free(destination);
	SDL_free(source);
	return copied ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
}

static SDL_EnumerationResult SDLCALL install_missing_file(void *userdata,
														  const legacy_char *directory,
														  const legacy_char *filename)
{
	const legacy_char *game = userdata;
	legacy_char *source = NULL;
	legacy_char *destination = NULL;
	legacy_u16 installed = SDL_asprintf(&destination, "%s/%s", game, filename) >= 0 &&
						   (SDL_GetPathInfo(destination, NULL) ||
							(SDL_asprintf(&source, "%s%s", directory, filename) >= 0 &&
							 SDL_RenamePath(source, destination)));
	SDL_free(destination);
	SDL_free(source);
	return installed ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
}

static legacy_u16 valid_game(const legacy_char *directory)
{
	return sdl3_enter_data_directory(directory) == 0 &&
		   (file_paras("main.res", 0) != 0 || file_paras("main.pre", 0) != 0) &&
		   file_paras("fontdef.fnt", 0) != 0 && file_paras("fontn.fnt", 0) != 0 &&
		   file_game_version_matches() != 0;
}

static void progress(const legacy_char *line)
{
	puts(line);
	fflush(stdout);
}

static legacy_u16 publish_game(const legacy_char *stage, const legacy_char *marker,
							   legacy_char *game, const legacy_char *ready)
{
	if (!SDL_GetPathInfo(game, NULL)) {
		return SDL_SaveFile(marker, READY_TEXT, sizeof(READY_TEXT) - 1) &&
			   SDL_RenamePath(stage, game);
	}
	/* A player can restore a save before Easy Setup. Keep the restored files
	 * and finish the import by placing only resources missing from the folder. */
	return SDL_EnumerateDirectory(stage, install_missing_file, game) && valid_game(game) &&
		   SDL_SaveFile(marker, READY_TEXT, sizeof(READY_TEXT) - 1) &&
		   SDL_RenamePath(marker, ready);
}

static legacy_u16 import_game(const legacy_char *data, legacy_char *game, const legacy_char *ready)
{
	/* RecompLauncher gives the setup process an empty temp directory on the
	 * install drive. Publish the import only once it has been validated. */
#ifdef _WIN32
	const legacy_char *temporary = SDL_getenv("TEMP");
#else
	const legacy_char *temporary = SDL_getenv("TMPDIR");
#endif
	legacy_char *stage = NULL;
	legacy_char *marker = NULL;
	legacy_u16 imported = 0;
	if (temporary == NULL || temporary[0] == '\0') {
		fputs("Start setup from RecompLauncher so it can provide a temporary folder.\n", stderr);
		return 0;
	}
	if (SDL_asprintf(&stage, "%s/%s", temporary, IMPORT_DIRECTORY) < 0 ||
		SDL_asprintf(&marker, "%s/%s", stage, READY_FILE) < 0 || SDL_GetPathInfo(stage, NULL) ||
		!SDL_CreateDirectory(stage)) {
		fputs("Cannot create the temporary game data folder. Run setup again.\n", stderr);
	} else {
		progress("progress 0.1 Importing Stunts files");
		if (!SDL_EnumerateDirectory(".", copy_game_file, stage)) {
			fprintf(stderr, "Could not read all the Stunts files: %s\n", SDL_GetError());
		} else if (!valid_game(stage)) {
			fprintf(stderr, "%s\n", INVALID_GAME);
		} else if (sdl3_enter_data_directory(data) == 0 &&
				   publish_game(stage, marker, game, ready)) {
			progress("progress 1 Stunts files ready");
			imported = 1;
		} else {
			fprintf(stderr, "Cannot install the imported Stunts files in %s.\n", data);
		}
	}
	SDL_free(marker);
	SDL_free(stage);
	return imported;
}

legacy_int recomplauncher_prepare(legacy_int argc, legacy_char **argv)
{
	static const legacy_char folder_option[] = "--stunts-folder=";
	const size_t prefix_length = sizeof(folder_option) - 1U;
	const legacy_char *source = NULL;
	if (argc == 1 && SDL_strncmp(argv[0], folder_option, prefix_length) == 0 &&
		argv[0][prefix_length] != '\0') {
		source = argv[0] + prefix_length;
	} else if (argc != 0) {
		fputs("Usage: restunts --prepare-recomplauncher [--stunts-folder=DIR]\n", stderr);
		return COMMAND_LINE_FAILURE;
	}
	const legacy_char *data = SDL_getenv("RECOMPLAUNCHER_DATA");
	legacy_char *game = NULL;
	legacy_char *ready = NULL;
	legacy_int result = COMMAND_LINE_FAILURE;
	if (data == NULL || data[0] == '\0' || !SDL_CreateDirectory(data)) {
		fputs("RecompLauncher could not provide a writable game data folder.\n", stderr);
		return result;
	}
	if (SDL_asprintf(&game, "%s/%s", data, GAME_DIRECTORY) < 0 ||
		SDL_asprintf(&ready, "%s/%s", game, READY_FILE) < 0) {
		fputs("Cannot allocate the Stunts game data paths.\n", stderr);
	} else {
		mmgr_init_conventional_arena();
		if (source != NULL && !valid_game(source)) {
			fprintf(stderr, "%s\n", INVALID_GAME);
		} else if (SDL_GetPathInfo(ready, NULL)) {
			/* Set Up Again and updates must keep the managed copy and the files
			 * the game has written beside it, even when a source is supplied. */
			if (!valid_game(game)) {
				fprintf(stderr,
						"The managed Stunts data is incomplete. Move %s aside to keep your "
						"saves, then run setup again.\n",
						game);
			} else {
				progress("progress 1 Already built");
				result = COMMAND_LINE_SUCCESS;
			}
		} else if (source == NULL) {
			fprintf(stderr, "%s\n", INVALID_GAME);
		} else if (import_game(data, game, ready)) {
			result = COMMAND_LINE_SUCCESS;
		}
	}
	SDL_free(ready);
	SDL_free(game);
	return result;
}

legacy_u16 recomplauncher_enter_game(void)
{
	/* When running through Proton, RecompLauncher supplies this variable as a
	 * Windows path, while {data} in the manifest's arguments stays a Unix path. */
	const legacy_char *data = SDL_getenv("RECOMPLAUNCHER_DATA");
	legacy_char *game = NULL;
	legacy_u16 entered = data != NULL && data[0] != '\0' &&
						 SDL_asprintf(&game, "%s/%s", data, GAME_DIRECTORY) >= 0 &&
						 sdl3_enter_data_directory(game) == 0;
	SDL_free(game);
	if (!entered) {
		fputs("Cannot open the managed Stunts data folder. Run Easy Setup again.\n", stderr);
		return 0;
	}
	legacy_char *cache = NULL;
	if (SDL_asprintf(&cache, "%s/cache", data) < 0 || !SDL_CreateDirectory(cache) ||
		!unit_learning_cache_set_directory((const legacy_s8 *)cache)) {
		unit_learning_cache_set_directory((const legacy_s8 *)"");
		SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Cannot use the RecompLauncher AI cache folder");
	}
	SDL_free(cache);
	return 1;
}
