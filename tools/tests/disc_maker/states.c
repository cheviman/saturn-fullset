/**
 *    Name:         states.c
 *    Description:  The disc maker's window in each of its states, drawn to pictures with no display (#1099): window.c as it
 *                  is, SDL's dummy video and its software renderer.
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.2.0: the steps a making tells, in steps.txt, #1102)
 *    Author:       Sebastian Toyos
 *
 *    states <the program's folder> <out folder>     the inputs are the ones beside the program, as for a player
 */

#include "../../maker/window.c"
/* (it is a maker too: it starts itself again for each of the disc's files, main.c's --write) */
#define main maker_main
#include "../../maker/main.c"
#undef main

static const char *out;

static int picture(const char *name)
{
	char path[1200];
	SDL_Surface *drawn;
	int saved;

	draw();
	drawn = SDL_RenderReadPixels(tool.renderer, NULL);
	snprintf(path, sizeof(path), "%s/%s.bmp", out, name);
	saved = drawn && SDL_SaveBMP(drawn, path);
	SDL_DestroySurface(drawn);
	return saved;
}

/* What a making tells the window, a line a time: "<done> <total> <step>" */
static void record(void *context, const char *step, int done, int total)
{
	fprintf(context, "%d %d %s\n", done, total, step);
}

static int steps(void)
{
	static maker_outcome_t outcome;
	maker_inputs_t inputs = tool.inputs;
	char path[1200];
	FILE *told;

	snprintf(path, sizeof(path), "%s/steps.txt", out);
	if (!(told = fopen(path, "w")))
		return 0;
	(void)maker_make_disc(&inputs, NULL, record, told, &outcome);
	return fclose(told) == 0;
}

int main(int argc, char **argv)
{
	int good;

	if (argc > 1 && strcmp(argv[1], MAKER_WRITE_OPTION) == 0)
		return maker_main(argc, argv);
	if (argc != 3)
		return 2;
	out = argv[2];
	SDL_SetMainReady();
	SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
	SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
	if (!SDL_Init(SDL_INIT_VIDEO))
		return 3;
	tool.hover = tool.pressed = NO_BUTTON;
	snprintf(tool.here, sizeof(tool.here), "%s", argv[1]);
	tool.window = SDL_CreateWindow("states", WINDOW_WIDTH, window_height(), SDL_WINDOW_HIDDEN);
	tool.renderer = SDL_CreateRenderer(tool.window, NULL);
	tool.telling = SDL_CreateMutex();
	if (!tool.renderer || !tool.telling || !letters_load(tool.renderer, &tool.font))
		return 4;
	refresh();
	good = picture("idle");
	/* a real run, on its thread, up to its end; the picture while it works is of a count it is told, not of the moment */
	tool.phase = MAKING;
	told_step(NULL, "writing LEVEL.BIN", 4, 10);
	good = good && picture("working");
	tool.phase = WAITING;
	start_making();
	end_making();
	good = good && picture("end") && steps();
	close_window();
	return good ? 0 : 5;
}
