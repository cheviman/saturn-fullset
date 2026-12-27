/**
 *    Name:         files.c
 *    Description:  The disc maker's paths, files and folders (#1099), on Windows, Linux and macOS.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    From OutRunners Saturn's maker (ports/saturn/maker/make_disc.c), whose author gives it here under this
 *    repository's MIT licence.
 */

#include "maker.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#define IS_SEPARATOR(letter) ((letter) == '/' || (letter) == '\\')
#else
#include <dirent.h>
#include <sys/statvfs.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#define IS_SEPARATOR(letter) ((letter) == '/')
#endif

/* ---- paths ---- */

int maker_file_exists(const char *path)
{
	FILE *probe = fopen(path, "rb");

	if (probe)
		fclose(probe);
	return probe != NULL;
}

int maker_folder_exists(const char *path)
{
	char folder[DISC_MAKER_PATH_SIZE];
	struct stat status;
	size_t length;

	snprintf(folder, sizeof(folder), "%s", path[0] ? path : ".");
	length = strlen(folder);
	/* (without its last separator, which Windows' stat does not take but for a drive's root) */
	if (length > 1 && (folder[length - 1] == '/' || folder[length - 1] == '\\') && folder[length - 2] != ':')
		folder[length - 1] = '\0';
	return stat(folder, &status) == 0 && (status.st_mode & S_IFMT) == S_IFDIR;
}

/* The folder of a path, with its separator: "" for a bare name */
static void folder_of(const char *path, char *folder, size_t size)
{
	const char *slash = strrchr(path, '/'), *backslash = strrchr(path, '\\');
	const char *end = backslash > slash ? backslash : slash;
	const size_t length = end ? (size_t)(end - path) + 1 : 0;

	snprintf(folder, size, "%.*s", (int)(length < size ? length : size - 1), path);
}

#ifdef _WIN32
/* A path in the system's code page, or false where one of its letters is not in it (never a letter like it in its
   place, which would name another file) */
static int in_code_page(const WCHAR *wide, char *path, size_t size)
{
	BOOL lossy = FALSE;

	/* (UTF-8, the code page of a Windows set so, has every letter, and takes neither the flag nor the question) */
	if (GetACP() == CP_UTF8)
		return WideCharToMultiByte(CP_ACP, 0, wide, -1, path, (int)size, NULL, NULL) > 0;
	return WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wide, -1, path, (int)size, NULL, &lossy) > 0 && !lossy;
}

/* The same by the path's short name (a drive may keep none) where its own is not in the code page */
static int narrow_path(const WCHAR *wide, char *path, size_t size)
{
	WCHAR shorter[DISC_MAKER_PATH_SIZE];
	DWORD length;

	if (in_code_page(wide, path, size))
		return 1;
	length = GetShortPathNameW(wide, shorter, DISC_MAKER_PATH_SIZE);
	return length > 0 && length < DISC_MAKER_PATH_SIZE && in_code_page(shorter, path, size);
}
#endif

int maker_native_path(const char *utf8, char *path, size_t size)
{
#ifdef _WIN32
	WCHAR wide[DISC_MAKER_PATH_SIZE];

	return MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wide, DISC_MAKER_PATH_SIZE) > 0 && narrow_path(wide, path, size);
#else
	const int written = snprintf(path, size, "%s", utf8);

	return written >= 0 && (size_t)written < size;
#endif
}

/* 'folder' and 'name' as one path: a separator between them where the folder has none at its end. False when the
   path is longer than 'path' holds (cut there) */
int maker_join(const char *folder, const char *name, char *path, size_t size)
{
	const size_t length = strlen(folder);
	const int ends = length == 0 || folder[length - 1] == '/' || folder[length - 1] == '\\';
	const int written = snprintf(path, size, "%s%s%s", folder, ends ? "" : "/", name);

	return written >= 0 && (size_t)written < size;
}

unsigned long long maker_file_size(const char *path)
{
#ifdef _WIN32
	struct _stati64 status;

	return _stati64(path, &status) == 0 ? (unsigned long long)status.st_size : 0;
#else
	struct stat status;

	return stat(path, &status) == 0 ? (unsigned long long)status.st_size : 0;
#endif
}

long long maker_file_time(const char *path)
{
#ifdef _WIN32
	struct _stati64 status;

	return _stati64(path, &status) == 0 ? (long long)status.st_mtime : 0;
#else
	struct stat status;

	return stat(path, &status) == 0 ? (long long)status.st_mtime : 0;
#endif
}

