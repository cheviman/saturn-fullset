/**
 *    Name:         make_disc.c
 *    Description:  The disc maker's work (#1099): a game's disc (<disc>.cue and <disc>.iso, and its audio tracks) from
 *                  its kit and what the player brings, for the window and the console alike.
 *    Version:      0.4.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.4.0: packed files and audio tracks of the player's, #1101); 28-12-2026 (0.3.0: disc_maker_run, #1102; 0.2.0: the audio tracks beside the cue, #1116)
 *    Author:       Sebastian Toyos
 *
 *    From OutRunners Saturn's maker (ports/saturn/maker/make_disc.c), whose author gives it here under this
 *    repository's MIT licence.
 *
 *    The disc is the one saturn_add_disc makes, of:
 *    - the game's programs: the build's kit (PLAYER_FILES, #918), the folder beside this program, with nothing of the
 *      player's in it;
 *    - the disc's files that come from the player's, one for each line of the game's list (disc_maker.cmake), each
 *      written by the game's own function in a process of its own, as the build writes them; a packed one is then packed
 *      as the build packs it (pack_file.h), and an audio track goes with the kit's (#1101);
 *    - the image of that folder and its cue, by Janus's own builder (satdisc_iso.c).
 *    It works in the folder <disc>.making beside the disc's, which goes at the end, and the disc's folder gets its files
 *    once they are whole: what can be known before the work is looked at first, and a run that fails or is cut leaves the
 *    disc that was there. Nothing it reads or writes leaves the player's computer.
 */

#include "maker.h"
#include "pack_file.h"
#include "satdisc_iso.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WORK_SUFFIX ".making"     /* the folder it works in, beside the disc's */
#define DISC_TREE "disc"          /* in it: the disc's folder, what the image holds */
#define INPUTS_TREE "in"          /* what is taken out of a .zip */
#define WRITTEN_TREE "out"        /* the files while they are written: a run may leave others beside its own */
#define PROJECT_TREE "list"       /* the project's files the list's options name */
#define BEFORE_TREE "before"      /* the old disc's audio tracks while the new ones take their place */
#define RUNS_TREE "runs"          /* what the runs prepare asks for print */
#define AUDIO_TREE "audio"        /* the audio tracks' sources, the kit's and the player's */
#define KIT_TREE "cd"             /* the kit's disc folder (satdisc_iso.h, "A disc's kit") */
#define KIT_AUDIO_TREE "audio"    /* and its audio's */
#define MEGABYTE (1024ull * 1024ull)
/* A write that fails with less than this part of the room asked for left, failed for the room. */
#define ROOM_LEFT_PART 4

#define ADVICE_PROGRAMS "Unzip the whole package: the folder %s goes beside this program"
#define ADVICE_FOLDER "Choose another output folder, one you can write in"
#define ADVICE_ROOM "Make room there, or choose another output folder"
#define ADVICE_IN_USE "Close the program that has it open (an emulator?), and make it again"
#define ADVICE_NAME "Move this program's folder to one with plain letters in its name"

typedef struct making
{
	const maker_inputs_t *inputs;
	FILE *log;
	maker_step_t step;
	void *context;
	maker_outcome_t *outcome;
	const char *self;                             /* this program, which the runs start again */
	char work[MAKER_WORK_PATH_SIZE], tree[MAKER_WORK_PATH_SIZE], audio[MAKER_WORK_PATH_SIZE];
	char ready[DISC_MAKER_INPUTS_MAX][MAKER_WORK_PATH_SIZE];
	const char *paths[DISC_MAKER_INPUTS_MAX];     /* NULL for an optional one that isn't there */
	/* the runs, one for each of the list's files that are made */
	maker_run_t *runs;
	int *file_of;                                 /* each run's place in the list */
	char *ended;
	int run_count, done;
} making_t;

/* ---- what is told ---- */

static void tell(const making_t *making, const char *step, int done, int total)
{
	if (making->step)
		making->step(making->context, step, done, total);
}

/* What failed, on what and what the player can do about it (NULL for nothing): false, for the caller to return */
static int failed(maker_outcome_t *outcome, const char *what, const char *detail, const char *advice)
{
	snprintf(outcome->what, sizeof(outcome->what), "%s", what);
	snprintf(outcome->detail, sizeof(outcome->detail), "%.*s", (int)sizeof(outcome->detail) - 1, detail ? detail : "");
	snprintf(outcome->advice, sizeof(outcome->advice), "%s", advice ? advice : "");
	return 0;
}

