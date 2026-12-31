#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../../c/platform.h"
#include "../../c/extended/extended_file_dialog.h"
#include "car_zip.h"
#if defined(__ANDROID__) && !defined(RESTUNTS_HEADLESS)
#include <jni.h>
#include <SDL3/SDL.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#define FILE_HANDLE_COUNT 64U
#define FILE_FIRST_HANDLE 5U
#define FILE_PATH_SIZE 1024U
#define FILE_NAME_SIZE EXTENDED_FILE_NAME_CAPACITY

#ifdef _WIN32
#include "file_windows.h"
#else
typedef DIR NativeDirectory;

static NativeDirectory *native_directory_open(const legacy_char *path)
{
	return opendir(path);
}

static const legacy_char *native_directory_read(NativeDirectory *directory)
{
	struct dirent *entry = readdir(directory);
	return entry != NULL ? entry->d_name : NULL;
}

static void native_directory_close(NativeDirectory *directory)
{
	closedir(directory);
}

static FILE *native_file_open(const legacy_char *path, legacy_s16 create)
{
	return fopen(path, create == DOS_FILE_OPEN_EXISTING ? "rb" : "wb+");
}

static legacy_int native_file_remove(const legacy_char *path)
{
	return remove(path);
}

static legacy_u16 native_regular_file(const legacy_char *path)
{
	struct stat info;
	return stat(path, &info) == 0 && S_ISREG(info.st_mode);
}
#endif

#if defined(__ANDROID__) && defined(RESTUNTS_HEADLESS)
void android_saved_file_written(const legacy_s8 *path)
{
	/* The Android launcher publishes the command-line process's completed output. */
	(void)path;
}
#elif defined(__ANDROID__)
static const legacy_char android_save_method[] = "persistSavedFile";
static const legacy_char android_save_signature[] = "(Ljava/lang/String;)V";

void android_saved_file_written(const legacy_s8 *path)
{
	JNIEnv *env = SDL_GetAndroidJNIEnv();
	if (env == NULL) {
		SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Cannot share saved file %s: %s", path,
					SDL_GetError());
		return;
	}
	jobject activity = SDL_GetAndroidActivity();
	jclass activity_class = NULL;
	jmethodID persist = NULL;
	jstring filename = NULL;
	if (activity != NULL && !(*env)->ExceptionCheck(env)) {
		activity_class = (*env)->GetObjectClass(env, activity);
	}
	if (activity_class != NULL && !(*env)->ExceptionCheck(env)) {
		persist = (*env)->GetStaticMethodID(env, activity_class, android_save_method,
											android_save_signature);
	}
	if (persist != NULL && !(*env)->ExceptionCheck(env)) {
		filename = (*env)->NewStringUTF(env, (const legacy_char *)path);
	}
	if (filename != NULL && !(*env)->ExceptionCheck(env)) {
		(*env)->CallStaticVoidMethod(env, activity_class, persist, filename);
	}
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Cannot share saved file %s: Java exception",
					path);
	} else if (filename == NULL) {
		SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
					"Cannot share saved file %s: Android callback unavailable", path);
	}
	if (filename != NULL) {
		(*env)->DeleteLocalRef(env, filename);
	}
	if (activity_class != NULL) {
		(*env)->DeleteLocalRef(env, activity_class);
	}
	if (activity != NULL) {
		(*env)->DeleteLocalRef(env, activity);
	}
}
#endif

enum FILE_IO_DIRECTION { FILE_IO_NONE, FILE_IO_READ, FILE_IO_WRITE };

static FILE *files[FILE_HANDLE_COUNT];
static struct FILE_MEMORY {
	legacy_u8 *bytes;
	legacy_u32 length;
	legacy_u32 position;
} memory_files[FILE_HANDLE_COUNT];
static legacy_u8 file_directions[FILE_HANDLE_COUNT];
#ifdef __EMSCRIPTEN__
static legacy_u8 file_modified[FILE_HANDLE_COUNT];
static legacy_char file_paths[FILE_HANDLE_COUNT][FILE_PATH_SIZE];

