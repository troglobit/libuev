/* Verifies a one-shot timer that is moved while it is running */
#include "check.h"

static struct timespec start;
static int fired, moves;
static uev_t timer, mover;

static int elapsed(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);

	return (now.tv_sec - start.tv_sec) * 1000 + (now.tv_nsec - start.tv_nsec) / 1000000;
}

static void timer_cb(uev_t *w, void *arg, int events)
{
	int *expect = arg;
	int msec = elapsed();

	fired++;
	fail_unless(msec >= *expect);
	fail_unless(msec < *expect + 50);
	uev_exit(w->ctx);
}

/* Every 50 msec, three times, move the timer 100 msec ahead */
static void later_cb(uev_t *w, void *arg, int events)
{
	fail_unless(uev_timer_set(&timer, 100, 0) == 0);
	if (++moves == 3)
		uev_timer_stop(w);
}

/* After 50 msec, move the timer from 500 msec to 20 msec from now */
static void sooner_cb(uev_t *w, void *arg, int events)
{
	fail_unless(uev_timer_set(&timer, 20, 0) == 0);
}

/* After 50 msec, move the timer ahead, then disarm it */
static void disarm_cb(uev_t *w, void *arg, int events)
{
	fail_unless(uev_timer_set(&timer, 200, 0) == 0);
	fail_unless(uev_timer_set(&timer, 0, 0) == 0);
}

/* After 50 msec, move the timer ahead, then back, but not as far back */
static void back_cb(uev_t *w, void *arg, int events)
{
	fail_unless(uev_timer_set(&timer, 200, 0) == 0);
	fail_unless(uev_timer_set(&timer, 80, 0) == 0);
}

static void exit_cb(uev_t *w, void *arg, int events)
{
	uev_exit(w->ctx);
}

static void run(uev_cb_t *cb, int timeout, int period, int expect)
{
	uev_ctx_t ctx;
	uev_t end;

	fired = moves = 0;
	fail_unless(uev_init(&ctx) == 0);
	fail_unless(uev_timer_init(&ctx, &timer, timer_cb, &expect, timeout, 0) == 0);
	fail_unless(uev_timer_init(&ctx, &mover, cb, NULL, 50, period) == 0);
	fail_unless(uev_timer_init(&ctx, &end, exit_cb, NULL, 400, 0) == 0);

	clock_gettime(CLOCK_MONOTONIC, &start);
	fail_unless(uev_run(&ctx, 0) == 0);
	fail_unless(fired == (expect ? 1 : 0));
}

int main(void)
{
	/* Moved at 50, 100 and 150 msec, expires 100 msec after the last */
	run(later_cb, 100, 50, 250);
	fail_unless(moves == 3);

	/* Moved to an earlier time */
	run(sooner_cb, 500, 0, 70);

	/* Moved ahead and back, to after the time it first had */
	run(back_cb, 100, 0, 130);

	/* Moved ahead and then disarmed, must never expire */
	run(disarm_cb, 100, 0, 0);

	return 0;
}

/**
 * Local Variables:
 *  indent-tabs-mode: t
 *  c-file-style: "linux"
 * End:
 */
