# Diagrams for bench/compare.sh, run from the directory with the data
#
#   gnuplot -e "timers=0; active='100 1000'; loops='uev ev'; writes=1000" plot.gp
#
# One row per number of active descriptors.  Left the whole run, with
# setting up the watchers, right the event loop alone.

name(loop)   = system("cat ".loop.".name")
data(loop,a) = sprintf("%s-a%s-t%d.dat", loop, a, timers)
what         = timers ? "with a timer per descriptor" : "no timers"
rows         = words(active)

set style data linespoints
set logscale xy
set grid
set key left top
set format x "%.0f"
set xlabel "Descriptor pairs"
set ylabel "Time (µs)"

do for [fmt in "png svg"] {
    if (fmt eq "png") {
	set terminal pngcairo size 1200,450*rows font "Sans,10"
    } else {
	set terminal svg size 1200,450*rows font "Sans,10" background "white"
    }
    set output sprintf("bench-t%d.%s", timers, fmt)

    set multiplot layout rows,2 title sprintf("%d writes, %s", writes, what)
    do for [a in active] {
	set title sprintf("%s active, whole run", a)
	plot for [l in loops] data(l, a) using 1:2 title name(l) lw 2 pt 7 ps 0.7

	set title sprintf("%s active, event loop only", a)
	plot for [l in loops] data(l, a) using 1:3 title name(l) lw 2 pt 7 ps 0.7
    }
    unset multiplot
    unset output
}