static int no_room(maker_outcome_t *outcome, unsigned long long room)
{
	char detail[96];

	snprintf(detail, sizeof(detail), "making it takes %u MB, and %llu MB are free", disc_maker_game.room_mb, room / MEGABYTE);
	return failed(outcome, "The output folder's drive has no room for the disc", detail, ADVICE_ROOM);
}

/* A write in the output folder that failed: for the room, or else as 'what' and the rest say */
static int write_failed(const making_t *making, const char *what, const char *detail, const char *advice)
{
	unsigned long long room;

	if (maker_room(making->inputs->out, &room) && room < disc_maker_game.room_mb * MEGABYTE / ROOM_LEFT_PART)
		return no_room(making->outcome, room);
	return failed(making->outcome, what, detail, advice);
}

void maker_next(char *text, size_t size)
{
	if (disc_maker_game.next)
		snprintf(text, size, "%s", disc_maker_game.next);
	else
		snprintf(text, size, "Copy the folder %s to your drive emulator's card (SAROO: in its ISO folder)", disc_maker_game.disc);
}

/* ---- the list's options ---- */

static char *copy_text(const char *text)
{
	const size_t size = strlen(text) + 1;
	char *copy = malloc(size);

	if (copy)
		memcpy(copy, text, size);
	return copy;
}

/* The path that {<name>} stands for: false when no input has that name. An optional input that isn't there is NULL */
static int stands_for(const making_t *making, const char *name, size_t length, const char **path)
{
	if (length == 4 && strncmp(name, "work", length) == 0)
	{
		*path = making->work;
		return 1;
	}
	for (int input = 0; input < disc_maker_game.input_count; input++)
		if (strlen(disc_maker_game.inputs[input].id) == length && strncmp(disc_maker_game.inputs[input].id, name, length) == 0)
		{
			*path = making->paths[input];
			return 1;
		}
	return 0;
}

/* An option with its {} put in place (the caller frees it): NULL when it names nothing the game has, or there is no
   memory. 'wanting' is set when it names an optional input that isn't there */
static char *option_text(const making_t *making, const char *text, int *wanting)
{
	char out[MAKER_WORK_PATH_SIZE * 2];
	size_t at = 0;

	while (*text && at < sizeof(out) - 1)
	{
		const char *const end = *text == '{' ? strchr(text, '}') : NULL;
		const char *path;

		if (!end)
		{
			out[at++] = *text++;
			continue;
		}
		if (!stands_for(making, text + 1, (size_t)(end - text - 1), &path))
			return NULL;
		if (!path)
		{
			*wanting = 1;
			path = "";
		}
		if (strlen(path) >= sizeof(out) - at)
			return NULL;
		memcpy(out + at, path, strlen(path));
		at += strlen(path);
		text = end + 1;
	}
	out[at] = '\0';
	return *text ? NULL : copy_text(out);
}

/* Whether a line of the list is left out: it names an optional input the player didn't bring */
static int left_out(const making_t *making, const maker_list_file_t *file)
{
	int wanting = 0;

	for (int option = 0; option < file->option_count; option++)
		free(option_text(making, file->options[option].text, &wanting));
	return wanting;
}

static void free_run(maker_run_t *run)
{
	for (int argument = 0; run->arguments && run->arguments[argument]; argument++)
		free(run->arguments[argument]);
	free((void *)run->arguments);
	free((void *)run->log);
}

static void free_runs(making_t *making)
{
	for (int run = 0; making->runs && run < making->run_count; run++)
		free_run(&making->runs[run]);
	free(making->runs);
	free(making->file_of);
	free(making->ended);
	making->runs = NULL;
	making->file_of = NULL;
	making->ended = NULL;
}

/* A run's command: this program, --write, the line's first_options and options, and 'path' after them unless it is
   NULL. False when an option can't be used or there is no memory */