/* Pure MEMFS operations must stay synchronous, including exit handlers where
 * Emscripten has already shut down Asyncify. Browser policy owns the decision. */
EM_JS(legacy_int, persist_file_needed, (const legacy_char *path), {
	try {
		const predicate = Module['persistFileNeeded'];
		return predicate == null || predicate(UTF8ToString(path)) ? 1 : 0;
	} catch (error) {
		console.error('Cannot determine file persistence:', error);
		return -1;
	}
});

/* Await the browser write before reporting a successful DOS close/delete. */
EM_ASYNC_JS(legacy_int, persist_file, (const legacy_char *path, legacy_int removed), {
	try {
		await Module['persistFile'](UTF8ToString(path), removed != 0);
		return 0;
	} catch (error) {
		console.error('Cannot persist game file:', error);
		return -1;
	}
});

static legacy_int commit_file(const legacy_char *path, legacy_int removed)
{
	legacy_int needed = persist_file_needed(path);
	return needed > 0 ? persist_file(path, removed) : needed;
}
#endif
static legacy_s16 file_error;
static legacy_char match_directory[FILE_PATH_SIZE];
static legacy_char **matches;
static size_t match_count;
static size_t match_index;

static legacy_u8 lower_ascii(legacy_u8 value)
{
	return value >= 'A' && value <= 'Z' ? value + ('a' - 'A') : value;
}

static legacy_s32 compare_names(const legacy_char *left, const legacy_char *right)
{
	while (*left != 0 && lower_ascii(*left) == lower_ascii(*right)) {
		left++;
		right++;
	}
	return (legacy_s32)lower_ascii(*left) - (legacy_s32)lower_ascii(*right);
}

/* Resolve each component case-insensitively, retaining an exact match when
 * available. Original resources and saved configurations mix DOS casing. */
static legacy_s32 resolve_path(const legacy_char *source, legacy_char result[FILE_PATH_SIZE])
{
	legacy_char path[FILE_PATH_SIZE];
	size_t length = strlen(source);
	if (length == 0 || length >= sizeof(path)) {
		file_error = 1;
		return 0;
	}
	for (size_t index = 0; index <= length; index++) {
		path[index] = source[index] == '\\' ? '/' : source[index];
	}
	result[0] = 0;
	legacy_char *component = path;
	if (*component == '/') {
		strcpy(result, "/");
		component++;
	}
#if defined(_WIN32) || defined(__DJGPP__)
	if (component[0] != 0 && component[1] == ':') {
		result[0] = component[0];
		result[1] = ':';
		result[2] = 0;
		component += 2;
		if (*component == '/') {
			strcat(result, "/");
			component++;
		}
	}
#endif
	while (*component != 0) {
		legacy_char *separator = strchr(component, '/');
		if (separator != NULL) {
			*separator = 0;
		}
		legacy_char selected[FILE_PATH_SIZE];
		strcpy(selected, component);
		NativeDirectory *directory = native_directory_open(result[0] != 0 ? result : ".");
		if (directory != NULL) {
			const legacy_char *entry;
			legacy_s32 found = 0;
			while ((entry = native_directory_read(directory)) != NULL) {
				if (compare_names(component, entry) == 0 &&
					(!found || strcmp(entry, selected) < 0 || strcmp(entry, component) == 0)) {
					strcpy(selected, entry);
					found = 1;
					if (strcmp(selected, component) == 0) {
						break;
					}
				}
			}
			native_directory_close(directory);
		}
		size_t used = strlen(result);
		legacy_s32 needs_separator =
			used != 0 && result[used - 1] != '/' && result[used - 1] != ':';
		if (used + needs_separator + strlen(selected) >= FILE_PATH_SIZE) {
			file_error = 1;
			return 0;
		}
		if (needs_separator) {
			strcat(result, "/");
		}
		strcat(result, selected);
		if (separator == NULL) {
			break;
		}
		component = separator + 1;
	}
	return 1;
}

/* Archive members are ordinary read-only handles to the resource callers.
 * Each open owns its bytes and position; no files are extracted to disk. */
