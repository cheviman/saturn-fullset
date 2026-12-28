/**
 *    Name:         window.c
 *    Description:  The disc maker's window (#1099): what the player brings, with its state, the game's programs and the
 *                  output folder; files dropped on it, a button for the output folder and one (or Enter) that makes the
 *                  disc, with how far it is.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    From OutRunners Saturn's maker (ports/saturn/maker/window.c), whose author gives it here under this repository's
 *    MIT licence.
 *
 *    Each input starts as the console's default (input.c) and is what the player drops on the window. Under each row its
 *    place: the path the player gave, or for a default where the program looks ("beside this program"), never a folder of
 *    the computer's own, which a picture of the window would show. Each state is looked at again when the window comes
 *    back to the front (a file put beside the program meanwhile). The disc is made by make_disc.c on a thread of its own:
 *    the window keeps drawing while it works, and when it is closed then, it waits out of sight for the disc to be
 *    written. SDL gives paths in UTF-8; on Windows they go to the C library in the system's code page. On Windows the
 *    console the program is started with is closed when it is its own (a double click), and kept when it is a command
 *    line's.
 */
#define SDL_MAIN_HANDLED    /* (the program's main is main.c's, a console program's) */

#include "folder_dialog.h"
#include "letters.h"
#include "maker.h"

#ifdef _WIN32
#include <windows.h>    /* (the console's calls) */
#endif

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <stdio.h>
#include <string.h>

#define WINDOW_WIDTH     800
#define MARGIN           24
#define TITLE_TOP        24
#define ROWS_TOP         116
#define ROW_HEIGHT       44
#define LINE_GAP         4
#define ROWS_MAX         (DISC_MAKER_INPUTS_MAX + 2)    /* the programs and the output folder after them */
#define BUTTONS_GAP      8       /* below the last row */
#define BUTTON_WIDTH     300
#define BUTTON_HEIGHT    36
#define BUTTON_GAP       24
#define STATUS_GAP       20      /* below the buttons */
#define STATUS_HEIGHT    68
#define TITLE_SCALE      3
#define BAR_WIDTH        480
#define BAR_HEIGHT       6
#define BAR_EVERY        40      /* milliseconds between two of the bar's frames while it works */
#define BAR_ROUND        1600    /* milliseconds for its block to go across */
#define LETTER_SPACING   2       /* letters.c's pixels between two characters */
#define BESIDE           "beside this program"

#ifdef _WIN32
#define SEPARATOR "\\"
#else
#define SEPARATOR "/"
#endif

enum
{
	WAITING,
	MAKING,
	MADE,
	FAILED
};

enum
{
	NO_BUTTON = -1,
	FOLDER_BUTTON,
	MAKE_BUTTON,
	BUTTONS
};

typedef struct
{
	char line[200];               /* its name and its state: "ROM set (tower.zip): found" */
	char place[DISC_MAKER_PATH_SIZE + 16];    /* where it is: the player's path, or where a default is looked for */
	maker_state_t state;
	int needed;                   /* the disc can't be made without it */
} input_row;

typedef struct
{
	SDL_Window *window;
	SDL_Renderer *renderer;
	SDL_Cursor *arrow, *hand;
	letters font;
	char here[DISC_MAKER_PATH_SIZE];    /* the program's folder, with its separator: the defaults' */
	int here_unnamed;             /* its name has letters the C library can't open: nothing beside it is found */
	maker_inputs_t given;         /* what the player gave: files dropped, the folder chosen */
	maker_inputs_t inputs;        /* those and the defaults: what the next disc is made of */
	input_row rows[ROWS_MAX];
	int row_count;
	int phase, hover, pressed, no_dialog;
	char note[96];                /* what the folder's button had to say */
	Uint32 started;               /* SDL_GetTicks when it started making the disc */
	/* the thread that makes it: its own copy of the inputs, what it says as it goes and at the end */
	SDL_Thread *thread;
	maker_inputs_t making;
	maker_outcome_t outcome;
	char made_place[DISC_MAKER_PATH_SIZE + 64];    /* where the disc goes, as its row says it */
	int made;
	SDL_Mutex *telling;           /* held for the three below, which the thread writes and the window reads */
	char step[96];
	int step_done, step_total;
	SDL_AtomicInt done;
} tool_window;