static int run_arguments(const making_t *making, maker_run_t *run, const maker_list_file_t *file, const char *path)
{
	const int copies = file->option_count > 0 && strcmp(file->options[0].text, MAKER_COPY) == 0;
	const char *const *const first = copies ? NULL : disc_maker_game.first_options;
	char name[MAKER_WORK_PATH_SIZE];
	char **arguments;
	int first_count = 0, count = 0, wanting = 0, good = 1;

	while (first && first[first_count])
		first_count++;
	if (!(arguments = calloc((size_t)(first_count + file->option_count) + 4, sizeof(*arguments))))
		return 0;
	run->arguments = arguments;
	good = (arguments[count++] = copy_text(making->self)) != NULL
		&& (arguments[count++] = copy_text(MAKER_WRITE_OPTION)) != NULL;
	for (int option = 0; option < first_count && good; option++)
		good = (arguments[count++] = option_text(making, first[option], &wanting)) != NULL;
	for (int option = 0; option < file->option_count && good; option++)
	{
		const maker_option_t *const given = &file->options[option];

		if (given->file >= 0)
		{
			good = snprintf(name, sizeof(name), "%s/%s/%d", making->work, PROJECT_TREE, given->file) < (int)sizeof(name)
				&& (arguments[count++] = copy_text(name)) != NULL;
		}
		else
			good = (arguments[count++] = option_text(making, given->text, &wanting)) != NULL;
	}
	if (good && path)
		good = (arguments[count] = copy_text(path)) != NULL;
	return good;
}

/* One of the list's runs, which writes its file. False with the reason in 'outcome' */
static int make_run(making_t *making, maker_run_t *run, const maker_list_file_t *file)
{
	char path[MAKER_WORK_PATH_SIZE], name[MAKER_WORK_PATH_SIZE];

	if (!maker_join(making->work, WRITTEN_TREE, name, sizeof(name)) || !maker_join(name, file->name, path, sizeof(path))
		|| snprintf(name, sizeof(name), "%s.log", path) >= (int)sizeof(name))
		return failed(making->outcome, "The output folder's path is too long", making->inputs->out, ADVICE_FOLDER);
	if (!run_arguments(making, run, file, path))
		return failed(making->outcome, "This program's list of files can't be used", file->name, NULL);
	return (run->log = copy_text(name)) != NULL || failed(making->outcome, "There is no memory left", NULL, NULL);
}

/* ---- the runs ---- */

/* The run's output: to the console's log, and its last line, what it says when it fails */
static void run_output(const char *path, FILE *log, char *last, size_t size)
{
	char line[512];
	FILE *input = fopen(path, "r");

	last[0] = '\0';
	if (!input)
		return;
	while (fgets(line, sizeof(line), input))
	{
		line[strcspn(line, "\r\n")] = '\0';
		if (!line[0])
			continue;
		if (log)
			fprintf(log, "          %s\n", line);
		snprintf(last, size, "%s", line);
	}
	fclose(input);
}

/* What a run that failed is told by: its last line, or how it ended when it printed none */
static void run_words(const maker_run_t *run, char *last, size_t size)
{
	if (run->code == -1)
		snprintf(last, size, "this program can't start its run, or it was stopped");
	else if (!last[0])
		snprintf(last, size, "its run ended with the code %#x", (unsigned)run->code);
}

/* What the window says while they are written: the file that has been at it the longest */
static void tell_writing(const making_t *making)
{
	char step[96];
	int run = 0;

	while (run < making->run_count && making->ended[run])
		run++;
	if (run == making->run_count)
		return;
	snprintf(step, sizeof(step), "writing %s", maker_list_files[making->file_of[run]].name);
	tell(making, step, making->done, making->run_count);
}

/* The file a run wrote, packed as saturn_add_disc packs a COMPRESSED one (#1101), in the disc's folder. NULL, or what is
   wrong with it */
static const char *pack_into(const char *written, const char *in_tree)
{
	const unsigned long long size = maker_file_size(written);
	uint8_t *data, *packed;
	size_t packed_size;
	const char *wrong;
	FILE *file;

	if (size == 0)
		return "it is empty";
	if (size > SATPACK_INPUT_MAX)
		return "it is too large to be packed";
	if (!(data = malloc((size_t)size)))
		return "there is no memory left";
	if (!(file = fopen(written, "rb")) || fread(data, 1, (size_t)size, file) != size)
	{
		if (file)
			fclose(file);
		free(data);
		return "it can't be read back";
	}
	fclose(file);
	wrong = satpack_file(data, (size_t)size, &packed, &packed_size);
	free(data);
	if (!wrong && !maker_write_bytes(in_tree, packed, packed_size))
		wrong = "the output folder can't be written";
	free(packed);
	return wrong;
}

