<div align="center">

<img src="doc/img/logo-tagline.svg" alt="µEv | Simple event loop for Linux" width="370">

[![License Badge][]][License] [![GitHub Status][]][GitHub] [![Docs Status][]][Docs] [![Coverity Status][]][Coverity Scan]

</div>

* [Introduction](#introduction)
* [API](doc/API.md)
  * [Event Loop](doc/API.md#event-loop)
  * [I/O Watchers](doc/API.md#io-watchers)
  * [Timer Watchers](doc/API.md#timer-watchers)
  * [Cron Watchers](doc/API.md#cron-watchers)
  * [Signal Watchers](doc/API.md#signal-watchers)
  * [Event Watchers](doc/API.md#event-watchers)
  * [Summary](doc/API.md#summary)
* [Using -luev](doc/API.md#using--luev)
* [Joystick Example](doc/API.md#joystick-example)
* [Performance](#performance)
* [Build & Install](#build--install)
* [Origin & References](#origin--references)

> [!WARNING]
> libuEv v3.0 breaks both the ABI and the API of v2.x.  Every program
> that uses libuEv must be rebuilt, and signal callbacks that read
> `w->siginfo` must call `uev_signal_info(w)`.  Some functions also
> behave differently, see the [ChangeLog][] for the full details.

Introduction
------------

[libuEv][] is a small event loop that wraps the Linux `epoll()` family
of APIs.  It is similar to the more established [libevent][], [libev][]
and the venerable [Xt(3)][] event loop.  The *µ* in the name refers to
both its limited feature set and the size impact of the library.

Linux APIs supported and wrapped for ease-of-use:

  - `epoll(2)`
  - `eventfd(2)`
  - `signalfd(2)`
  - `timerfd(2)`

The [API documentation](doc/API.md) is available as a separate document,
the full reference manual is at <https://troglobit.github.io/libuev/>


Example
-------

Notice how watcher conditions like `UEV_ERROR` must be handled by each
callback.  I/O watchers must also check for `UEV_HUP`.  Both errors are
usually fatal, libuEv makes sure to stop each watcher before a callback
runs, leaving it up to the callback to take appropriate action.

```C
/* Set up a timer watcher to call cb() every other second */
#include <stdio.h>
#include <uev/uev.h>

static void cb(uev_t *w, void *arg, int events)
{
        if (events & UEV_ERROR) {
            puts("Problem with timer, attempting to restart.");
            uev_timer_start(w);
            return;
        }

        puts("Every other second");
}

int main(void)
{
        uev_ctx_t ctx;
        uev_t timer;

        uev_init(&ctx);
        uev_timer_init(&ctx, &timer, cb, NULL, 2 * 1000, 2 * 1000);

        return uev_run(&ctx, 0);
}
```


Performance
-----------

The same benchmark built for libuEv, [libev][], and [libevent][], with
100 of the descriptors active.  First without timers, then with an idle
timer for every descriptor.  Lower is better.

![Benchmark without timers](doc/img/bench.png)

![Benchmark with a timer per descriptor](doc/img/bench-timers.png)

The setup, the numbers, and what it took to get there, are in the blog
post [libuEv 3.0: The road to performance][blog].  To run it yourself,
see <kbd>bench/compare.sh</kbd>.


Build & Install
---------------

libuEv uses the GNU configure and build system.  To try out the bundled
examples, use the `--enable-examples` switch to the `configure` script.
There is also a limited unit test suite that can be useful to learn how
the library works.

```sh
./configure
make -j5
make check
sudo make install-strip
sudo ldconfig
```

The resulting .so library is ~20 kiB.

To build from GIT sources; clone the repository and run the `autogen.sh`
script.  This requires GNU `automake`, `autoconf` and `libtool` to be
installed on your system.  (If you build from a released tarball you do
not need them.)


Origin & References
-------------------

[libuEv][] is developed and maintained by [Joachim Wiberg][] on GitHub.
It is primarily built for and developed on GNU/Linux systems, patches to
support the BSD [kqueue][] interface are most welcome.

Originally based on [LibUEvent][] by [Flemming Madsen][], uEv has since
evolved to support all of the Linux `epoll()` family APIs.  It is now
more similar to the excellent [libev][] by [Marc Lehmann][], with some
inspiration also from [picoev][] by [Oku Kazuho][].


[ChangeLog]:       https://github.com/troglobit/libuev/blob/master/ChangeLog.md
[License]:         https://en.wikipedia.org/wiki/MIT_License
[License Badge]:   https://img.shields.io/badge/License-MIT-teal.svg
[GitHub]:          https://github.com/troglobit/libuev/actions/workflows/build.yml/
[GitHub Status]:   https://github.com/troglobit/libuev/actions/workflows/build.yml/badge.svg
[Docs]:            https://troglobit.github.io/libuev/
[Docs Status]:     https://github.com/troglobit/libuev/actions/workflows/docs.yml/badge.svg
[Coverity Scan]:   https://scan.coverity.com/projects/3846
[Coverity Status]: https://scan.coverity.com/projects/3846/badge.svg
[libevent]:        https://libevent.org
[blog]:            https://troglobit.com/post/2026-12-27-libuev-3.0/
[Xt(3)]:           https://unix.com/man-page/All/3x/XtDispatchEvent
[LibUEvent]:       https://code.google.com/archive/p/libuevent/
[picoev]:          https://github.com/kazuho/picoev
[libev]:           https://software.schmorp.de/pkg/libev.html
[LibuEv]:          https://github.com/troglobit/libuev
[kqueue]:          https://github.com/mheily/libkqueue
[Oku Kazuho]:      https://github.com/kazuho
[Marc Lehmann]:    https://software.schmorp.de
[Joachim Wiberg]:  https://troglobit.com
[Flemming Madsen]: https://web.archive.org/web/20230930125132/http://www.madsensoft.dk/