static tool_window tool;

/* The window's own handle, the folder dialog's owner (Windows'; NULL elsewhere) */
static void *window_handle(SDL_Window *window)
{
#ifdef _WIN32
	void *handle = SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);

	if (handle)
		return handle;
#else
	(void)window;
#endif
	return NULL;
}

/* ---- the inputs' state ---- */

static void set_row(int row, const char *name, const char *place, maker_state_t state, const char *said, int needed)
{
	input_row *const set = &tool.rows[row];

	snprintf(set->line, sizeof(set->line), "%.110s: %.80s", name, said);
	snprintf(set->place, sizeof(set->place), "%s", place);
	set->state = state;
	set->needed = needed;
}

/* The inputs again (the player's, the defaults for the rest) and what each is now */
static void refresh(void)
{
	const int count = disc_maker_game.input_count;
	maker_inputs_t *const inputs = &tool.inputs;
	char detail[160], place[96];
	maker_state_t state;

	*inputs = tool.given;
	maker_defaults(inputs, tool.here);
	for (int input = 0; input < count; input++)
	{
		const disc_maker_input_t *const asked = &disc_maker_game.inputs[input];

		state = maker_input_state(input, inputs->input[input], detail, sizeof(detail));
		if (state == MAKER_MISSING && asked->without)
			snprintf(detail, sizeof(detail), "not found, the disc goes without %s", asked->without);
		set_row(input, asked->label, tool.given.input[input][0] ? inputs->input[input] : BESIDE, state,
			state == MAKER_FOUND ? "found" : detail[0] ? detail : "not found", asked->without == NULL);
	}
	/* (sizes alone here, at each time the window comes to the front: making the disc reads them all) */
	state = maker_programs_state(inputs->programs, 0, detail, sizeof(detail));
	snprintf(place, sizeof(place), "the folder %.40s, " BESIDE, disc_maker_game.programs);
	set_row(count, "The game's programs", place, state, state == MAKER_FOUND ? "found" : detail[0] ? detail : "not found", 1);
	state = maker_folder_exists(inputs->out) ? MAKER_FOUND : MAKER_MISSING;
	snprintf(detail, sizeof(detail), "%.60s goes here", disc_maker_game.disc);
	set_row(count + 1, "Output folder (your drive emulator's card, or any)", tool.given.out[0] ? inputs->out : BESIDE, state,
		state == MAKER_FOUND ? detail : "not found", 1);
	tool.row_count = count + 2;
}

/* The first row that stops the disc, or -1 */
static int stopping_row(void)
{
	/* (the programs first: without them nothing else is of use) */
	if (tool.rows[disc_maker_game.input_count].state != MAKER_FOUND)
		return disc_maker_game.input_count;
	for (int row = 0; row < tool.row_count; row++)
		if (tool.rows[row].state == MAKER_WRONG || (tool.rows[row].state == MAKER_MISSING && tool.rows[row].needed))
			return row;
	return -1;
}

static int buttons_top(void)
{
	return ROWS_TOP + (disc_maker_game.input_count + 2) * ROW_HEIGHT + BUTTONS_GAP;
}

static int status_top(void)
{
	return buttons_top() + BUTTON_HEIGHT + STATUS_GAP;
}

static int window_height(void)
{
	return status_top() + STATUS_HEIGHT;
}

/* ---- drawing ---- */

/* A line's width at scale 1, as letters_draw lays it out */
static int line_width(const char *text)
{
	int width = 0;

	for (; *text; text++)
		if (*text >= 0x20 && *text <= 0x7E)
			width += tool.font.widths[*text - 0x20] + LETTER_SPACING;
	return width > 0 ? width - LETTER_SPACING : 0;
}

/* 'text' in 'width' pixels: when it is wider, its end after "..." (a path's file is at its end) */
static const char *fitted(const char *text, int width, char *out, size_t size)
{
	const int dots = line_width("...") + LETTER_SPACING;
	int left = line_width(text);

	if (left <= width)
		return text;
	for (; *text && dots + left > width; text++)
		if (*text >= 0x20 && *text <= 0x7E)
			left -= tool.font.widths[*text - 0x20] + LETTER_SPACING;
	snprintf(out, size, "...%s", text);
	return out;
}