/* What becomes of the file a run wrote: into the disc's folder, packed or as it is, or for a track, beside the kit's
   audio under the name the kit gives it. False with what failed */
static int place(making_t *making, const maker_list_file_t *file, const char *written)
{
	char to[MAKER_WORK_PATH_SIZE], name[MAKER_WORK_PATH_SIZE];
	const char *wrong;

	if (file->kind == MAKER_TRACK_FILE)
	{
		if (!maker_kit_track(making->inputs->programs, file->name, name, sizeof(name))
			|| !maker_join(making->audio, name, to, sizeof(to)))
			return failed(making->outcome, "The game's programs have no place for a track", file->name, NULL);
	}
	else if (!maker_join(making->tree, file->name, to, sizeof(to)))
		return failed(making->outcome, "The output folder's path is too long", making->inputs->out, ADVICE_FOLDER);
	if (file->kind == MAKER_PACKED_FILE)
	{
		if ((wrong = pack_into(written, to)) != NULL)
		{
			snprintf(name, sizeof(name), "%.100s can't be packed", file->name);
			return write_failed(making, name, wrong, NULL);
		}
		return 1;
	}
	return maker_replace(written, to) || write_failed(making, "The output folder can't be written", file->name, ADVICE_FOLDER);
}

/* A run ended: its file goes to its place. False when it isn't written, which stops the others */
static int run_ended(void *context, int index)
{
	making_t *const making = context;
	const maker_run_t *const run = &making->runs[index];
	const char *const name = maker_list_files[making->file_of[index]].name;
	char written[MAKER_WORK_PATH_SIZE], last[512];
	int argument = 0;

	while (run->arguments[argument + 1])
		argument++;
	snprintf(written, sizeof(written), "%s", run->arguments[argument]);
	making->ended[index] = 1;
	making->done++;
	if (making->log)
		fprintf(making->log, "%-12s (%d of %d)\n", name, making->done, making->run_count);
	run_output(run->log, making->log, last, sizeof(last));
	if (making->log)
		fflush(making->log);
	if (run->code != 0 || !maker_file_exists(written))
	{
		char what[128];

		snprintf(what, sizeof(what), "%.100s can't be written", name);
		run_words(run, last, sizeof(last));
		return write_failed(making, what, last, NULL);
	}
	if (!place(making, &maker_list_files[making->file_of[index]], written))
		return 0;
	tell_writing(making);
	return 1;
}

/* ---- the runs prepare asks for (disc_maker_run) ---- */

/* The making whose prepare is running, NULL at any other time: a run's own process has none. */
static making_t *preparing;

typedef struct asked
{
	const making_t *making;
	maker_run_t *runs;
	int count, done;
	char last[512];    /* the failed run's words, kept until the next call */
} asked_t;

static const char *prepare_step(void)
{
	return disc_maker_game.prepare_step ? disc_maker_game.prepare_step : "getting ready";
}

static int asked_ended(void *context, int index)
{
	asked_t *const asked = context;
	const maker_run_t *const run = &asked->runs[index];
	FILE *const log = asked->making->log;

	asked->done++;
	if (log)
		fprintf(log, "%-12s (%d of %d)\n", "prepare", asked->done, asked->count);
	run_output(run->log, log, asked->last, sizeof(asked->last));
	if (log)
		fflush(log);
	if (run->code != 0)
	{
		run_words(run, asked->last, sizeof(asked->last));
		return 0;
	}
	tell(asked->making, prepare_step(), asked->done, asked->count);
	return 1;
}

/* One asked run's command and log. NULL, or what stops it */
static const char *asked_run(making_t *making, maker_run_t *run, const char *const *options, const char *folder,
	int index, int *skipped)
{
	maker_option_t *given;
	maker_list_file_t file = { "prepare", 0, NULL, MAKER_FILE };
	char name[MAKER_WORK_PATH_SIZE];
	int good;

	while (options[file.option_count])
		file.option_count++;
	if (!(given = calloc((size_t)file.option_count + 1, sizeof(*given))))
		return "there is no memory left";
	for (int option = 0; option < file.option_count; option++)
	{
		given[option].text = options[option];
		given[option].file = -1;
	}
	file.options = given;
	if ((*skipped = left_out(making, &file)) != 0)
	{
		free(given);
		return NULL;
	}
	good = run_arguments(making, run, &file, NULL);
	free(given);
	if (!good)
		return "an option of this program's runs can't be used";
	if (snprintf(name, sizeof(name), "%s/%d.log", folder, index) >= (int)sizeof(name))
		return "the output folder's path is too long";
	return (run->log = copy_text(name)) != NULL ? NULL : "there is no memory left";
}

