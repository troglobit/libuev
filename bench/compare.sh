#!/bin/sh
# Compare libuEv with libev and libevent, and with an older libuEv
#
# Builds src/bench.c once per event loop, runs the same test on each
# for a growing number of descriptors, and plots the result.  The
# method is the one used for https://libev.schmorp.de/bench.html
#
# Needs the libev and libevent development files, and gnuplot for the
# diagrams.  An event loop that is not installed is skipped.
#
# Usage: bench/compare.sh [DIR]
#
# Data and diagrams end up in DIR, default: bench/results.  Settings,
# all from the environment:
#
#   SIZES    Number of descriptor pairs to test
#   ACTIVE   Number of active descriptors, one row of diagrams for each
#   WRITES   Writes passed on in each run
#   ROUNDS   Times to start each test, the lowest time counts
#   RUNS     Runs per start, the first is warm-up and never counts
#   CPU      Processor to run on, empty to let the kernel choose
#   OLD      Older libuEv to include, a git tag, empty for none
#   CC       Compiler
#   CFLAGS   Compiler flags

SIZES=${SIZES-"100 300 1000 3000 10000 30000 100000"}
ACTIVE=${ACTIVE-"100 1000"}
WRITES=${WRITES-1000}
ROUNDS=${ROUNDS-6}
RUNS=${RUNS-3}
CPU=${CPU-1}
OLD=${OLD-v2.4.1}
CC=${CC-cc}
CFLAGS=${CFLAGS-"-O2"}

top=$(cd "$(dirname "$0")/.." && pwd)
out=${1-$top/bench/results}
bin=$out/bin
sources="uev.c io.c timer.c cron.c signal.c event.c"
loops=""

mkdir -p "$bin" || exit 1
out=$(cd "$out" && pwd)
bin=$out/bin

build()
{
    name=$1
    shift
    if $CC $CFLAGS -D_GNU_SOURCE -o "$bin/$name" "$@" 2>"$bin/$name.log"; then
	loops="$loops $name"
	"$bin/$name" -v >"$out/$name.name"
	printf '%-10s %s\n' "$name" "$(cat "$out/$name.name")"
    else
	printf '%-10s skipped, see %s\n' "$name" "$bin/$name.log"
    fi
}

version=$(sed -n 's/^AC_INIT([^,]*, *\([^,]*\),.*/\1/p' "$top/configure.ac")
cd "$top/src" || exit 1
build uev -DPACKAGE_VERSION="\"$version\"" -I. bench.c $sources

if [ -n "$OLD" ] && git -C "$top" rev-parse -q --verify "$OLD^{commit}" >/dev/null 2>&1; then
    rm -rf "$bin/old"
    mkdir -p "$bin/old"
    git -C "$top" archive "$OLD" src | tar -x -C "$bin/old"
    cd "$bin/old/src" || exit 1
    # A copy, to get uev.h from the same directory as the old sources
    cp "$top/src/bench.c" bench.c
    build uev-old -DPACKAGE_VERSION="\"${OLD#v}\"" -I. bench.c $sources
fi

cd "$top/src" || exit 1
build ev    -DBENCH_LIBEV    bench.c -lev
build event -DBENCH_LIBEVENT bench.c -levent_core

if [ -n "$CPU" ] && command -v taskset >/dev/null; then
    pin="taskset -c $CPU"
else
    pin=""
fi

# Lowest time of each column, over all rounds, warm-up runs left out
lowest()
{
    round=0
    while [ $round -lt "$ROUNDS" ]; do
	$pin "$@" -r "$RUNS" | tail -n +2
	round=$((round + 1))
    done | awk '
	NR == 1 || $1 < total { total = $1 }
	NR == 1 || $2 < loop  { loop  = $2 }
	END                   { if (NR) print total, loop }'
}

for loop in $loops; do
    for timers in 0 1; do
	for active in $ACTIVE; do
	    dat=$out/$loop-a$active-t$timers.dat
	    opt=""
	    [ $timers -eq 1 ] && opt="-t"

	    echo "# $("$bin/$loop" -v), $active active, $WRITES writes, timers: $timers"  >"$dat"
	    echo "# descriptors  total (us)  loop (us)"                                  >>"$dat"
	    for size in $SIZES; do
		[ "$size" -lt "$active" ] && continue

		res=$(lowest "$bin/$loop" -n "$size" -a "$active" -w "$WRITES" $opt)
		if [ -z "$res" ]; then
		    echo "$loop: failed with $size descriptors, skipping" >&2
		    continue
		fi
		echo "$size $res" >>"$dat"
	    done
	    echo "$dat"
	done
    done
done

if ! command -v gnuplot >/dev/null; then
    echo "gnuplot not found, no diagrams"
    exit 0
fi

cd "$out" || exit 1
for timers in 0 1; do
    gnuplot -e "timers=$timers; active='$ACTIVE'; loops='$loops'; writes=$WRITES" "$top/bench/plot.gp" || exit 1
    echo "$out/bench-t$timers.png"
    echo "$out/bench-t$timers.svg"
done
