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

#include "uev.h"

typedef struct {
	int index;
} myarg_t;

static int num_pipes, num_active, num_writes, num_runs;
static int use_pipes, timers, count, writes, fired;
static myarg_t *args;
static int *pipes;
static uev_t *evio;
static uev_t *evto;

static void die(const char *what)
{
	perror(what);
	exit(1);
}

static void read_cb(uev_t *w, void *arg, int events)
{
	int idx, widx;
	u_char ch;
	myarg_t *m = arg;

	idx  = m->index;
	widx = idx + 1;
	if (timers && uev_timer_set(&evto[idx], 10000 + drand48() * 1000, 0))
		die("uev_timer_set");

	if (read(w->fd, &ch, sizeof(ch)) != sizeof(ch))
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

static void timer_cb(uev_t *w, void *arg, int events)
{
	/* nop */
}

static long usec(const struct timespec *from, const struct timespec *to)
{
	return (to->tv_sec - from->tv_sec) * 1000000L + (to->tv_nsec - from->tv_nsec) / 1000;
}

static void run_once(uev_ctx_t *ctx)
{
	struct timespec ta, ts, te;
	int *cp, i, space;

	clock_gettime(CLOCK_MONOTONIC, &ta);
	for (cp = pipes, i = 0; i < num_pipes; i++, cp += 2) {
		if (uev_io_set(&evio[i], cp[0], UEV_READ))
			die("uev_io_set");

		if (timers && uev_timer_set(&evto[i], 10000 + drand48() * 1000, 0))
			die("uev_timer_set");
	}

	uev_run(ctx, UEV_ONCE | UEV_NONBLOCK);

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
		uev_run(ctx, UEV_ONCE | UEV_NONBLOCK);
	} while (count != fired);
	clock_gettime(CLOCK_MONOTONIC, &te);

	printf("%8ld %8ld\n", usec(&ta, &te), usec(&ts, &te));
}

static int usage(int rc)
{
	fprintf(rc ? stderr : stdout,
		"Usage: bench [-hpt] [-a NUM] [-n NUM] [-r NUM] [-w NUM]\n"
		"\n"
		"Options:\n"
		"  -a NUM  Active descriptors, written to at the start, default: 1\n"
		"  -h      Show this help text\n"
		"  -n NUM  Number of descriptor pairs, default: 100\n"
		"  -p      Use pipes instead of socket pairs\n"
		"  -r NUM  Number of runs, default: 2\n"
		"  -t      Add a timer per descriptor, set again on every event\n"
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
	int *cp;
	uev_ctx_t ctx;

	num_pipes = 100;
	num_active = 1;
	num_writes = num_pipes;
	num_runs = 2;
	while ((c = getopt(argc, argv, ":a:hn:pr:tw:")) != -1) {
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

	args   = calloc(num_pipes, sizeof(myarg_t));
	evio   = calloc(num_pipes, sizeof(uev_t));
	evto   = calloc(num_pipes, sizeof(uev_t));
	pipes  = calloc(num_pipes * 2, sizeof(int));
	if (!args || !evio || !evto || !pipes)
		die("calloc");

	if (uev_init(&ctx))
		die("uev_init");

	for (cp = pipes, i = 0; i < num_pipes; i++, cp += 2) {
		if (timers && uev_timer_init(&ctx, &evto[i], timer_cb, NULL, 0, 0))
			die("uev_timer_init");
		args[i].index = i;

		if (use_pipes)
			rc = pipe2(cp, O_NONBLOCK);
		else
			rc = socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, cp);
		if (rc == -1)
			die(use_pipes ? "pipe2" : "socketpair");

		if (uev_io_init(&ctx, &evio[i], read_cb, &args[i], cp[0], UEV_READ))
			die("uev_io_init");
	}

	for (i = 0; i < num_runs; i++)
		run_once(&ctx);

	uev_exit(&ctx);
	for (i = 0; i < num_pipes * 2; i++)
		close(pipes[i]);
	free(pipes);
	free(evto);
	free(evio);
	free(args);

	return 0;
}

/**
 * Local Variables:
 *  indent-tabs-mode: t
 *  c-file-style: "linux"
 * End:
 */