const char *disc_maker_run(const disc_maker_work_t *work, const char *const *const *options, int count)
{
	static asked_t asked;
	making_t *const making = preparing;
	char folder[MAKER_WORK_PATH_SIZE];
	const char *problem = NULL;

	if (!making || !work || work->folder != making->work || count < 0)
		return "disc_maker_run is for prepare";
	if (count == 0)
		return NULL;
	if (!maker_join(making->work, RUNS_TREE, folder, sizeof(folder)) || !maker_make_folders(folder))
		return "the output folder can't be written";
	memset(&asked, 0, sizeof(asked));
	asked.making = making;
	if (!(asked.runs = calloc((size_t)count, sizeof(*asked.runs))))
		return "there is no memory left";
	for (int index = 0; index < count && !problem; index++)
	{
		int skipped = 0;

		problem = asked_run(making, &asked.runs[asked.count], options[index], folder, index, &skipped);
		if (!skipped)
			asked.count++;
	}
	if (!problem && asked.count)
	{
		tell(making, prepare_step(), 0, asked.count);
		if (!maker_run_all(asked.runs, asked.count, disc_maker_game.at_once, asked_ended, &asked))
			problem = asked.last;
	}
	for (int index = 0; index < asked.count; index++)
		free_run(&asked.runs[index]);
	free(asked.runs);
	return problem;
}

/* The list's files, but the ones of an input that isn't there */
static int write_files(making_t *making)
{
	const size_t files = (size_t)maker_list_file_count;
	char folder[MAKER_WORK_PATH_SIZE], path[MAKER_WORK_PATH_SIZE + 16];

	/* the project's files the options name, as this program carries them */
	if (!maker_join(making->work, PROJECT_TREE, folder, sizeof(folder)) || !maker_make_folder(folder))
		return write_failed(making, "The output folder can't be written", making->work, ADVICE_FOLDER);
	for (int input = 0; input < maker_list_input_count; input++)
	{
		snprintf(path, sizeof(path), "%s/%d", folder, input);
		if (!maker_write_bytes(path, maker_list_inputs[input].bytes, maker_list_inputs[input].size))
			return write_failed(making, "The output folder can't be written", path, ADVICE_FOLDER);
	}
	if (!maker_join(making->work, WRITTEN_TREE, folder, sizeof(folder)) || !maker_make_folder(folder))
		return write_failed(making, "The output folder can't be written", making->work, ADVICE_FOLDER);

	making->runs = calloc(files + 1, sizeof(*making->runs));
	making->file_of = calloc(files + 1, sizeof(*making->file_of));
	making->ended = calloc(files + 1, 1);
	if (!making->runs || !making->file_of || !making->ended)
		return failed(making->outcome, "There is no memory left", NULL, NULL);
	for (int file = 0; file < maker_list_file_count; file++)
	{
		if (left_out(making, &maker_list_files[file]))
			continue;
		making->file_of[making->run_count] = file;
		if (!make_run(making, &making->runs[making->run_count++], &maker_list_files[file]))
			return 0;
	}
	tell_writing(making);
	return maker_run_all(making->runs, making->run_count, disc_maker_game.at_once, run_ended, making);
}

/* ---- the disc ---- */

/* What the player brings, looked at before anything is made of it */
static int inputs_usable(making_t *making)
{
	for (int input = 0; input < disc_maker_game.input_count; input++)
	{
		const disc_maker_input_t *const asked = &disc_maker_game.inputs[input];
		const char *const path = making->inputs->input[input];
		char what[128], detail[256];
		const maker_state_t state = maker_input_state(input, path, detail, sizeof(detail));
		const char *problem;

		if (state == MAKER_MISSING && asked->without)
		{
			if (making->log)
				fprintf(making->log, "%-9s not there: the disc goes without %s\n", asked->id, asked->without);
			continue;
		}
		if (making->log)
			fprintf(making->log, "%-9s %s\n", asked->id, path);
		if (state == MAKER_MISSING)
		{
			snprintf(what, sizeof(what), "%.100s: not found", asked->label);
			return failed(making->outcome, what, path, asked->advice_missing);
		}
		if (state == MAKER_WRONG)
		{
			snprintf(what, sizeof(what), "%.80s: not the one it needs", asked->label);
			return failed(making->outcome, what, detail, asked->advice_wrong);
		}
		if (asked->check && (problem = asked->check(path)) != NULL)
		{
			snprintf(what, sizeof(what), "%.80s: not the one it needs", asked->label);
			return failed(making->outcome, what, problem, asked->advice_wrong);
		}
		making->paths[input] = path;
	}
	return 1;
}