/* A path as fopen takes it, in UTF-8 as satdisc_iso.c takes them: on Windows from the system's code page */
int maker_utf8_path(const char *path, char *utf8, size_t size)
{
#ifdef _WIN32
	static WCHAR wide[MAKER_WORK_PATH_SIZE];

	return MultiByteToWideChar(CP_ACP, 0, path, -1, wide, MAKER_WORK_PATH_SIZE) > 0
		&& WideCharToMultiByte(CP_UTF8, 0, wide, -1, utf8, (int)size, NULL, NULL) > 0;
#else
	return snprintf(utf8, size, "%s", path) < (int)size;
#endif
}

/* ---- files and folders ---- */

int maker_copy_file(const char *from, const char *to)
{
	static char block[1 << 16];
	FILE *input = fopen(from, "rb"), *output;
	size_t got;
	int copied = 1;

	if (!input)
		return 0;
	if (!(output = fopen(to, "wb")))
	{
		fclose(input);
		return 0;
	}
	while ((got = fread(block, 1, sizeof(block), input)) > 0)
		if (fwrite(block, 1, got, output) != got)
		{
			copied = 0;
			break;
		}
	copied = copied && !ferror(input);
	fclose(input);
	return fclose(output) == 0 && copied;
}

int maker_write_bytes(const char *path, const void *bytes, size_t size)
{
	FILE *output = fopen(path, "wb");
	int written;

	if (!output)
		return 0;
	written = fwrite(bytes, 1, size, output) == size;
	return fclose(output) == 0 && written;
}

int maker_make_folder(const char *path)
{
#ifdef _WIN32
	return _mkdir(path) == 0;
#else
	return mkdir(path, 0777) == 0;
#endif
}

/* The folder 'path' there, made with those it is in where they are not: false when it cannot be */
int maker_make_folders(const char *path)
{
	char partial[DISC_MAKER_PATH_SIZE];
	const size_t length = strlen(path);

	if (maker_folder_exists(path))
		return 1;
	if (length >= sizeof(partial))
		return 0;
	for (size_t at = 1; at <= length; at++)
		if (at == length || IS_SEPARATOR(path[at]))
		{
			memcpy(partial, path, at);
			partial[at] = '\0';
			maker_make_folder(partial);
		}
	return maker_folder_exists(path);
}

/* True when a file can be written at 'path', where there may be one already: false for one another program has open, or
   one that is read-only */
int maker_replaceable(const char *path)
{
	struct stat status;
	FILE *probe = fopen(path, "r+b");

	if (probe)
	{
		fclose(probe);
		return 1;
	}
	return stat(path, &status) != 0;
}

/* (in one step on every system: a maker stopped here leaves the disc of before or the new one, never none) */
int maker_replace(const char *from, const char *to)
{
#ifdef _WIN32
	return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) != 0;
#else
	return rename(from, to) == 0;
#endif
}

/* The bytes free in 'folder' for who runs the tool: false when the system does not say */
int maker_room(const char *folder, unsigned long long *room)
{
#ifdef _WIN32
	ULARGE_INTEGER bytes;

	if (!GetDiskFreeSpaceExA(folder[0] ? folder : ".", &bytes, NULL, NULL))
		return 0;
	*room = bytes.QuadPart;
#else
	struct statvfs status;

	if (statvfs(folder[0] ? folder : ".", &status) != 0)
		return 0;
	*room = (unsigned long long)status.f_bavail * status.f_frsize;
#endif
	return 1;
}

/* Each entry of 'folder' (not . and ..) to 'take', with whether it is a folder: false when the folder cannot be
   read or 'take' says to stop */
typedef int (*folder_entry)(void *context, const char *folder, const char *name, int is_folder);