static void fill(int r, int g, int b, const SDL_Rect *box)
{
	SDL_FRect fbox;

	SDL_RectToFRect(box, &fbox);
	SDL_SetRenderDrawColor(tool.renderer, (Uint8)r, (Uint8)g, (Uint8)b, 255);
	SDL_RenderFillRect(tool.renderer, &fbox);
}

static SDL_Rect button_box(int button)
{
	SDL_Rect box;

	box.w = BUTTON_WIDTH;
	box.h = BUTTON_HEIGHT;
	box.x = (WINDOW_WIDTH - BUTTONS * BUTTON_WIDTH - (BUTTONS - 1) * BUTTON_GAP) / 2
		+ button * (BUTTON_WIDTH + BUTTON_GAP);
	box.y = buttons_top();
	return box;
}

static int button_at(int x, int y)
{
	for (int button = 0; button < BUTTONS; button++)
	{
		const SDL_Rect box = button_box(button);
		const SDL_Point point = { x, y };

		if (SDL_PointInRect(&point, &box))
			return button;
	}
	return NO_BUTTON;
}

/* Nothing works while the disc is made; the folder's button, when the system has no folder dialog */
static int button_works(int button)
{
	return button != NO_BUTTON && tool.phase != MAKING && !(button == FOLDER_BUTTON && tool.no_dialog);
}

static void draw_button(int button, const char *label)
{
	const SDL_Rect box = button_box(button);
	const int works = button_works(button), lit = works && tool.hover == button;
	SDL_Color text = { 255, 255, 255, 255 };

	if (!works)
	{
		fill(52, 62, 110, &box);
		text.r = 150;
		text.g = 160;
		text.b = 200;
	}
	else if (button == MAKE_BUTTON)
	{
		/* (the one Enter presses: yellow) */
		if (lit)
			fill(255, 236, 140, &box);
		else
			fill(255, 210, 60, &box);
		text.r = 16;
		text.g = 24;
		text.b = 64;
	}
	else if (lit)
		fill(84, 116, 224, &box);
	else
		fill(48, 76, 170, &box);
	letters_draw(tool.renderer, &tool.font, label, box.y + (box.h - LETTERS_CELL) / 2, 1, text, 2 * box.x + box.w);
}

/* While it works, below the step it is at: a bar as long as the files already written, or while there is nothing to count
   a block going across it */
static void draw_bar(int y, int done, int total)
{
	const Uint32 into = (Uint32)(SDL_GetTicks() - tool.started) % BAR_ROUND;
	SDL_Rect bar, block;

	bar.w = BAR_WIDTH;
	bar.h = BAR_HEIGHT;
	bar.x = (WINDOW_WIDTH - BAR_WIDTH) / 2;
	bar.y = y;
	fill(40, 52, 110, &bar);
	block = bar;
	if (total > 0)
		block.w = (int)((long long)BAR_WIDTH * done / total);
	else
	{
		block.w = BAR_WIDTH / 5;
		block.x = bar.x + (int)(into * (Uint32)(BAR_WIDTH - block.w) / BAR_ROUND);
	}
	fill(255, 210, 60, &block);
}

/* The largest scale the title fits the window at */
static int title_scale(void)
{
	int scale = TITLE_SCALE;

	while (scale > 1 && line_width(disc_maker_game.title) * scale > WINDOW_WIDTH - 2 * MARGIN)
		scale--;
	return scale;
}