static int image(making_t *making)
{
	static char kit[MAKER_WORK_PATH_SIZE * 3], tree[MAKER_WORK_PATH_SIZE * 3], work[MAKER_WORK_PATH_SIZE * 3];
	static char audio[MAKER_WORK_PATH_SIZE * 3];
	char error[SATDISC_ERROR_MAX];
	const char **without = calloc((size_t)maker_list_file_count + 1, sizeof(*without));
	int count = 0, good;
	time_t date;

	if (!without)
		return failed(making->outcome, "There is no memory left", NULL, NULL);
	for (int file = 0; file < maker_list_file_count; file++)
		if (left_out(making, &maker_list_files[file]))
			without[count++] = maker_list_files[file].name;
	if (!maker_utf8_path(making->inputs->programs, kit, sizeof(kit)) || !maker_utf8_path(making->tree, tree, sizeof(tree))
		|| !maker_utf8_path(making->work, work, sizeof(work)) || !maker_utf8_path(making->audio, audio, sizeof(audio)))
	{
		free((void *)without);
		return failed(making->outcome, "The disc's image can't be written", "a path the system can't name", ADVICE_NAME);
	}
	good = satdisc_iso_date(time(NULL), &date, error, sizeof(error)) == 0
		&& satdisc_kit_image_player(kit, tree, audio, date, work, disc_maker_game.disc, without, count, error,
			sizeof(error)) == 0;
	free((void *)without);
	return good || write_failed(making, "The disc's image can't be written", error, NULL);
}

/* The disc in its folder, the audio tracks first. The tracks are files beside the cue, <disc>-NN.bin (#1116), and a
   set of files isn't replaced in one step: the ones there, any number of them, are taken out first (and the folder
   <disc>.audio a disc of before #1116 had them in), and all go back when anything after it fails. Only those names are
   touched. The image and last the cue go each in one step in place of the one there was. */
