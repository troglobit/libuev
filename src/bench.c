/*
 * Copyright 2003 Niels Provos <provos@citi.umich.edu>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 4. The name of the author may not be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 *
 * Mon 03/10/2003 - Modified by Davide Libenzi <davidel@xmailserver.org>
 *
 *     Added chain event propagation to improve the sensitivity of
 *     the measure respect to the event loop efficency.
 *
 * Sun 04/08/2013 - Modified by Joachim Nilsson <troglobit@gmail.com>
 *
 *     Adaptations for libuEv, no libev/libevent API wrappers available.
 *     Reindent to Linux coding style
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

static int num_pipes, num_active, num_writes, num_runs;
static int use_pipes, timers, count, writes, fired;
static int *pipes;

static void die(const char *what)
{
	perror(what);
	exit(1);
}

static void loop_touch(int idx);

/* Every backend calls this when descriptor pair idx is readable on fd */
static void on_read(int idx, int fd)
{
	int widx = idx + 1;
	u_char ch;

	if (timers)
		loop_touch(idx);

	if (read(fd, &ch, sizeof(ch)) != sizeof(ch))
		die("read");
	count++;
	if (writes) {
		if (widx >= num_pipes)
			widx -= num_pipes;

		if (write(pipes[2 * widx + 1], "e", 1) < 0)
			die("write");

		writes--;
		fired++;
	}
}

/*
 * The backends, one per event loop.  Each has the same six functions:
 *
 *   loop_setup()    Create the event loop and a watcher per descriptor pair
 *   loop_set()      Watch fd for input, called again at the start of every
 *                   run, with -t also set the timer, 10-11 seconds from now
 *   loop_touch()    With -t, push the timer forward, called on every event
 *   loop_poll()     One pass of the event loop, without blocking
 *   loop_name()     Name and version of the event loop
 *   loop_cleanup()  Close the event loop
 */
#if defined(BENCH_LIBEV)
#include <ev.h>

static struct ev_loop *loop;
static ev_timer *evto;
static ev_io *evio;

static void read_cb(struct ev_loop *l, ev_io *w, int events)
{
	on_read(w - evio, w->fd);
}

static void timer_cb(struct ev_loop *l, ev_timer *w, int events)
{
	/* nop */
}

static void loop_setup(void)
{
	int i;

	evio = calloc(num_pipes, sizeof(*evio));
	evto = calloc(num_pipes, sizeof(*evto));
	loop = ev_default_loop(0);
	if (!evio || !evto || !loop)
		die("setup");

	for (i = 0; i < num_pipes; i++) {
		ev_init(&evio[i], read_cb);
		ev_init(&evto[i], timer_cb);
	}
}

static void loop_touch(int idx)
{
	evto[idx].repeat = 10. + drand48();
	ev_timer_again(loop, &evto[idx]);
}

static void loop_set(int idx, int fd)
{
	if (ev_is_active(&evio[idx]))
		ev_io_stop(loop, &evio[idx]);
	ev_io_set(&evio[idx], fd, EV_READ);
	ev_io_start(loop, &evio[idx]);

	if (timers)
		loop_touch(idx);
}

static void loop_poll(void)
{
	ev_run(loop, EVRUN_ONCE | EVRUN_NOWAIT);
}

static const char *loop_name(void)
{
	static char buf[32];

	snprintf(buf, sizeof(buf), "libev %d.%d", ev_version_major(), ev_version_minor());

	return buf;
}

static void loop_cleanup(void)
{
	ev_loop_destroy(loop);
	free(evto);
	free(evio);
}

#elif defined(BENCH_LIBEVENT)
#include <event2/event.h>
#include <event2/event_struct.h>

static struct event_base *base;
static struct event *evio;

static void read_cb(evutil_socket_t fd, short events, void *arg)
{
	on_read((struct event *)arg - evio, fd);
}

static void loop_setup(void)
{
	evio = calloc(num_pipes, sizeof(*evio));
	base = event_base_new();
	if (!evio || !base)
		die("setup");
}