static int each_entry(const char *folder, folder_entry take, void *context)
{
	int going = 1;
#ifdef _WIN32
	char pattern[MAKER_WORK_PATH_SIZE];
	WIN32_FIND_DATAA found;
	HANDLE search;

	if (!maker_join(folder, "*", pattern, sizeof(pattern)))
		return 0;
	if ((search = FindFirstFileA(pattern, &found)) == INVALID_HANDLE_VALUE)
		return GetLastError() == ERROR_FILE_NOT_FOUND;
	do
	{
		if (strcmp(found.cFileName, ".") != 0 && strcmp(found.cFileName, "..") != 0)
			going = take(context, folder, found.cFileName, (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
	} while (going && FindNextFileA(search, &found));
	FindClose(search);
#else
	DIR *listing = opendir(folder);
	struct dirent *entry;

	if (!listing)
		return 0;
	while (going && (entry = readdir(listing)) != NULL)
	{
		char path[MAKER_WORK_PATH_SIZE];
		struct stat status;

		if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
			continue;
		if (!maker_join(folder, entry->d_name, path, sizeof(path)))
		{
			going = 0;    /* (a name too long for the work's paths: what was to be done with it fails) */
			continue;
		}
		if (lstat(path, &status) != 0)
			continue;
		going = take(context, folder, entry->d_name, S_ISDIR(status.st_mode));
	}
	closedir(listing);
#endif
	return going;
}

static int remove_entry(void *context, const char *folder, const char *name, int is_folder)
{
	char path[MAKER_WORK_PATH_SIZE];

	(void)context;
	if (!maker_join(folder, name, path, sizeof(path)))
		return 0;
	return is_folder ? maker_remove_tree(path) : remove(path) == 0;
}

/* True when 'path' is a link (a symbolic link; on Windows a junction too, any reparse point): one is removed as
   itself and never gone into, so that a link in the work's place takes nothing of what it points at with it */
static int is_link(const char *path)
{
#ifdef _WIN32
	const DWORD attributes = GetFileAttributesA(path);

	return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
	struct stat status;

	return lstat(path, &status) == 0 && S_ISLNK(status.st_mode);
#endif
}

static int remove_link(const char *path)
{
#ifdef _WIN32
	return (GetFileAttributesA(path) & FILE_ATTRIBUTE_DIRECTORY) ? RemoveDirectoryA(path) != 0 : DeleteFileA(path) != 0;
#else
	return unlink(path) == 0;
#endif
}

/* The folder 'path' and everything in it, gone: true when it is not there. A link is removed, not what it points at */
int maker_remove_tree(const char *path)
{
	if (is_link(path))
		return remove_link(path);
	if (!maker_folder_exists(path))
		return 1;
	each_entry(path, remove_entry, NULL);
#ifdef _WIN32
	_rmdir(path);
#else
	rmdir(path);
#endif
	return !maker_folder_exists(path);
}

typedef struct
{
	const char *to;
	char failed[MAKER_WORK_PATH_SIZE];
} tree_copy;

static int copy_entry(void *context, const char *folder, const char *name, int is_folder)
{
	tree_copy *copy = context;
	char from[MAKER_WORK_PATH_SIZE], to[MAKER_WORK_PATH_SIZE];

	if (!maker_join(folder, name, from, sizeof(from)) || !maker_join(copy->to, name, to, sizeof(to)))
	{
		snprintf(copy->failed, sizeof(copy->failed), "%.*s (a name too long)", (int)sizeof(copy->failed) - 20, folder);
		return 0;
	}
	if (is_folder)
		return maker_copy_tree(from, to, copy->failed, sizeof(copy->failed));
	if (!maker_copy_file(from, to))
	{
		snprintf(copy->failed, sizeof(copy->failed), "%s", to);
		return 0;
	}
	return 1;
}

/* The folder 'from' into the folder 'to' (made), with what is in it. What failed in 'failed' */
int maker_copy_tree(const char *from, const char *to, char *failed, size_t size)
{
	tree_copy copy;

	copy.to = to;
	copy.failed[0] = '\0';
	maker_make_folder(to);
	if (!maker_folder_exists(to))
	{
		snprintf(failed, size, "%s", to);
		return 0;
	}
	if (!each_entry(from, copy_entry, &copy))
	{
		snprintf(failed, size, "%s", copy.failed[0] ? copy.failed : from);
		return 0;
	}
	return 1;
}

/* ---- the maker's own program ---- */

/* The tool's own executable, which make_disc starts again for each run: false when the system does not tell */
int maker_self(char *path, size_t size)
{
#ifdef _WIN32
	WCHAR wide[DISC_MAKER_PATH_SIZE];
	const DWORD length = GetModuleFileNameW(NULL, wide, DISC_MAKER_PATH_SIZE);

	return length > 0 && length < DISC_MAKER_PATH_SIZE && narrow_path(wide, path, size);
#elif defined(__APPLE__)
	char given[DISC_MAKER_PATH_SIZE];
	uint32_t length = sizeof(given);

	if (_NSGetExecutablePath(given, &length) != 0)
		return 0;
	if (!realpath(given, path))
		snprintf(path, size, "%s", given);
	return 1;
#else
	const ssize_t length = readlink("/proc/self/exe", path, size - 1);

	if (length <= 0 || (size_t)length >= size - 1)
		return 0;
	path[length] = '\0';
	return 1;
#endif
}

void maker_own_folder(char *folder, size_t size)
{
	char self[DISC_MAKER_PATH_SIZE];

	folder[0] = '\0';
	if (maker_self(self, sizeof(self)))
		folder_of(self, folder, size);
}