static int put(making_t *making, const char *folder)
{
	static const char *const ends[] = { ".iso", ".cue" };
	char name[DISC_MAKER_PATH_SIZE], from[MAKER_WORK_PATH_SIZE], to[MAKER_WORK_PATH_SIZE], before[MAKER_WORK_PATH_SIZE];
	char old[MAKER_WORK_PATH_SIZE], kept[MAKER_WORK_PATH_SIZE], stuck[MAKER_WORK_PATH_SIZE] = "";
	char held[SATDISC_AUDIO_TRACKS_MAX] = { 0 }, placed[SATDISC_AUDIO_TRACKS_MAX] = { 0 };
	int held_folder = 0, good = 1;

	if (!maker_make_folders(folder))
		return failed(making->outcome, "The disc's folder can't be made", folder, ADVICE_FOLDER);
	/* every path fits before a file moves: a track's name is as long as any of them */
	snprintf(name, sizeof(name), "%s.audio", disc_maker_game.disc);
	if (!maker_join(making->work, BEFORE_TREE, before, sizeof(before)) || !maker_join(folder, name, old, sizeof(old))
		|| !maker_join(before, name, kept, sizeof(kept)))
		return failed(making->outcome, "The output folder's path is too long", folder, ADVICE_FOLDER);
	if (!maker_make_folder(before))
		return write_failed(making, "The output folder can't be written", making->work, ADVICE_FOLDER);

	if (maker_folder_exists(old) && !(good = held_folder = maker_replace(old, kept)))
		snprintf(stuck, sizeof(stuck), "%s", old);
	for (int track = 0; track < SATDISC_AUDIO_TRACKS_MAX && good; track++)
	{
		good = !satdisc_track_name(disc_maker_game.disc, track + 1, name, sizeof(name))
			&& maker_join(folder, name, to, sizeof(to)) && maker_join(before, name, kept, sizeof(kept));
		if (good && maker_file_exists(to))
			good = held[track] = (char)maker_replace(to, kept);
		if (!good)
			snprintf(stuck, sizeof(stuck), "%s", to);
	}
	for (int track = 0; track < SATDISC_AUDIO_TRACKS_MAX && good; track++)
	{
		good = !satdisc_track_name(disc_maker_game.disc, track + 1, name, sizeof(name))
			&& maker_join(folder, name, to, sizeof(to)) && maker_join(making->work, name, from, sizeof(from));
		if (good && maker_file_exists(from))
			good = placed[track] = (char)maker_replace(from, to);
		if (!good)
			snprintf(stuck, sizeof(stuck), "%s", to);
	}
	for (int end = 0; end < 2 && good; end++)
	{
		snprintf(name, sizeof(name), "%s%s", disc_maker_game.disc, ends[end]);
		good = maker_join(making->work, name, from, sizeof(from)) && maker_join(folder, name, to, sizeof(to))
			&& maker_replace(from, to);
		if (!good)
			snprintf(stuck, sizeof(stuck), "%s", to);
	}
	if (!good)
	{
		/* the new tracks out of the way, back to the work folder, and then the old ones to their places */
		for (int track = 0; track < SATDISC_AUDIO_TRACKS_MAX; track++)
		{
			if (satdisc_track_name(disc_maker_game.disc, track + 1, name, sizeof(name)) || !maker_join(folder, name, to, sizeof(to)))
				continue;
			if (placed[track] && maker_join(making->work, name, from, sizeof(from)))
				maker_replace(to, from);
			if (held[track] && maker_join(before, name, kept, sizeof(kept)))
				maker_replace(kept, to);
		}
		snprintf(name, sizeof(name), "%s.audio", disc_maker_game.disc);
		if (held_folder && maker_join(before, name, kept, sizeof(kept)))
			maker_replace(kept, old);
		return failed(making->outcome, "The disc can't be put in its folder", stuck, ADVICE_IN_USE);
	}
	snprintf(name, sizeof(name), "%s.iso", disc_maker_game.disc);
	maker_join(folder, name, to, sizeof(to));
	making->outcome->size = maker_file_size(to);
	snprintf(name, sizeof(name), "%s.cue", disc_maker_game.disc);
	maker_join(folder, name, to, sizeof(to));
	snprintf(making->outcome->cue, sizeof(making->outcome->cue), "%s", to);
	return 1;
}

/* The work, in its folder, which is there and empty */
static int make(making_t *making, const char *folder)
{
	char path[MAKER_WORK_PATH_SIZE], problem_path[MAKER_WORK_PATH_SIZE];
	unsigned long long room;
	const char *problem;

	if (maker_room(making->work, &room) && room < disc_maker_game.room_mb * MEGABYTE)
		return no_room(making->outcome, room);

	/* what the player brings, out of its .zip */
	if (!maker_join(making->work, INPUTS_TREE, path, sizeof(path)) || !maker_make_folder(path))
		return write_failed(making, "The output folder can't be written", making->work, ADVICE_FOLDER);
	for (int input = 0; input < disc_maker_game.input_count; input++)
		if (making->paths[input])
		{
			if (!maker_input_ready(input, making->paths[input], path, making->ready[input], sizeof(making->ready[input])))
			{
				char what[128];

				snprintf(what, sizeof(what), "%.80s: can't be read", disc_maker_game.inputs[input].label);
				return write_failed(making, what, making->ready[input], disc_maker_game.inputs[input].advice_wrong);
			}
			making->paths[input] = making->ready[input];
		}
	if (disc_maker_game.prepare)
	{
		const disc_maker_work_t work = { making->work, making->paths };

		tell(making, prepare_step(), 0, 0);
		preparing = making;
		problem = disc_maker_game.prepare(&work);
		preparing = NULL;
		if (problem)
			return write_failed(making, "What the disc needs can't be taken out of your files", problem, NULL);
	}

	/* the game's programs; the player's files go beside them */
	tell(making, "copying the game's programs", 0, 0);
	if (!maker_join(making->inputs->programs, KIT_TREE, path, sizeof(path)))
		return failed(making->outcome, "The path of the game's programs is too long", making->inputs->programs, NULL);
	if (!maker_copy_tree(path, making->tree, problem_path, sizeof(problem_path)))
		return write_failed(making, "The game's programs can't be copied", problem_path, NULL);
	/* the audio's sources in a folder of their own, where the player's tracks join the kit's; a kit whose tracks are all
	   the player's may come with none (a .zip holds no empty folder) */
	if (!maker_join(making->inputs->programs, KIT_AUDIO_TREE, path, sizeof(path)))
		return failed(making->outcome, "The path of the game's programs is too long", making->inputs->programs, NULL);
	if (!maker_make_folder(making->audio))
		return write_failed(making, "The output folder can't be written", making->work, ADVICE_FOLDER);
	if (maker_folder_exists(path) && !maker_copy_tree(path, making->audio, problem_path, sizeof(problem_path)))
		return write_failed(making, "The game's programs can't be copied", problem_path, NULL);
	if (!write_files(making))
		return 0;

	tell(making, "writing the disc's image", 0, 0);
	if (!image(making))
		return 0;
	tell(making, "putting the disc in its folder", 0, 0);
	return put(making, folder);
}