/* What is below the buttons while nothing is made: what is wanting, or what Enter does */
static const char *idle_lines(char *first, size_t size, char *second, size_t second_size, int *wrong)
{
	const int row = stopping_row(), inputs = disc_maker_game.input_count;

	second[0] = '\0';
	if (row < 0)
	{
		if (disc_maker_game.takes)
			snprintf(first, size, "Enter makes the disc: %s", disc_maker_game.takes);
		else
			snprintf(first, size, "Enter makes the disc");
		snprintf(second, second_size, "To use another file, drop it on this window");
	}
	else if (row == inputs)
		snprintf(first, size, "Unzip the whole package: the folder %s goes beside this program", disc_maker_game.programs);
	else if (row > inputs)
		snprintf(first, size, "Choose another output folder");
	else
	{
		const disc_maker_input_t *const asked = &disc_maker_game.inputs[row];
		const char *const advice = tool.rows[row].state == MAKER_WRONG ? asked->advice_wrong : asked->advice_missing;

		*wrong = tool.rows[row].state == MAKER_WRONG;
		snprintf(first, size, "%s", advice ? advice : "Drop it on this window, or put it " BESIDE);
		snprintf(second, second_size, "It is yours to bring: nothing of the game comes with this program");
	}
	return first;
}

static void draw(void)
{
	const SDL_Color white = { 255, 255, 255, 255 }, yellow = { 255, 220, 64, 255 }, red = { 255, 110, 90, 255 };
	const int width = WINDOW_WIDTH - 2 * MARGIN, scale = title_scale();
	char line[256], more[256], shorter[DISC_MAKER_PATH_SIZE + 160], next[256];
	const char *first, *second = NULL, *third = NULL;
	int y = ROWS_TOP, done = 0, total = 0, wrong = 0;
	SDL_Color colour = white;

	/* (a hand over a button that works) */
	if (tool.hand && tool.arrow)
		SDL_SetCursor(button_works(tool.hover) ? tool.hand : tool.arrow);
	SDL_SetRenderDrawColor(tool.renderer, 16, 24, 64, 255);
	SDL_RenderClear(tool.renderer);
	letters_draw(tool.renderer, &tool.font, disc_maker_game.title, TITLE_TOP + LETTERS_CELL * (TITLE_SCALE - scale) / 2, scale,
		yellow, WINDOW_WIDTH);
	letters_draw(tool.renderer, &tool.font, disc_maker_game.about, TITLE_TOP + LETTERS_CELL * TITLE_SCALE + 12, 1, white,
		WINDOW_WIDTH);
	for (int row = 0; row < tool.row_count; row++)
	{
		const input_row *const at = &tool.rows[row];

		letters_draw(tool.renderer, &tool.font, fitted(at->line, width, shorter, sizeof(shorter)), y, 1,
			at->state == MAKER_FOUND ? yellow : at->state == MAKER_MISSING && !at->needed ? white : red, WINDOW_WIDTH);
		letters_draw(tool.renderer, &tool.font, fitted(at->place, width, shorter, sizeof(shorter)),
			y + LETTERS_CELL + LINE_GAP, 1, white, WINDOW_WIDTH);
		y += ROW_HEIGHT;
	}
	draw_button(FOLDER_BUTTON, tool.no_dialog ? "No folder dialog on this system" : "Choose the output folder");
	draw_button(MAKE_BUTTON, tool.phase == MAKING ? "Making the disc..." : "Make the disc");

	/* below the buttons: what it is doing, what it made or what failed */
	if (tool.phase == MAKING)
	{
		SDL_LockMutex(tool.telling);
		done = tool.step_done;
		total = tool.step_total;
		if (total > 0)
			snprintf(line, sizeof(line), "Making the disc: %s (%d of %d done)", tool.step, done, total);
		else
			snprintf(line, sizeof(line), "Making the disc: %s", tool.step[0] ? tool.step : "starting");
		SDL_UnlockMutex(tool.telling);
		first = line;
		colour = yellow;
	}
	else if (tool.phase == MADE)
	{
		snprintf(line, sizeof(line), "The disc is made: %.60s.cue and %.60s.iso (%.1f MB)", disc_maker_game.disc,
			disc_maker_game.disc, (double)tool.outcome.size / (1024.0 * 1024.0));
		maker_next(next, sizeof(next));
		first = line;
		second = tool.made_place;
		third = next;
		colour = yellow;
	}
	else if (tool.phase == FAILED)
	{
		first = tool.outcome.what;
		second = tool.outcome.detail;
		third = tool.outcome.advice;
		colour = red;
	}
	else if (tool.note[0])
	{
		first = tool.note;
		colour = red;
	}
	else if (tool.here_unnamed)
	{
		first = "The name of this program's folder has letters it can't use";
		second = "Move the folder to one with plain letters in its name";
		colour = red;
	}
	else
	{
		first = idle_lines(line, sizeof(line), more, sizeof(more), &wrong);
		second = more;
		if (wrong)
			colour = red;
	}
	y = status_top();
	letters_draw(tool.renderer, &tool.font, fitted(first, width, shorter, sizeof(shorter)), y, 1, colour, WINDOW_WIDTH);
	if (tool.phase == MAKING)
		draw_bar(y + LETTERS_CELL + LINE_GAP * 3, done, total);
	else
	{
		if (second && second[0])
			letters_draw(tool.renderer, &tool.font, fitted(second, width, shorter, sizeof(shorter)), y + LETTERS_CELL + LINE_GAP,
				1, white, WINDOW_WIDTH);
		if (third && third[0])
			letters_draw(tool.renderer, &tool.font, fitted(third, width, shorter, sizeof(shorter)),
				y + 2 * (LETTERS_CELL + LINE_GAP), 1, white, WINDOW_WIDTH);
	}
}