static struct FILE_MEMORY *get_memory_file(legacy_u16 handle)
{
	return handle >= FILE_FIRST_HANDLE && handle < FILE_HANDLE_COUNT &&
				   memory_files[handle].bytes != NULL
			   ? &memory_files[handle]
			   : NULL;
}

static legacy_u8 *open_archive_member(legacy_char path[FILE_PATH_SIZE], legacy_u32 *length)
{
	legacy_char *separator = strrchr(path, '/');
	const legacy_char extension[] = ".zip";
	if (separator == NULL || (size_t)(separator - path) < sizeof(extension) - 1U) {
		return NULL;
	}
	const legacy_char *suffix = separator - (sizeof(extension) - 1U);
	for (size_t index = 0; index < sizeof(extension) - 1U; index++) {
		if (lower_ascii(suffix[index]) != extension[index]) {
			return NULL;
		}
	}
	*separator = 0;
	FILE *archive = native_file_open(path, DOS_FILE_OPEN_EXISTING);
	*separator = '/';
	if (archive == NULL) {
		return NULL;
	}
	legacy_u8 *bytes = sdl3_car_zip_read(archive, (const legacy_s8 *)(separator + 1), length);
	if (fclose(archive) != 0) {
		free(bytes);
		return NULL;
	}
	return bytes;
}

static FILE *get_file(legacy_u16 handle)
{
	if (handle < FILE_FIRST_HANDLE || handle >= FILE_HANDLE_COUNT || files[handle] == NULL) {
		file_error = 1;
		return NULL;
	}
	return files[handle];
}

/* DOS handles allow reads and writes in any order. C update streams require a
 * positioning operation between them, even when the logical offset is unchanged. */
static FILE *get_file_for_io(legacy_u16 handle, legacy_u8 direction)
{
	FILE *file = get_file(handle);
	if (file == NULL) {
		return NULL;
	}
	if (file_directions[handle] != FILE_IO_NONE && file_directions[handle] != direction &&
		fseek(file, 0, SEEK_CUR) != 0) {
		file_error = 1;
		return NULL;
	}
	file_directions[handle] = direction;
	return file;
}

legacy_u16 dos_file_open(const legacy_s8 *path, legacy_s16 create)
{
	legacy_char resolved[FILE_PATH_SIZE];
	file_error = 0;
	if (!resolve_path((const legacy_char *)path, resolved)) {
		return 0;
	}
	for (legacy_u16 handle = FILE_FIRST_HANDLE; handle < FILE_HANDLE_COUNT; handle++) {
		if (files[handle] == NULL && memory_files[handle].bytes == NULL) {
			files[handle] = native_file_open(resolved, create);
			if (files[handle] != NULL) {
				file_directions[handle] = FILE_IO_NONE;
#ifdef __EMSCRIPTEN__
				file_modified[handle] = create != DOS_FILE_OPEN_EXISTING;
				strcpy(file_paths[handle], resolved);
#endif
				return handle;
			}
			if (create == DOS_FILE_OPEN_EXISTING) {
				memory_files[handle].bytes =
					open_archive_member(resolved, &memory_files[handle].length);
				if (memory_files[handle].bytes != NULL) {
					memory_files[handle].position = 0;
					return handle;
				}
			}
			break;
		}
	}
	file_error = 1;
	return 0;
}

legacy_s16 dos_file_close(legacy_u16 handle)
{
	struct FILE_MEMORY *memory = get_memory_file(handle);
	if (memory != NULL) {
		free(memory->bytes);
		memset(memory, 0, sizeof(*memory));
		return 0;
	}
	FILE *file = get_file(handle);
	if (file == NULL) {
		return -1;
	}
#ifdef __EMSCRIPTEN__
	legacy_u8 modified = file_modified[handle];
	legacy_char resolved[FILE_PATH_SIZE];
	if (modified) {
		strcpy(resolved, file_paths[handle]);
	}
	file_modified[handle] = 0;
	file_paths[handle][0] = 0;
#endif
	files[handle] = NULL;
	if (fclose(file) != 0) {
		file_error = 1;
		return -1;
	}
#ifdef __EMSCRIPTEN__
	if (modified && commit_file(resolved, 0) != 0) {
		file_error = 1;
		return -1;
	}
#endif
	return 0;
}