int maker_make_disc(const maker_inputs_t *inputs, FILE *log, maker_step_t step, void *context, maker_outcome_t *outcome)
{
	static making_t making;    /* (its paths are too many for a thread's stack) */
	char self[DISC_MAKER_PATH_SIZE], folder[MAKER_WORK_PATH_SIZE], iso[MAKER_WORK_PATH_SIZE], cue[MAKER_WORK_PATH_SIZE];
	char detail[256], advice[128];
	maker_state_t programs;
	int made;

	memset(outcome, 0, sizeof(*outcome));
	memset(&making, 0, sizeof(making));
	making.inputs = inputs;
	making.log = log;
	making.step = step;
	making.context = context;
	making.outcome = outcome;
	making.self = self;

	/* what may stop it, before any work */
	tell(&making, "looking at your files", 0, 0);
	programs = maker_programs_state(inputs->programs, 1, detail, sizeof(detail));
	if (programs != MAKER_FOUND)
	{
		snprintf(advice, sizeof(advice), ADVICE_PROGRAMS, disc_maker_game.programs);
		return failed(outcome, programs == MAKER_MISSING ? "The game's programs aren't there" : "The game's programs can't be used",
			programs == MAKER_MISSING ? inputs->programs : detail, advice);
	}
	if (!maker_self(self, sizeof(self)))
		return failed(outcome, "This program can't start itself", "its folder's name has letters it can't use", ADVICE_NAME);
	if (log)
		fprintf(log, "%-9s %s\n", disc_maker_game.programs, inputs->programs);
	if (!inputs_usable(&making))
		return 0;
	if (!maker_join(inputs->out, disc_maker_game.disc, folder, sizeof(folder))
		|| snprintf(making.work, sizeof(making.work), "%s" WORK_SUFFIX, folder) >= (int)sizeof(making.work)
		|| !maker_join(making.work, DISC_TREE, making.tree, sizeof(making.tree))
		|| !maker_join(making.work, AUDIO_TREE, making.audio, sizeof(making.audio))
		|| snprintf(iso, sizeof(iso), "%s/%s.iso", folder, disc_maker_game.disc) >= (int)sizeof(iso)
		|| snprintf(cue, sizeof(cue), "%s/%s.cue", folder, disc_maker_game.disc) >= (int)sizeof(cue))
		return failed(outcome, "The output folder's path is too long", inputs->out, ADVICE_FOLDER);
	if (!maker_make_folders(inputs->out))
		return failed(outcome, "The output folder isn't there and can't be made", inputs->out, ADVICE_FOLDER);
	if (!maker_replaceable(iso) || !maker_replaceable(cue))
		return failed(outcome, "The disc made before can't be replaced", folder, ADVICE_IN_USE);

	/* the work folder, empty: what a run cut short left there goes */
	if (!maker_remove_tree(making.work) || !maker_make_folder(making.work))
		return write_failed(&making, "The output folder can't be written", making.work, ADVICE_FOLDER);
	made = make(&making, folder);
	free_runs(&making);
	maker_remove_tree(making.work);
	if (made && log)
		fprintf(log, "\nwritten   %s (the image %.1f MB)\n", outcome->cue, (double)outcome->size / (double)MEGABYTE);
	return made;
}