/* The window's picture, on the screen */
static void show(void)
{
	draw();
	SDL_RenderPresent(tool.renderer);
}

/* ---- what the buttons do ---- */

static void told_step(void *context, const char *step, int done, int total)
{
	(void)context;
	SDL_LockMutex(tool.telling);
	snprintf(tool.step, sizeof(tool.step), "%s", step);
	tool.step_done = done;
	tool.step_total = total;
	SDL_UnlockMutex(tool.telling);
}

static int making_thread(void *context)
{
	(void)context;
	tool.made = maker_make_disc(&tool.making, NULL, told_step, NULL, &tool.outcome);
	SDL_SetAtomicInt(&tool.done, 1);
	return 0;
}

static void start_making(void)
{
	if (tool.phase == MAKING)
		return;
	refresh();
	tool.making = tool.inputs;
	if (tool.given.out[0])
		snprintf(tool.made_place, sizeof(tool.made_place), "%s%.60s", tool.making.out, disc_maker_game.disc);
	else
		snprintf(tool.made_place, sizeof(tool.made_place), "the folder %.60s, " BESIDE, disc_maker_game.disc);
	memset(&tool.outcome, 0, sizeof(tool.outcome));
	told_step(NULL, "", 0, 0);
	SDL_SetAtomicInt(&tool.done, 0);
	tool.note[0] = '\0';
	tool.started = (Uint32)SDL_GetTicks();
	tool.phase = MAKING;
	if (!(tool.thread = SDL_CreateThread(making_thread, "disc maker", NULL)))
	{
		snprintf(tool.outcome.what, sizeof(tool.outcome.what), "Making the disc can't start");
		tool.phase = FAILED;
	}
}

static void end_making(void)
{
	SDL_WaitThread(tool.thread, NULL);
	tool.thread = NULL;
	tool.phase = tool.made ? MADE : FAILED;
	refresh();
}

static void choose_folder(void)
{
	char chosen[DISC_MAKER_PATH_SIZE - 64];    /* (room for its separator and the disc's folder after it) */
	int got;

	got = folder_dialog(window_handle(tool.window), tool.inputs.out, chosen, sizeof(chosen));
	SDL_PumpEvents();
	SDL_FlushEvents(SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_WHEEL);    /* (what the mouse did over the dialog) */
	tool.pressed = NO_BUTTON;
	tool.note[0] = '\0';
	if (got == FOLDER_NO_DIALOG)
		tool.no_dialog = 1;    /* (the button says so; the folder stays as it was) */
	else if (got == FOLDER_UNUSABLE)
		snprintf(tool.note, sizeof(tool.note), "The folder chosen can't be used");
	else if (got == FOLDER_CHOSEN)
	{
		const size_t length = strlen(chosen);
		const int ends = length > 0 && (chosen[length - 1] == '/' || chosen[length - 1] == '\\');

		snprintf(tool.given.out, sizeof(tool.given.out), "%s%s", chosen, ends ? "" : SEPARATOR);
		tool.phase = WAITING;
	}
	refresh();
}

static void press(int button)
{
	if (!button_works(button))
		return;
	if (button == FOLDER_BUTTON)
		choose_folder();
	else
		start_making();
}