legacy_u16 dos_file_read(legacy_u16 handle, void *destination, legacy_u16 length)
{
	struct FILE_MEMORY *memory = get_memory_file(handle);
	if (memory != NULL) {
		legacy_u32 remaining =
			memory->position < memory->length ? memory->length - memory->position : 0;
		legacy_u16 count = remaining < length ? (legacy_u16)remaining : length;
		if (count != 0) {
			memcpy(destination, memory->bytes + memory->position, count);
			memory->position += count;
		}
		return count;
	}
	FILE *file = get_file_for_io(handle, FILE_IO_READ);
	if (file == NULL) {
		return 0;
	}
	size_t count = fread(destination, 1, length, file);
	if (ferror(file)) {
		file_error = 1;
	}
	return (legacy_u16)count;
}

legacy_u16 dos_file_write(legacy_u16 handle, const void *source, legacy_u16 length)
{
	if (get_memory_file(handle) != NULL) {
		file_error = 1;
		return 0;
	}
	FILE *file = get_file_for_io(handle, FILE_IO_WRITE);
	if (file == NULL) {
		return 0;
	}
	size_t count = fwrite(source, 1, length, file);
#ifdef __EMSCRIPTEN__
	if (count != 0) {
		file_modified[handle] = 1;
	}
#endif
	if (count != length) {
		file_error = 1;
	}
	return (legacy_u16)count;
}

legacy_s16 dos_file_seek(legacy_u16 handle, legacy_s32 offset, legacy_s16 origin)
{
	struct FILE_MEMORY *memory = get_memory_file(handle);
	if (memory != NULL) {
		if (origin < DOS_FILE_SEEK_BEGIN || origin > DOS_FILE_SEEK_END) {
			file_error = 1;
			return -1;
		}
		legacy_s64 position = offset;
		if (origin == DOS_FILE_SEEK_CURRENT) {
			position += memory->position;
		} else if (origin == DOS_FILE_SEEK_END) {
			position += memory->length;
		}
		if (position < 0 || position > (legacy_s64)LEGACY_S32_MAX) {
			file_error = 1;
			return -1;
		}
		memory->position = (legacy_u32)position;
		return 0;
	}
	FILE *file = get_file(handle);
	legacy_s32 origins[] = {SEEK_SET, SEEK_CUR, SEEK_END};
	if (file == NULL || origin < 0 || origin > DOS_FILE_SEEK_END ||
		fseek(file, offset, origins[origin]) != 0) {
		file_error = 1;
		return -1;
	}
	file_directions[handle] = FILE_IO_NONE;
	return 0;
}

legacy_s32 dos_file_tell(legacy_u16 handle)
{
	struct FILE_MEMORY *memory = get_memory_file(handle);
	if (memory != NULL) {
		return (legacy_s32)memory->position;
	}
	FILE *file = get_file(handle);
	/* Preserve the full ftell result until its legacy-range check. */
	legacy_s64 position = file != NULL ? ftell(file) : -1;
	if (position < 0 || position > (legacy_s64)LEGACY_S32_MAX) {
		file_error = 1;
		return -1;
	}
	return (legacy_s32)position;
}

legacy_s16 dos_file_error(void)
{
	legacy_s16 result = file_error;
	file_error = 0;
	return result;
}

legacy_s16 dos_file_remove(const legacy_s8 *path)
{
	legacy_char resolved[FILE_PATH_SIZE];
	if (!resolve_path((const legacy_char *)path, resolved)) {
		return -1;
	}
#ifdef __EMSCRIPTEN__
	/* Retain the virtual file when its persistent deletion fails. Check the
	 * virtual path first so a missing file cannot delete an external copy. */
	struct stat info;
	if (stat(resolved, &info) != 0 || commit_file(resolved, 1) != 0) {
		file_error = 1;
		return -1;
	}
#endif
	if (native_file_remove(resolved) != 0) {
		file_error = 1;
		return -1;
	}
	return 0;
}

