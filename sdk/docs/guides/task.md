# A frame as a list of tasks

A game's frame is a list of things that each do a bit of work: the player, each enemy, each spark. libtask keeps that
list. A task is a function and a block of memory of its own, and it can add others and close itself. All the memory is
taken when the program is built: nothing is allocated while it runs.

## A list, and a task with its own memory

```c
#include <task_list.h>

typedef struct {
	int16_t x;
	int16_t dx;
} ball_t;

// 32 tasks with 64 bytes each, and a pool of 16 blocks of 256
TASK_LIST_STORAGE(store, 32, 64, 16, 256);
static task_list_t tasks;

static void
ball_step(task_t *task)
{
	ball_t * const ball = task_memory(task);

	ball->x += ball->dx;
	if (ball->x > 320) {
		task_close(task); // nothing of the task may be used after this
	}
}

void
start(void)
{
	task_list_init(&tasks, &store);

	task_t * const task = task_list_add(&tasks, ball_step);
	ball_t * const ball = task_memory(task);

	*ball = (ball_t){ .x = 0, .dx = 2 };
}

void
frame(void)
{
	task_list_run(&tasks);
}
```

A task's memory holds what its last owner left, so set all of it when you add the task. The first add on an empty list
can't fail; any other can, and gives `NULL`.

## Tasks that add tasks

```c
#include <task_list.h>

typedef struct {
	uint8_t frames;
} spark_t;

static void
spark_step(task_t *task)
{
	spark_t * const spark = task_memory(task);

	if (--spark->frames == 0) {
		task_close(task);
	}
}

void
explode(task_list_t *tasks)
{
	for (uint8_t i = 0; i < 8; i++) {
		task_t * const task = task_list_add(tasks, spark_step);

		if (task == NULL) {
			return; // the list is full: fewer sparks
		}
		((spark_t *)task_memory(task))->frames = (uint8_t)(20 + i);
	}
}
```

## The order they run in

The list runs from the first task to the last, and changes made on the way count at once:

- A task added at the end runs in the same frame.
- `task_list_add_after` puts one right after another task. After the running one, it runs next. After one that has run
  already, it waits for the next frame.
- A task closed before its turn doesn't run.

## The pool of blocks

A task that sometimes needs more memory takes a block and gives it back. Closing the task gives back all it holds.

```c
#include <string.h>

#include <task_list.h>

#define PATH_POINTS 32

typedef struct {
	int16_vec2_t *path; // NULL until the enemy finds its way
	uint8_t point;
} enemy_t;

static void
enemy_step(task_t *task)
{
	enemy_t * const enemy = task_memory(task);

	if (enemy->path == NULL) {
		enemy->path = task_block_take(task);
		if (enemy->path == NULL) {
			return; // every block is taken: try again the next frame
		}
		memset(enemy->path, 0, PATH_POINTS * sizeof(*enemy->path));
		enemy->point = 0;
	}
	if (++enemy->point == PATH_POINTS) {
		task_block_give(task, enemy->path);
		enemy->path = NULL;
	}
}

void
enemy_add(task_list_t *tasks)
{
	task_t * const task = task_list_add(tasks, enemy_step);

	if (task != NULL) {
		*(enemy_t *)task_memory(task) = (enemy_t){ .path = NULL };
	}
}
```

## Limits and costs

- A step from a task to the next takes 17 cycles, an add 96 and a close 259. With 30 taken entries to look past, an
  add takes 590. Measured in the emulator (`sdk/tests/task_list_cost.py`), not on the console.
- Don't call `task_list_run` or `task_list_init` from a task.
- `task_list_run` is the only thing that runs the list. No interrupt touches it.