/* Started from Explorer the console is the tool's own: it closes, and the window stays. From a command line
   it is the command line's, and stays */
static void close_own_console(void)
{
#ifdef _WIN32
	DWORD processes[2];

	if (GetConsoleProcessList(processes, 2) == 1)
		FreeConsole();
#endif
}

static void close_window(void)
{
	if (tool.hand)
		SDL_DestroyCursor(tool.hand);
	if (tool.arrow)
		SDL_DestroyCursor(tool.arrow);
	letters_free(&tool.font);
	if (tool.telling)
		SDL_DestroyMutex(tool.telling);
	if (tool.renderer)
		SDL_DestroyRenderer(tool.renderer);
	if (tool.window)
		SDL_DestroyWindow(tool.window);
	SDL_Quit();
}

int maker_window(const char *here)
{
	int running = 1;

	SDL_SetMainReady();
	if (!SDL_Init(SDL_INIT_VIDEO))
		return -1;
	memset(&tool, 0, sizeof(tool));
	tool.hover = tool.pressed = NO_BUTTON;
	snprintf(tool.here, sizeof(tool.here), "%s", here);
	tool.here_unnamed = !here[0];
	tool.window = SDL_CreateWindow(disc_maker_game.title, WINDOW_WIDTH, window_height(), SDL_WINDOW_HIDDEN);
	tool.renderer = tool.window ? SDL_CreateRenderer(tool.window, NULL) : NULL;
	tool.telling = SDL_CreateMutex();
	if (!tool.renderer || !tool.telling || !letters_load(tool.renderer, &tool.font))
	{
		close_window();
		return -1;
	}
	tool.arrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
	tool.hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
	SDL_SetEventEnabled(SDL_EVENT_DROP_FILE, true);
	refresh();
	SDL_ShowWindow(tool.window);
	close_own_console();
	show();
	while (running)
	{
		SDL_Event event;
		const int making = tool.phase == MAKING;
		const int got = making ? SDL_WaitEventTimeout(&event, BAR_EVERY) : SDL_WaitEvent(&event);

		if (making && SDL_GetAtomicInt(&tool.done))
		{
			end_making();
			show();
		}
		if (!got)
		{
			if (!making)
				break;     /* (SDL's events failed) */
			if (tool.phase == MAKING)
				show();    /* (the bar's next frame) */
			continue;
		}
		if (event.type == SDL_EVENT_QUIT)
			running = 0;
		else if (event.type == SDL_EVENT_DROP_FILE)
		{
			if (tool.phase != MAKING)
			{
				char path[DISC_MAKER_PATH_SIZE];

				tool.note[0] = '\0';
				if (maker_native_path(event.drop.data, path, sizeof(path)))
					snprintf(tool.given.input[maker_dropped(path)], sizeof(path), "%s", path);
				else
					snprintf(tool.note, sizeof(tool.note), "What you dropped has letters in its name this program can't use");
				tool.phase = WAITING;
				refresh();
				show();
			}
		}
		else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat
			&& (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER))
		{
			press(MAKE_BUTTON);
			show();
		}
		else if (event.type == SDL_EVENT_MOUSE_MOTION)
		{
			const int hover = button_at((int)event.motion.x, (int)event.motion.y);

			if (hover != tool.hover)
			{
				tool.hover = hover;
				show();
			}
		}
		else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT)
			tool.pressed = button_at((int)event.button.x, (int)event.button.y);
		else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT)
		{
			const int button = button_at((int)event.button.x, (int)event.button.y);

			if (button != NO_BUTTON && button == tool.pressed)
				press(button);
			tool.pressed = NO_BUTTON;
			show();
		}
		else if (event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST)
		{
			/* (any event of the window's: SDL 3 has each as an event of its own) */
			if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED && tool.phase != MAKING)
				refresh();
			else if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE)
				tool.hover = NO_BUTTON;
			show();
		}
	}
	if (tool.thread)
	{
		/* (closed while it works: the disc is finished out of sight) */
		SDL_HideWindow(tool.window);
		SDL_WaitThread(tool.thread, NULL);
	}
	close_window();
	return 0;
}