legacy_s16 sdl3_file_exists(const legacy_s8 *path)
{
	legacy_char resolved[FILE_PATH_SIZE];
	if (!resolve_path((const legacy_char *)path, resolved)) {
		return -1;
	}
#ifdef _WIN32
	WCHAR wide[FILE_PATH_SIZE];
	if (!native_wide_path(resolved, wide)) {
		return -1;
	}
	if (GetFileAttributesW(wide) != INVALID_FILE_ATTRIBUTES) {
		return 1;
	}
	DWORD error = GetLastError();
	return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? 0 : -1;
#else
	struct stat info;
	if (lstat(resolved, &info) == 0) {
		return 1;
	}
	return errno == ENOENT ? 0 : -1;
#endif
}

#ifdef __EMSCRIPTEN__
/* A browser commit can suspend and fail after MEMFS rename has succeeded.
 * Keep the former entry in a scratch sibling until persistence completes. */
static legacy_s16 browser_file_replace(const legacy_char *source, const legacy_char *target)
{
	if (strcmp(source, target) == 0) {
		struct stat same;
		return lstat(source, &same) == 0 && !S_ISDIR(same.st_mode) ? commit_file(target, 0) : -1;
	}
	legacy_char backup[FILE_PATH_SIZE] = {0};
	struct stat info;
	if (lstat(target, &info) == 0) {
		if (S_ISDIR(info.st_mode)) {
			return -1;
		}
		const legacy_char *slash = strrchr(target, '/');
		size_t prefix = slash != NULL ? (size_t)(slash - target) + 1U : 0U;
		if (prefix + 13U > sizeof(backup)) {
			return -1;
		}
		memcpy(backup, target, prefix);
		static unsigned serial;
		int available = 0;
		for (unsigned attempt = 0; attempt < 65536U; attempt++) {
			snprintf(backup + prefix, sizeof(backup) - prefix, "_B%06X.tmp", ++serial & 0xffffffU);
			legacy_s16 exists = sdl3_file_exists((const legacy_s8 *)backup);
			if (exists < 0) {
				return -1;
			}
			if (!exists) {
				available = 1;
				break;
			}
		}
		if (!available || rename(target, backup) != 0) {
			return -1;
		}
	} else if (errno != ENOENT) {
		return -1;
	}
	if (rename(source, target) != 0) {
		if (backup[0]) {
			(void)rename(backup, target);
		}
		return -1;
	}
	if (commit_file(target, 0) != 0) {
		/* Restore both the old destination and the caller's completed temporary
		 * file so a failed save can be retried or exported without data loss. */
		(void)rename(target, source);
		if (backup[0]) {
			(void)rename(backup, target);
		}
		return -1;
	}
	if (backup[0]) {
		(void)native_file_remove(backup);
	}
	return 0;
}
#endif