/* In libevent the timeout belongs to the event, adding it again moves it */
static void loop_touch(int idx)
{
	struct timeval tv = { 10, drand48() * 1e6 };

	if (event_add(&evio[idx], &tv))
		die("event_add");
}

static void loop_set(int idx, int fd)
{
	if (event_initialized(&evio[idx]))
		event_del(&evio[idx]);
	event_assign(&evio[idx], base, fd, EV_READ | EV_PERSIST, read_cb, &evio[idx]);

	if (timers)
		loop_touch(idx);
	else if (event_add(&evio[idx], NULL))
		die("event_add");
}

static void loop_poll(void)
{
	event_base_loop(base, EVLOOP_ONCE | EVLOOP_NONBLOCK);
}

static const char *loop_name(void)
{
	static char buf[32];

	snprintf(buf, sizeof(buf), "libevent %s", event_get_version());

	return buf;
}

static void loop_cleanup(void)
{
	event_base_free(base);
	free(evio);
}

#else  /* libuEv */
#include "uev.h"

static uev_ctx_t ctx;
static uev_t *evio;
static uev_t *evto;

static void read_cb(uev_t *w, void *arg, int events)
{
	on_read(w - evio, w->fd);
}

static void timer_cb(uev_t *w, void *arg, int events)
{
	/* nop */
}

static void loop_setup(void)
{
	int i;

	evio = calloc(num_pipes, sizeof(*evio));
	evto = calloc(num_pipes, sizeof(*evto));
	if (!evio || !evto || uev_init(&ctx))
		die("setup");

	for (i = 0; i < num_pipes; i++) {
		if (uev_io_init(&ctx, &evio[i], read_cb, NULL, pipes[2 * i], UEV_READ))
			die("uev_io_init");

		if (timers && uev_timer_init(&ctx, &evto[i], timer_cb, NULL, 0, 0))
			die("uev_timer_init");
	}
}

static void loop_touch(int idx)
{
	if (uev_timer_set(&evto[idx], 10000 + drand48() * 1000, 0))
		die("uev_timer_set");
}

static void loop_set(int idx, int fd)
{
	if (uev_io_set(&evio[idx], fd, UEV_READ))
		die("uev_io_set");

	if (timers)
		loop_touch(idx);
}

static void loop_poll(void)
{
	uev_run(&ctx, UEV_ONCE | UEV_NONBLOCK);
}

static const char *loop_name(void)
{
#ifdef PACKAGE_VERSION
	return "libuEv " PACKAGE_VERSION;
#else
	return "libuEv";
#endif
}

static void loop_cleanup(void)
{
	uev_exit(&ctx);
	free(evto);
	free(evio);
}
#endif

static long usec(const struct timespec *from, const struct timespec *to)
{
	return (to->tv_sec - from->tv_sec) * 1000000L + (to->tv_nsec - from->tv_nsec) / 1000;
}

static void run_once(void)
{
	struct timespec ta, ts, te;
	int i, space;

	clock_gettime(CLOCK_MONOTONIC, &ta);
	for (i = 0; i < num_pipes; i++)
		loop_set(i, pipes[2 * i]);

	loop_poll();

	fired = 0;
	space = num_pipes / num_active;
	space = space * 2;
	for (i = 0; i < num_active; i++, fired++) {
		if (write(pipes[i * space + 1], "e", 1) < 0)
			die("write");
	}

	count = 0;
	writes = num_writes;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	do {
		loop_poll();
	} while (count != fired);
	clock_gettime(CLOCK_MONOTONIC, &te);

	printf("%8ld %8ld\n", usec(&ta, &te), usec(&ts, &te));
}

