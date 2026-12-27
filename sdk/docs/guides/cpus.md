# Both SH-2, their caches and the DMA

The Saturn has two SH-2, the same CPU twice, on one bus. The program runs on the master. The slave does nothing until
it is given a job. A DMA copies while both go on. All three gain time only when the data is where each one can see it,
and that is most of this page.

## A job for the slave

A job is a function and what it reads and writes. `cpu_jobs_post` hands it over and returns at once, and
`cpu_jobs_job_wait` waits for that one.

```c
#define POINTS 256

static int32_t heights[POINTS]; // the slave writes them
static int32_t slope;           // the slave reads it

static void
heights_make(void *arg)
{
	const int32_t step = *(const int32_t *)arg;

	for (int i = 0; i < POINTS; i++) {
		heights[i] = i * step;
	}
}

void
frame(void)
{
	const cpu_job_t job = {
		.run = heights_make,
		.arg = &slope,
		.arg_size = sizeof slope,
		.out = heights,
		.out_size = sizeof heights,
		.where = CPU_JOB_SLAVE
	};
	const cpu_job_id_t id = cpu_jobs_post(&job);

	// the master's own work of the frame goes here

	if (id != CPU_JOB_NONE) {
		cpu_jobs_job_wait(id);
	}
	// heights holds the slave's results
}
```

Call `cpu_jobs_init` once, before the first job. With `.where = CPU_JOB_SLAVE` the job is the slave's from the post
and runs behind the ones it has. With `CPU_JOB_CPUS` the master may take it too, inside `cpu_jobs_wait`, which runs
jobs until none is left: that is the form for many equal pieces of one work.

What `.arg` and `.out` point at has to last until the job is done. The `cpu_job_t` itself is copied.

## Data both CPUs use

Each SH-2 has a cache of 4 KB, and neither sees what the other CPU wrote (SH7604 Hardware Manual, p. 219). Its writes
do go to memory at once. So the one that reads has to drop its old copy first, and that is all the care there is.

The job system does it for what the job declares: `.arg_size` bytes on the slave before the job, and `.out_size` bytes
on the master after it. For anything else there are two ways:

```c
extern uint16_t map[4096];          // the master changed it since the last job
extern volatile uint32_t half_done; // the slave sets it in the middle of a job

void
job_that_reads_the_map(void *arg)
{
	(void)arg;
	cpu_cache_area_purge(map, sizeof map); // this CPU's old copy goes; the next reads come from memory
}

uint32_t
half_done_get(void)
{
	// Around the cache: for one word read again and again.
	return *(volatile uint32_t *)((uintptr_t)&half_done | CPU_CACHE_THROUGH);
}
```

A block read once and whole is cheaper purged. A word one CPU polls is read through `CPU_CACHE_THROUGH`. The same
holds after a DMA wrote to work RAM: the cache didn't see it either.

Give each CPU its own cache lines, 16 bytes each. Two CPUs that write neighbouring words don't damage them, but a
purge for one drops the other.

## Copying with the SCU's DMA

`scu_dma_transfer` starts a copy between high work RAM and the video or sound chips, and returns while it runs. The
master can work meanwhile, and stops only when it needs the same bus.

```c
#define TILES_BYTES 8192

static uint32_t tiles[TILES_BYTES / 4]; // in high work RAM

void
tiles_upload(void)
{
	scu_dma_transfer(0, (void *)VDP2_VRAM_ADDR(0, 0), tiles, TILES_BYTES);
	// other work
	scu_dma_transfer_wait(0);
}
```

- Level 0 moves up to 1 MB in a transfer. Levels 1 and 2 move up to 4 KB, and Janus's vertical blank uses them.
- The SCU's DMA doesn't reach low work RAM: a transfer from or to it stops the machine.
- A copy to VRAM that must not be seen halfway goes in the vertical blank. liblayer2d and libgame2d queue theirs for
  it; `sys/dma-queue.h` is the queue.

## Timing a piece of code

Each CPU has a timer of its own. `cpu_perf_start` and `cpu_perf_stop` add up what is between them, and
`cpu_perf_us_get` gives it in microseconds.

```c
extern void enemies_update(void); // the work to measure

static cpu_perf_t enemies_time;

void
measured_frame(void)
{
	cpu_perf_clear(&enemies_time);
	cpu_perf_start(&enemies_time);
	enemies_update();
	cpu_perf_stop(&enemies_time);

	log_warn("enemies: %lu us", (unsigned long)cpu_perf_us_get(&enemies_time));
}
```

Call `cpu_perf_init` once on each CPU that measures. A field is 16,683 us on NTSC. For the jobs,
`cpu_jobs_perf_set(true)` times every one, and `cpu_jobs_perf_get` gives each worker's sum. libmeter draws all of this
as bars over the running game.

## Limits and costs

- 32 jobs may wait at once (`CPU_JOBS_MAX`). `cpu_jobs_post` returns `CPU_JOB_NONE` past that.
- The slave's stack is 4,096 bytes. `IP_SLAVE_STACK_SIZE` changes it.
- A cache line is 16 bytes, and a purge takes about two cycles a line.
- A division in the divider takes 39 cycles (SH7604 Hardware Manual, 10.3.1, p. 292). An interrupt handler can't use
  it, nor what is built on it (`fix16_div`, the normalizations), because it would take the program's half-done one.