legacy_s16 sdl3_file_replace(const legacy_s8 *temporary, const legacy_s8 *destination)
{
	legacy_char source[FILE_PATH_SIZE], target[FILE_PATH_SIZE];
	if (!resolve_path((const legacy_char *)temporary, source) ||
		!resolve_path((const legacy_char *)destination, target)) {
		return -1;
	}
#ifdef __EMSCRIPTEN__
	if (browser_file_replace(source, target) != 0) {
#elif defined(_WIN32)
	WCHAR wide_source[FILE_PATH_SIZE], wide_target[FILE_PATH_SIZE];
	if (!native_wide_path(source, wide_source) || !native_wide_path(target, wide_target) ||
		!MoveFileExW(wide_source, wide_target, MOVEFILE_REPLACE_EXISTING)) {
#else
	if (rename(source, target) != 0) {
#endif
		file_error = 1;
		return -1;
	}
#ifdef __ANDROID__
	android_saved_file_written((const legacy_s8 *)target);
#endif
	return 0;
}

static legacy_s32 wildcard_matches(const legacy_char *pattern, const legacy_char *name)
{
	const legacy_char *star = NULL;
	const legacy_char *retry = NULL;
	if (strcmp(pattern, "*.*") == 0) {
		pattern = "*";
	}
	while (*name != 0) {
		if (*pattern == '?' || (*pattern != 0 && lower_ascii(*pattern) == lower_ascii(*name))) {
			pattern++;
			name++;
		} else if (*pattern == '*') {
			star = ++pattern;
			retry = name;
		} else if (star != NULL) {
			pattern = star;
			name = ++retry;
		} else {
			return 0;
		}
	}
	while (*pattern == '*') {
		pattern++;
	}
	return *pattern == 0;
}

/* Match the comparator result type required by qsort. */
static legacy_int sort_names(const void *left, const void *right)
{
	const legacy_char *a = *(const legacy_char *const *)left;
	const legacy_char *b = *(const legacy_char *const *)right;
	legacy_s32 result = compare_names(a, b);
	return result != 0 ? result : strcmp(a, b);
}

static legacy_u16 file_find_name_supported(const legacy_char *name)
{
	return extended_file_name_supported(name, FILE_NAME_SIZE);
}

/* Use the enumerated path instead of rescanning a large car directory for
 * every ZIP. Case-only duplicates still need the normal exact-name rules. */
legacy_s16 sdl3_file_match_has_member(const legacy_s8 *member)
{
	if (match_index == 0 || match_directory[0] == 0) {
		return -1;
	}
	size_t index = match_index - 1U;
	const legacy_char *name = matches[index];
	if ((index > 0 && compare_names(matches[index - 1U], name) == 0) ||
		(match_index < match_count && compare_names(matches[match_index], name) == 0)) {
		return -1;
	}

	legacy_char path[FILE_PATH_SIZE];
	legacy_int size = snprintf(path, sizeof(path), "%s/%s/%s", match_directory, name,
							   (const legacy_char *)member);
	if (size < 0 || (size_t)size >= sizeof(path)) {
		return 0;
	}
	legacy_u32 length;
	legacy_u8 *bytes = open_archive_member(path, &length);
	if (bytes == NULL) {
		return 0;
	}
	free(bytes);
	return 1;
}

const legacy_s8 *dos_file_find_next(void)
{
	return match_index < match_count ? (const legacy_s8 *)matches[match_index++] : NULL;
}

const legacy_s8 *dos_file_find_first(const legacy_s8 *query)
{
	for (size_t index = 0; index < match_count; index++) {
		free(matches[index]);
	}
	free(matches);
	matches = NULL;
	match_count = match_index = 0;
	legacy_char resolved[FILE_PATH_SIZE];
	if (!resolve_path((const legacy_char *)query, resolved)) {
		return NULL;
	}
	legacy_char *pattern = strrchr(resolved, '/');
	const legacy_char *directory_name = ".";
	if (pattern != NULL) {
		*pattern++ = 0;
		directory_name = resolved[0] != 0 ? resolved : "/";
	} else {
		pattern = resolved;
	}
	NativeDirectory *directory = native_directory_open(directory_name);
	if (directory == NULL) {
		return NULL;
	}
	strcpy(match_directory, directory_name);
	const legacy_char *entry;
	while ((entry = native_directory_read(directory)) != NULL) {
		if (entry[0] == '.' || !file_find_name_supported(entry) ||
			!wildcard_matches(pattern, entry)) {
			continue;
		}
		legacy_char full_path[FILE_PATH_SIZE];
		if (snprintf(full_path, sizeof(full_path), "%s/%s", directory_name, entry) >=
				(legacy_s32)sizeof(full_path) ||
			!native_regular_file(full_path)) {
			/* A skipped entry could shadow a case variant in normal path resolution. */
			match_directory[0] = 0;
			continue;
		}
		legacy_char **grown = realloc(matches, (match_count + 1) * sizeof(*matches));
		if (grown == NULL) {
			file_error = 1;
			break;
		}
		matches = grown;
		matches[match_count] = calloc(FILE_NAME_SIZE, 1);
		if (matches[match_count] == NULL) {
			file_error = 1;
			break;
		}
		strcpy(matches[match_count++], entry);
	}
	native_directory_close(directory);
	if (match_count > 1) {
		qsort(matches, match_count, sizeof(*matches), sort_names);
	}
	return dos_file_find_next();
}