static int usage(int rc)
{
	fprintf(rc ? stderr : stdout,
		"Usage: bench [-hptv] [-a NUM] [-n NUM] [-r NUM] [-w NUM]\n"
		"\n"
		"Options:\n"
		"  -a NUM  Active descriptors, written to at the start, default: 1\n"
		"  -h      Show this help text\n"
		"  -n NUM  Number of descriptor pairs, default: 100\n"
		"  -p      Use pipes instead of socket pairs\n"
		"  -r NUM  Number of runs, default: 2\n"
		"  -t      Add a timer per descriptor, set again on every event\n"
		"  -v      Show which event loop this benchmark is built for\n"
		"  -w NUM  Writes passed on, each event writes to the next descriptor\n"
		"          until none remain, default: 100\n"
		"\n"
		"Prints one line per run, with two times in microseconds: the whole run,\n"
		"including setting up the watchers, and the event loop alone.  The loop\n"
		"handles the active descriptors plus the writes.  The first run is slower\n"
		"than the rest, it warms up the caches.\n"
		"\n"
		"Examples:\n"
		"  bench                               100 socket pairs, one active\n"
		"  bench -n 1000 -a 100                Many descriptors, few active\n"
		"  bench -n 1000 -a 1000 -w 10000      All active, long chains\n"
		"  bench -n 1000 -a 100 -t             Same as the second, with timers\n"
		"  bench -n 1000 -a 100 -p             Same as the second, on pipes\n"
		"  bench -n 1000 -a 100 -r 25          Same as the second, 25 runs\n");

	return rc;
}

int main(int argc, char **argv)
{
	struct rlimit rl;
	rlim_t need;
	int i, c, rc;

	num_pipes = 100;
	num_active = 1;
	num_writes = num_pipes;
	num_runs = 2;
	while ((c = getopt(argc, argv, ":a:hn:pr:tvw:")) != -1) {
		switch (c) {
		case 'a':
			num_active = atoi(optarg);
			break;

		case 'h':
			return usage(0);

		case 'n':
			num_pipes = atoi(optarg);
			break;

		case 'p':
			use_pipes = 1;
			break;

		case 'r':
			num_runs = atoi(optarg);
			break;

		case 't':
			timers = 1;
			break;

		case 'v':
			puts(loop_name());
			return 0;

		case 'w':
			num_writes = atoi(optarg);
			break;

		case ':':
			fprintf(stderr, "bench: option -%c requires an argument\n\n", optopt);
			return usage(1);

		default:
			if (optopt == '?')
				return usage(0);
			fprintf(stderr, "bench: invalid option -%c\n\n", optopt);
			return usage(1);
		}
	}

	if (num_pipes < 1 || num_active < 1 || num_active > num_pipes || num_writes < 0 || num_runs < 1) {
		fprintf(stderr, "bench: need -n and -r at least 1, -a from 1 to -n, and -w not negative\n");
		return 1;
	}

	/* Two descriptors per pair, one per timer, and some to spare */
	need = (rlim_t)num_pipes * 3 + 50;
	if (getrlimit(RLIMIT_NOFILE, &rl) == -1)
		die("getrlimit");
	if (rl.rlim_cur < need) {
		rl.rlim_cur = need;
		if (rl.rlim_max < need)
			rl.rlim_max = need;
		if (setrlimit(RLIMIT_NOFILE, &rl) == -1) {
			fprintf(stderr, "bench: cannot raise the limit to %lu open files: %s\n",
				(unsigned long)need, strerror(errno));
			return 1;
		}
	}

	pipes = calloc(num_pipes * 2, sizeof(int));
	if (!pipes)
		die("calloc");

	for (i = 0; i < num_pipes; i++) {
		if (use_pipes)
			rc = pipe2(&pipes[2 * i], O_NONBLOCK);
		else
			rc = socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, &pipes[2 * i]);
		if (rc == -1)
			die(use_pipes ? "pipe2" : "socketpair");
	}

	loop_setup();
	for (i = 0; i < num_runs; i++)
		run_once();
	loop_cleanup();

	for (i = 0; i < num_pipes * 2; i++)
		close(pipes[i]);
	free(pipes);

	return 0;
}

/**
 * Local Variables:
 *  indent-tabs-mode: t
 *  c-file-style: "linux"
 * End:
 */
