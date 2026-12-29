# scripts/bench/adapters/quake2.sh: the quake2 adapter of the bench harness.
#
# Builds a commit of this repository from an export, runs the engine over a
# demo with a case's settings, and reads the timings the engine prints: the
# timedemo line, the metal_stats lines (the renderer's totals at its close,
# each MetalFX scaler pass's GPU time) and the r_rt_stats 2 lines (each
# ray-traced pass's GPU time). The interface is in
# docs/plans/bench-harness.md ("Adapter interface"); the cases and the
# commands are in doc/100_renderpins.md ("Timings with bench.sh").
#
# Environment:
#   BENCH_Q2_BASEDIR  the directory that holds baseq2/: the owner's game
#                     data, read only, never committed. Default: PINS_BASEDIR
#   BENCH_Q2_BUILDS   the build cache: one export and build per inputs id,
#                     outside any repository, owned by this user and
#                     writable by no one else; never pruned (see
#                     doc/100_renderpins.md). make runs with the caller's
#                     build variables cleared (Q2_BUILD_ENV, every WITH_*).
#                     Default: <cache home>/<repository>-bench-builds
#   BENCH_Q2_JOBS     make -j for a build. Default: hw.ncpu, else 4
#   BENCH_Q2_LOGS     a directory, outside any repository, that keeps a copy
#                     of every run's engine log (text only: no frame, no
#                     trace). Default: unset, the logs go with the run
#   BENCH_Q2_DEMOS    a directory that holds the demos a case names with demo=
#                     that the game data lacks (anything but demo1.dm2 to
#                     demo3.dm2): the file is copied into baseq2/demos/
#                     beside the engine the run starts (release/, or
#                     Quake2.app/Contents/MacOS/ for bundle=1), and its
#                     sha256 is a pre. line.
#                     A demo that is named and not there refuses the case.
#                     Local files, never committed. Default: unset
#   BENCH_Q2_CAPS     a file of capability lines (physical-gpu=yes,
#                     raytracing=no, metalfx=yes, metalfx-temporal=yes,
#                     display-hz=60) read in place of the system probe, for
#                     the self-test and for a host the probe cannot read.
#                     What is still checked whatever the file says:
#                     physical-gpu against kern.hv_vmm_present at preflight
#                     (a VM, or a sysctl that fails, is not a physical GPU);
#                     raytracing, metalfx and metalfx-temporal against the
#                     engine's own support lines after each run, so one
#                     claimed here that the engine lacks fails the run. A
#                     display-hz requirement is refused with a file, since
#                     nothing else reads the display
#
# Its pre-warm workload (adapter_prewarm, for the core's prewarm=) is the
# case's own run with vsync=0 and seconds= cut to the time left.
#
# Every run records pre.metallib_target, the system version the renderer's
# shader library was compiled for, read from the library beside the engine
# that runs (q2_metallib_target). The Metal compiler picks the language by
# that version, and the bundle's is not release/'s (FIX356), so bench.sh
# compare says when the two sides of a comparison differ in it (FIX363).
#
# The case keys it reads:
#   targets      make targets, for example "client game ref_metal"
#   build_flags  make variables, NAME=value words, for example
#                METAL_FAST_MATH=no (part of the inputs id)
#   requires     capabilities, words: physical-gpu, raytracing, metalfx,
#                display-hz>=<n>. Read from the system (quake2-caps.m, which
#                asks Metal and the display what ref_metal asks) or
#                BENCH_Q2_CAPS; one the host lacks refuses the case with its
#                reason. metalfx in a case that runs the temporal scaler
#                (cvar.r_metalfx=2 or more) also requires the temporal
#                scaler's support. A run then checks the engine's own lines:
#                "Metal supportsRaytracing: yes" for raytracing, "MetalFX
#                supportsDevice: spatial yes" for metalfx, "temporal yes" on
#                that line for a temporal case
#   fallback     lines of the engine's log, or the starts of lines, with a |
#                and no blank between two: each says that something the case
#                asks for is not drawn, or is drawn another way, and the case
#                is for that (q2_judge_log); the log need not hold them
#   settings     words name=value, each at most once:
#     renderer=metal             required
#     size=<w>x<h>               required; r_mode -1 and the custom size
#     vsync=0|1                  required; r_vsync
#     seconds=<n>                required; the engine gets TERM n seconds
#                                after launch, and quits at its next frame.
#                                A timedemo it cuts short is refused, and
#                                so is a demo at pace=own that ends first
#     fullscreen=0|1             vid_fullscreen (0)
#     hidpi=0|1                  vid_highdpiaware (0)
#     bundle=0|1                 run the engine from the macOS app bundle
#                                (make macos-app, TASK247) instead of
#                                release/quake2, so that Game Mode can turn
#                                on in a fullscreen=1 case; the targets must
#                                include macos-app. The engine is started
#                                directly (not through open), so the run
#                                stays bounded and its output stays in the
#                                log. The run records pre.game_mode=on, off
#                                or unknown: what gamepolicyd logged between
#                                the launch and the end ("Game mode status is
#                                now on" or "Game mode is on"; off likewise;
#                                "paused" alone, none, or no log, is
#                                unknown). The log is always the system's:
#                                no variable replaces it
#                                (q2_gamepolicyd_log)
#     game_mode=0|1              1: a run whose pre.game_mode is not on is
#                                refused (0); needs bundle=1. macOS gives a
#                                game Game Mode only while it is full screen
#                                and in front (docs/runbook/TASK247.md quotes
#                                Apple), so it had the whole screen at some
#                                moment of the run, though not surely all
#                                through it. The engine's own lines do not
#                                show that: they say what it asked for and
#                                how much it drew. A pre-warm piece is not
#                                held to it
#     pace=timedemo|own          timedemo 1 or 0 (timedemo)
#     maxfps=<n>                 vid_maxfps
#     demo=<name>.dm2            what +demomap plays (demo1.dm2); one the game
#                                data lacks comes from BENCH_Q2_DEMOS
#     frames=<n>                 the demo's length: a run whose timedemo line
#                                says fewer is refused, since the engine
#                                prints that line too when it leaves the demo
#                                early (Quit in the menu, a dropped
#                                connection); needs pace=timedemo. More are
#                                taken: engines differ by one. A pre-warm
#                                piece is not asked
#     env.MTL_GPU_TIME=1         the engine runs with MTL_GPU_TIME set (the
#                                renderer prints each command buffer's GPU
#                                time), so it is in the case hash; the only
#                                environment variable a case may set, and
#                                one the caller may not set (preflight).
#                                Every frame then ends in a wait until the
#                                GPU has finished it, so a case with
#                                metric=fps, presented_rate or td_seconds is
#                                refused (TASK354)
#     scenario=<name>            the set lines of a pin scenario,
#                                scripts/pins/scenarios/<name>.cfg of the
#                                measured commit (part of the inputs id),
#                                before the adapter's own settings, so pace
#                                and the rest override it
#     seed=<n>                   pins_seed, a fixed PRNG seed from each map
#                                load; the engine takes it only beside a
#                                trace (pins_record), which is written into
#                                the run's scratch directory and removed
#                                after the run; no frame is captured
#     skip=<n>                   per-frame stat lines skipped at the start of
#                                a run, for each kind of line (0)
#     after_frame=<n>            only the r_rt_stats 2 lines of frames
#                                numbered above n (their "frame <f>:"), for a
#                                pass that does not run on every frame (0)
#     cvar.<name>=<value>        one more +set; not one the adapter sets, nor
#                                one that picks a directory or the game
#
# Metrics (metric.<name>), each when its lines are in the log:
#   fps, td_frames, td_seconds   the timedemo line ("<n> frames, <s>
#                                seconds: <f> fps")
#   frames, no_drawable, presented, skipped, failed
#                                the totals at the renderer's close (metal_stats);
#                                presented is frames less no_drawable
#   presented_rate, rate_window_s, rate_presented, held
#                                the presented frames a second over a window
#                                (metal_stats, TASK161: ref_metal's
#                                "metal_rate:" line), its length, the frames presented in
#                                it, and the frames over the run that found
#                                every present slot held; only with a window
#                                longer than 0 s (cvar.metal_rate_start is
#                                where it begins, seconds after the first
#                                frame, default 1)
#   scaler_ms, scaler_ms_p90, scaler_ms_n
#                                the MetalFX scaler's GPU time per timed view
#                                (metal_stats 2), past skip lines
#   rts_ms, rts_ms_p90, rts_ms_n, rts_traced_ms, rts_traced_ms_n
#                                the shadow pass's GPU time per frame
#                                (r_rt_stats 2) in the window; _traced only
#                                the frames that traced a ray
#   rtao_ms, rtao_ms_p90, rtao_ms_n
#                                the AO pass's GPU time per frame
#   gpu_frame_ms, _p90, _p95, _n the GPU time of a frame (env.MTL_GPU_TIME=1):
#                                the sum of the "ref_metal: gpu_ms" lines up
#                                to and including each one that ends in
#                                "frame" (a frame split around the MetalFX
#                                scaler under metal_stats 2 is several
#                                lines), for the frames past skip= and
#                                before the timedemo line: the engine keeps
#                                drawing after the demo ends, and those
#                                frames are not the demo's. p95 is nearest
#                                rank, as p90 is
#   gpu_frame_ms_lit, gpu_frame_ms_unlit (each with _p90, _p95, _n)
#                                (TASK265) the same frames split by whether the
#                                shadow pass ran on them: a frame is lit when
#                                an "rt shadows: frame" line comes after its
#                                last gpu_ms line and before the next frame's
#                                (the pass's line is printed during the next
#                                frame, FIX235), only with r_rt_stats 2 and a
#                                shadow line in the log; a line after the
#                                timedemo line names no counted frame
#   rtdt_ms, rtmodels_ms, rtwater_ms (each with _p90, _p95, _n)
#                                the GPU time per frame of RT7's temporal
#                                pass ("rt direct temporal"), of the
#                                RT-primary model pass ("rt models") and of
#                                the water pass ("rt water"), past skip=
#                                lines and after_frame= frames (r_rt_stats 2)
#   fullscreen, drawable_w, drawable_h
#                                the window the engine made: vid_fullscreen
#                                of its last "Setting mode" line (0 after the
#                                renderer's own fall back to a window, still
#                                1 after the client's) and its last
#                                "Drawable size" line. A case with
#                                fullscreen=1 whose mode line does not say 1,
#                                or whose drawable is smaller than size=, is
#                                refused (the run fails), not measured in a
#                                window
#   stage_shadows, stage_ao      1 when the last path line of the effect
#                                says the render stage ("rt shadows: render
#                                stage"), 0 for the compute dispatch; none
#                                without such a line (r_rt_stage)
# The engine prints no time per frame, so the counting window of the pass
# times is in frames (skip, after_frame); the presented rate has its window
# of seconds in the engine (metal_rate_start).
#
# Every value handed to the engine holds only A-Z a-z 0-9 _ . / - (the
# engine re-joins its command line unquoted), as scripts/pins.sh requires.

# q2_say <message...>: one line on standard error.
q2_say() {
	printf 'bench: quake2: %s\n' "$*" >&2
}

# q2_word <name>: the value of <name>= in the case's settings, empty if unset.
q2_word() {
	bench_case_get settings | tr ' ' '\n' | awk -v k="$1=" '!n && index($0, k) == 1 { print substr($0, length(k) + 1); n = 1 }'
}

# q2_has <text> <words>: whether <text> holds <words>. No pipe: printf into a
# grep -q that leaves early reports a broken pipe (bench_kv, FIX441).
q2_has() {
	case $1 in *"$2"*) return 0 ;; esac
	return 1
}

# q2_safe <text>: only A-Z a-z 0-9 _ . / -, not empty, no "..".
q2_safe() {
	case $1 in
	'' | *[!A-Za-z0-9_./-]* | *..*) return 1 ;;
	esac
	return 0
}

# q2_value_ok <text>: a cvar value: A-Z a-z 0-9 _ . -, no "..", and one that
# starts with "-" is a number.
q2_value_ok() {
	case $1 in
	'' | *[!A-Za-z0-9_.-]* | *..*) return 1 ;;
	-*) printf '%s\n' "$1" | grep -E -q '^-([0-9]+\.?[0-9]*|\.[0-9]+)$' ;;
	esac
}

# q2_cvar_ok <name>: a cvar name the case may set: [a-z0-9_]+, not one the
# adapter sets itself, and not one that picks a directory or the game.
q2_cvar_ok() {
	case $1 in
	'' | *[!a-z0-9_]*) return 1 ;;
	pins_* | vid_renderer | vid_fullscreen | r_mode | r_customwidth | r_customheight | s_initsound) return 1 ;;
	vid_highdpiaware | r_vsync | timedemo | vid_maxfps) return 1 ;;
	basedir | cddir | game | datadir | cfgdir) return 1 ;;
	esac
	return 0
}

# q2_uint_in <text> <lo> <hi>: digits, from <lo> to <hi>.
q2_uint_in() {
	bench_is_uint "$1" || return 1
	[ "${#1}" -le 9 ] && [ "$1" -ge "$2" ] && [ "$1" -le "$3" ]
}

# q2_check_settings: every word of settings is known and valid, none twice,
# and the required ones are there. Says each fault; 1 when there is one.
q2_check_settings() {
	_qs_bad=0
	_qs_seen=' '
	set -f
	# shellcheck disable=SC2046 # the settings are words; globbing is off
	set -- $(bench_case_get settings)
	set +f
	for _qs_w in "$@"; do
		case $_qs_w in
		?*=*) ;;
		*)
			q2_say "a setting is name=value: $_qs_w"
			_qs_bad=1
			continue
			;;
		esac
		_qs_n=${_qs_w%%=*}
		_qs_v=${_qs_w#*=}
		case $_qs_seen in
		*" $_qs_n "*)
			q2_say "the setting $_qs_n is given twice"
			_qs_bad=1
			continue
			;;
		esac
		_qs_seen="$_qs_seen$_qs_n "
		_qs_ok=1
		case $_qs_n in
		renderer) case $_qs_v in metal) ;; *) _qs_ok=0 ;; esac ;;
		size) printf '%s\n' "$_qs_v" | grep -E -q '^[1-9][0-9]{1,4}x[1-9][0-9]{1,4}$' || _qs_ok=0 ;;
		vsync | fullscreen | hidpi | bundle | game_mode) case $_qs_v in 0 | 1) ;; *) _qs_ok=0 ;; esac ;;
		pace) case $_qs_v in timedemo | own) ;; *) _qs_ok=0 ;; esac ;;
		seconds) q2_uint_in "$_qs_v" 1 3600 || _qs_ok=0 ;;
		maxfps) q2_uint_in "$_qs_v" 1 100000 || _qs_ok=0 ;;
		env.MTL_GPU_TIME) [ "$_qs_v" = 1 ] || _qs_ok=0 ;;
		frames) q2_uint_in "$_qs_v" 1 1000000 || _qs_ok=0 ;;
		skip | after_frame) q2_uint_in "$_qs_v" 0 1000000 || _qs_ok=0 ;;
		seed) printf '%s\n' "$_qs_v" | grep -E -q '^(0|[1-9][0-9]{0,8})$' || _qs_ok=0 ;;
		demo) printf '%s\n' "$_qs_v" | grep -E -q '^[A-Za-z0-9_][A-Za-z0-9_.-]*\.dm2$' && q2_safe "$_qs_v" || _qs_ok=0 ;;
		scenario) printf '%s\n' "$_qs_v" | grep -E -q '^[a-z0-9_][a-z0-9_-]*$' || _qs_ok=0 ;;
		cvar.*) q2_cvar_ok "${_qs_n#cvar.}" && q2_value_ok "$_qs_v" || _qs_ok=0 ;;
		*)
			q2_say "unknown setting $_qs_n"
			_qs_bad=1
			continue
			;;
		esac
		if [ "$_qs_ok" -eq 0 ]; then
			q2_say "the setting $_qs_n has a value it does not take: $_qs_v"
			_qs_bad=1
		fi
	done
	for _qs_n in renderer size vsync seconds; do
		case $_qs_seen in
		*" $_qs_n "*) ;;
		*)
			q2_say "the settings have no $_qs_n"
			_qs_bad=1
			;;
		esac
	done
	if [ "$(q2_word game_mode)" = 1 ] && [ "$(q2_word bundle)" != 1 ]; then
		q2_say "game_mode=1 needs bundle=1: only a run of the app bundle records pre.game_mode"
		_qs_bad=1
	fi
	if [ -n "$(q2_word frames)" ] && [ "$(q2_word pace)" = own ]; then
		q2_say "frames= needs pace=timedemo: no other run prints the timedemo line"
		_qs_bad=1
	fi
	_qs_m=$(bench_case_get metric)
	case $(q2_word env.MTL_GPU_TIME).$_qs_m in
	1.fps | 1.presented_rate | 1.td_seconds)
		q2_say "env.MTL_GPU_TIME=1 makes every frame wait until the GPU has finished it, so metric=$_qs_m would not be that of the same run without it: leave it out, or measure gpu_frame_ms"
		_qs_bad=1
		;;
	esac
	_qs_s=$(q2_word seconds)
	if [ "$_qs_bad" -eq 0 ] && [ "$(bench_case_wall)" -lt $((_qs_s + 20)) ]; then
		q2_say "the case's wall ($(bench_case_wall) s) leaves less than 20 s past seconds=$_qs_s for the engine to quit"
		_qs_bad=1
	fi
	return "$_qs_bad"
}

# q2_physical <kern.hv_vmm_present> <gpu>: physical-gpu=yes only for 0 (no
# hypervisor) and a GPU that answered yes; no for a VM or no GPU; unknown
# for anything else (a sysctl that failed, an answer that is not 0 or 1).
q2_physical() {
	case $1.$2 in
	0.yes) echo physical-gpu=yes ;;
	1.* | *.no) echo physical-gpu=no ;;
	*) echo physical-gpu=unknown ;;
	esac
}

# q2_caps: the capability lines: BENCH_Q2_CAPS, or the system probe
# (quake2-caps.m, built with the host's cc into the temporary directory).
# Prints physical-gpu, raytracing, metalfx, metalfx-temporal and display-hz
# lines (yes, no, a number or unknown) and a caps= line saying which source
# answered. physical-gpu is always checked against kern.hv_vmm_present,
# whatever the file says, so a file cannot make a VM pass. Run it in the
# main shell: the build and the probe run under bench_bounded.
q2_caps() {
	_qc_vm=$(sysctl -n kern.hv_vmm_present 2> /dev/null) || _qc_vm=
	if [ -n "${BENCH_Q2_CAPS:-}" ]; then
		[ -f "$BENCH_Q2_CAPS" ] || {
			q2_say "BENCH_Q2_CAPS names no file"
			return 1
		}
		q2_physical "$_qc_vm" "$(bench_file_kv "$BENCH_Q2_CAPS" physical-gpu)"
		for _qc_k in raytracing metalfx metalfx-temporal display-hz; do
			_qc_v=$(bench_file_kv "$BENCH_Q2_CAPS" "$_qc_k")
			printf '%s=%s\n' "$_qc_k" "${_qc_v:-unknown}"
		done
		echo caps=file
		return 0
	fi
	_qc_p=${BENCH_TMP:?}/quake2-caps
	_qc_st=0
	bench_bounded 120 cc -fobjc-arc -O1 -o "$_qc_p" "$BENCH_ROOT/adapters/quake2-caps.m" \
		-framework Foundation -framework Metal -framework MetalFX -framework CoreGraphics \
		> "${BENCH_TMP:?}/quake2-caps.cc" 2>&1 || _qc_st=$?
	: > "${BENCH_TMP:?}/quake2-caps.out"
	if [ "$_qc_st" -eq 0 ]; then
		bench_bounded 30 "$_qc_p" > "${BENCH_TMP:?}/quake2-caps.out" 2> /dev/null || _qc_st=$?
	fi
	_qc_o=${BENCH_TMP:?}/quake2-caps.out
	q2_physical "$_qc_vm" "$(bench_file_kv "$_qc_o" gpu)"
	for _qc_k in raytracing metalfx metalfx-temporal display-hz; do
		_qc_v=$(bench_file_kv "$_qc_o" "$_qc_k")
		printf '%s=%s\n' "$_qc_k" "${_qc_v:-unknown}"
	done
	if [ "$_qc_st" -eq 0 ]; then echo caps=probe; else echo caps=sysctl; fi
}

# q2_temporal: the case's settings run a temporal MetalFX scaler
# (cvar.r_metalfx of 2 or more: 2 is the temporal scaler, 3 the denoised
# one, which runs as 2 until a ray-traced effect exists).
q2_temporal() {
	_qt_v=$(q2_word cvar.r_metalfx)
	[ -n "$_qt_v" ] && awk -v v="$_qt_v" 'BEGIN { exit !(v + 0 >= 2) }'
}

# q2_check_requires <caps file>: every word of requires is met by the
# capability lines in <caps file>; prints pre.<capability>=<value> for
# each, and says each one the host lacks, with what it has. metalfx in a
# case that runs the temporal scaler (q2_temporal) also requires
# metalfx-temporal, since the engine would quietly fall back to the spatial
# scaler. display-hz is refused when the lines come from a capabilities
# file (caps=file): only the system probe reads the display.
q2_check_requires() {
	_qq_bad=0
	_qq_caps=$1
	set -f
	# shellcheck disable=SC2046 # the requirements are words; globbing is off
	set -- $(bench_case_get requires)
	set +f
	for _qq_r in "$@"; do
		case $_qq_r in
		physical-gpu | raytracing | metalfx)
			_qq_v=$(bench_file_kv "${_qq_caps:?}" "$_qq_r")
			printf 'pre.%s=%s\n' "$_qq_r" "${_qq_v:-unknown}"
			if [ "$_qq_v" != yes ]; then
				q2_say "the case requires $_qq_r, and this host has ${_qq_v:-unknown}"
				_qq_bad=1
			fi
			if [ "$_qq_r" = metalfx ] && q2_temporal; then
				_qq_v=$(bench_file_kv "${_qq_caps:?}" metalfx-temporal)
				printf 'pre.metalfx-temporal=%s\n' "${_qq_v:-unknown}"
				if [ "$_qq_v" != yes ]; then
					q2_say "the case runs the temporal scaler (r_metalfx $(q2_word cvar.r_metalfx)), so it requires metalfx-temporal, and this host has ${_qq_v:-unknown}"
					_qq_bad=1
				fi
			fi
			;;
		display-hz\>=*)
			_qq_n=${_qq_r#display-hz>=}
			_qq_v=$(bench_file_kv "${_qq_caps:?}" display-hz)
			printf 'pre.display-hz=%s\n' "${_qq_v:-unknown}"
			if ! q2_uint_in "$_qq_n" 1 1000; then
				q2_say "display-hz>= takes a whole number of hertz: $_qq_r"
				_qq_bad=1
			elif [ "$(bench_file_kv "${_qq_caps:?}" caps)" = file ]; then
				q2_say "the case requires a display of at least $_qq_n Hz, which a capabilities file cannot vouch for; unset BENCH_Q2_CAPS so the system probe reads the display"
				_qq_bad=1
			elif ! q2_uint_in "${_qq_v:-x}" 0 100000; then
				q2_say "the case requires a display of at least $_qq_n Hz, and this host's refresh rate is ${_qq_v:-unknown}"
				_qq_bad=1
			elif [ "$_qq_v" -lt "$_qq_n" ]; then
				q2_say "the case requires a display of at least $_qq_n Hz, and this host's runs at $_qq_v Hz"
				_qq_bad=1
			fi
			;;
		*)
			q2_say "unknown requirement $_qq_r (physical-gpu, raytracing, metalfx, display-hz>=<n>)"
			_qq_bad=1
			;;
		esac
	done
	return "$_qq_bad"
}

# q2_basedir: the game data directory, checked: absolute, safe for the
# engine's command line, holding baseq2/.
q2_basedir() {
	_qd=${BENCH_Q2_BASEDIR:-${PINS_BASEDIR:-}}
	if [ -z "$_qd" ]; then
		q2_say "BENCH_Q2_BASEDIR (or PINS_BASEDIR) names no game data directory"
		return 1
	fi
	case $_qd in
	/*) ;;
	*)
		q2_say "BENCH_Q2_BASEDIR must be an absolute path"
		return 1
		;;
	esac
	if ! q2_safe "$_qd"; then
		q2_say "BENCH_Q2_BASEDIR may hold only A-Z a-z 0-9 _ . / - (the engine re-joins its command line)"
		return 1
	fi
	if [ ! -d "$_qd/baseq2" ]; then
		q2_say "BENCH_Q2_BASEDIR holds no baseq2/"
		return 1
	fi
	printf '%s\n' "$_qd"
}

# q2_quiet: the screen is unlocked and no quake2 is running; says which is
# not so. Prints pre.screen and pre.engines lines. It fails closed: the
# screen reads as unlocked only when ioreg exits 0 and lists the registry's
# root node; no other quake2 only when pgrep exits 1 (no match). A tool
# that is missing, fails or answers anything else is pre.<line>=unknown and
# a refusal, never a pass.
q2_quiet() {
	_qz_bad=0
	if ! command -v ioreg > /dev/null 2>&1; then
		q2_say "cannot tell whether the screen is locked (no ioreg)"
		echo pre.screen=unknown
		_qz_bad=1
	else
		_qz_st=0
		_qz_o=$(ioreg -n Root -d1 2> /dev/null) || _qz_st=$?
		if [ "$_qz_st" -ne 0 ] || ! q2_has "$_qz_o" '+-o Root'; then
			q2_say "cannot tell whether the screen is locked (ioreg exited $_qz_st without listing the registry root)"
			echo pre.screen=unknown
			_qz_bad=1
		elif q2_has "$_qz_o" CGSSessionScreenIsLocked; then
			q2_say "the screen is locked"
			echo pre.screen=locked
			_qz_bad=1
		else
			echo pre.screen=unlocked
		fi
	fi
	if ! command -v pgrep > /dev/null 2>&1; then
		q2_say "cannot tell whether another quake2 runs (no pgrep)"
		echo pre.engines=unknown
		_qz_bad=1
	else
		_qz_st=0
		_qz_p=$(pgrep -x quake2 2> /dev/null) || _qz_st=$?
		if [ "$_qz_st" -eq 1 ]; then
			echo pre.engines=0
		elif [ "$_qz_st" -eq 0 ] && [ -n "$_qz_p" ]; then
			q2_say "another quake2 is running (pid $(printf '%s\n' "$_qz_p" | paste -s -d , -)); wait for it, never stop it"
			printf 'pre.engines=%s\n' "$(printf '%s\n' "$_qz_p" | awk 'END { print NR }')"
			_qz_bad=1
		else
			q2_say "cannot tell whether another quake2 runs (pgrep exited $_qz_st)"
			echo pre.engines=unknown
			_qz_bad=1
		fi
	fi
	return "$_qz_bad"
}

# q2_demo_src: the file a case's demo= names in BENCH_Q2_DEMOS; prints its
# path. Nothing for a demo the game data has (none named, or demo1.dm2 to
# demo3.dm2). Says why and fails for a demo that is named and not there:
# a missing demo is a refusal, never a quiet fall back to another demo.
q2_demo_src() {
	_qy=$(q2_word demo)
	case $_qy in
	'' | demo1.dm2 | demo2.dm2 | demo3.dm2) return 0 ;;
	esac
	if [ -z "${BENCH_Q2_DEMOS:-}" ]; then
		q2_say "the case plays $_qy, which the game data lacks, and BENCH_Q2_DEMOS names no directory"
		return 1
	fi
	case $BENCH_Q2_DEMOS in
	/*) ;;
	*)
		q2_say "BENCH_Q2_DEMOS must be an absolute path"
		return 1
		;;
	esac
	if [ ! -f "$BENCH_Q2_DEMOS/$_qy" ]; then
		q2_say "the case plays $_qy, and BENCH_Q2_DEMOS holds no such file"
		return 1
	fi
	printf '%s/%s\n' "$BENCH_Q2_DEMOS" "$_qy"
}

adapter_inputs_paths() {
	printf '%s\n' Makefile src third_party
	git ls-tree --name-only "$1" 2> /dev/null | grep -E '^[A-Za-z0-9._-]+\.make$' || true
	_qi_s=$(q2_word scenario)
	case $_qi_s in
	'' | *[!a-z0-9_-]* | -*) ;;
	*) printf 'scripts/pins/scenarios/%s.cfg\n' "$_qi_s" ;;
	esac
}

adapter_preflight() {
	_qp_bad=0
	q2_check_settings || _qp_bad=1
	_qp_caps=${BENCH_TMP:?}/quake2-caps.lines
	q2_caps > "$_qp_caps" || return 1
	printf 'pre.caps=%s\n' "$(bench_file_kv "$_qp_caps" caps)"
	q2_check_requires "$_qp_caps" || _qp_bad=1
	if [ -n "${MTL_DEBUG_LAYER:-}" ] && [ "$MTL_DEBUG_LAYER" != 0 ]; then
		q2_say "MTL_DEBUG_LAYER is set: a timing is made without the Metal validation layer"
		_qp_bad=1
	fi
	echo pre.metal_debug_layer=off
	# the engine prints a line for each command buffer when MTL_GPU_TIME is
	# set at all (whatever its value), and the aid idles the GPU between
	# frames: a case asks for it with env.MTL_GPU_TIME=1, so it is in the
	# case's hash, and a caller's own is refused
	if [ -n "${MTL_GPU_TIME+x}" ]; then
		q2_say "MTL_GPU_TIME is set: a case asks for it with env.MTL_GPU_TIME=1, so that it is in the case's hash"
		_qp_bad=1
	fi
	if [ "$(q2_word env.MTL_GPU_TIME)" = 1 ]; then echo pre.mtl_gpu_time=on; else echo pre.mtl_gpu_time=off; fi
	if q2_basedir > /dev/null; then echo pre.basedir=ok; else _qp_bad=1; fi
	_qp_demo=$(q2_demo_src) || _qp_bad=1
	if [ -n "$_qp_demo" ]; then
		_qp_h=$(shasum -a 256 < "$_qp_demo" 2> /dev/null | awk '{ print $1 }')
		case $_qp_h in
		*[!0-9a-f]* | '') _qp_h=unknown ;;
		esac
		printf 'pre.demo=%s\npre.demo_sha256=%s\n' "$(q2_word demo)" "$_qp_h"
		[ "$_qp_h" != unknown ] || {
			q2_say "cannot hash the demo"
			_qp_bad=1
		}
	fi
	[ "$_qp_bad" -eq 0 ] || return 1
	q2_quiet || return 1
	printf 'pre.renderer=%s\n' "$(q2_word renderer)"
}

# q2_private_dir <dir> <what>: <dir> (symbolic links followed) is a
# directory owned by this user and writable by no group and no other user,
# so no one else can plant an export or a Makefile in it. The message names
# <what>, never the path.
q2_private_dir() {
	_qo_w=$2
	_qo_l=$(ls -ldLn "$1" 2> /dev/null) || _qo_l=
	_qo_u=$(id -u 2> /dev/null) || _qo_u=
	set -f
	# shellcheck disable=SC2086 # the fields of one ls line; globbing is off
	set -- $_qo_l
	set +f
	case ${1:-}.${3:-} in
	d*.?*) ;;
	*)
		q2_say "cannot read the owner and mode of $_qo_w"
		return 1
		;;
	esac
	if [ -z "$_qo_u" ] || [ "$3" != "$_qo_u" ]; then
		q2_say "$_qo_w is not owned by this user; point it at a directory of your own"
		return 1
	fi
	case $1 in
	?????w* | ????????w*)
		q2_say "$_qo_w is writable by its group or by other users; make it private (chmod go-w) or point it elsewhere"
		return 1
		;;
	esac
}

# q2_builds: the build cache directory, made, outside any repository, owned
# by this user and writable by no one else (q2_private_dir). Run it in
# $(...): the outside-repository guard exits on a refusal, and the caller
# returns on any failure.
q2_builds() {
	if [ -n "${BENCH_Q2_BUILDS:-}" ]; then
		_qu=$BENCH_Q2_BUILDS
	else
		_qu=$(bench_cache_home) || {
			q2_say "no cache home for the build cache (set BENCH_Q2_BUILDS)"
			return 1
		}
		_qu=$_qu/$(bench_repo_name)-bench-builds
	fi
	bench_outside_repo "$_qu" "the build cache (BENCH_Q2_BUILDS)"
	(umask 077 && mkdir -p "$_qu") || {
		q2_say "cannot make the build cache"
		return 1
	}
	q2_private_dir "$_qu" "the build cache (BENCH_Q2_BUILDS)" || return 1
	printf '%s\n' "$_qu"
}

# The caller's variables that change what make builds, cleared for every
# build (with every WITH_*), so a cached build depends on the commit, the
# case's targets and build_flags (passed on make's command line) and the
# host, never on who ran it: the compiler and its flags, the Makefile's own
# switches, and make's flags from a parent make.
Q2_BUILD_ENV='CC CFLAGS CPPFLAGS LDFLAGS LDLIBS INCLUDE DEBUG ASAN UBSAN COVERAGE WERR
METAL_SHADERS NO_SDL_GYRO PKG_CONFIG STATIC_MODULES STATIC_RENDERER STATIC_ROOT
YQ2_ARCH YQ2_OSTYPE MINGW_CHOST SOURCE_DATE_EPOCH MACOS_BUNDLE_ID MACOS_MIN
MAKEFLAGS MFLAGS GNUMAKEFLAGS MAKEFILES MAKELEVEL MAKEOVERRIDES'

adapter_build() {
	_qb_c=$1
	_qb_d=$2
	shift 2
	[ "$#" -gt 0 ] || {
		q2_say "the case names no make target"
		return 1
	}
	for _qb_t in "$@"; do
		case $_qb_t in
		'' | -* | *[!A-Za-z0-9_.-]*)
			q2_say "a make target is A-Z a-z 0-9 _ . -: $_qb_t"
			return 1
			;;
		esac
	done
	_qb_f=$(bench_case_get build_flags)
	set -f
	for _qb_w in $_qb_f; do
		printf '%s\n' "$_qb_w" | grep -E -q '^[A-Z][A-Z0-9_]*=[A-Za-z0-9_.-]*$' || {
			set +f
			q2_say "a build flag is NAME=value: $_qb_w"
			return 1
		}
	done
	set +f
	printf '%s\n' "$BENCH_INPUTS" | grep -E -q '^i-[0-9a-f]{12}$' || {
		q2_say "no inputs id for the build"
		return 1
	}
	_qb_cache=$(q2_builds) || return 1
	[ -n "$_qb_cache" ] || return 1
	_qb_e=$_qb_cache/$BENCH_INPUTS
	if [ ! -f "$_qb_e/exported" ]; then
		rm -rf "${_qb_e:?}"
		mkdir -p "$_qb_e/tree" || return 1
		git archive --format=tar "$_qb_c" > "$_qb_e/tree.tar" || {
			q2_say "git archive failed"
			return 1
		}
		(cd "$_qb_e/tree" && tar -xf ../tree.tar) || {
			q2_say "the export could not be unpacked"
			return 1
		}
		rm -f "$_qb_e/tree.tar"
		printf 'commit=%s\n' "$_qb_c" > "$_qb_e/exported"
	fi
	_qb_j=${BENCH_Q2_JOBS:-$(sysctl -n hw.ncpu 2> /dev/null || echo 4)}
	bench_is_uint "$_qb_j" || _qb_j=4
	q2_say "make -j$_qb_j $_qb_f $* (build cache $BENCH_INPUTS)"
	# env -u for each of Q2_BUILD_ENV and every WITH_* of the environment
	# (names only, [A-Z0-9_]; a stray line of a multi-line value at worst
	# names a variable that is not set)
	_qb_u=
	set -f
	for _qb_v in $Q2_BUILD_ENV $(env | sed -n 's/^\(WITH_[A-Za-z0-9_]*\)=.*/\1/p'); do
		_qb_u="$_qb_u -u $_qb_v"
	done
	_qb_st=0
	# shellcheck disable=SC2086 # the names and flags are checked words; globbing is off
	bench_bounded 3600 env $_qb_u make -C "$_qb_e/tree" -j"$_qb_j" $_qb_f "$@" > "$_qb_e/build.log" 2>&1 || _qb_st=$?
	set +f
	if [ "$_qb_st" -ne 0 ]; then
		tail -n 20 "$_qb_e/build.log" >&2
		q2_say "the build failed (status $_qb_st)"
		return 1
	fi
	rm -rf "${_qb_d:?}/release" "${_qb_d:?}/Quake2.app"
	cp -R "$_qb_e/tree/release" "$_qb_d/release" || return 1
	if [ "$(q2_word bundle)" = 1 ]; then
		# the bundle's name since TASK394, and the one of an older revision
		_qb_a="$_qb_e/tree/build/release/Portmanbeau Quake II.app"
		[ -d "$_qb_a" ] || _qb_a=$_qb_e/tree/build/release/Quake2.app
		[ -d "$_qb_a" ] || {
			q2_say "bundle=1, and the build made no build/release/Portmanbeau Quake II.app (the targets need macos-app)"
			return 1
		}
		cp -R "$_qb_a" "$_qb_d/Quake2.app" || return 1
	fi
	# a commit whose Metal renderer has effects on by default that the ones before it lack (TASK382): the run turns them off
	rm -f "${_qb_d:?}/original-look"
	if git show "$_qb_c:src/client/refresh/metal/rm_main.c" 2> /dev/null | grep -F '"r_water_ripple", "1"' > /dev/null; then
		: > "$_qb_d/original-look"
	fi
	_qb_s=$(q2_word scenario)
	if [ -n "$_qb_s" ]; then
		git show "$_qb_c:scripts/pins/scenarios/$_qb_s.cfg" > "$_qb_d/scenario.cfg" 2> /dev/null || {
			q2_say "the commit has no pin scenario $_qb_s"
			return 1
		}
	fi
}

# The run goes through bench_bounded alone (FIX122): the engine leads its
# process group, which gets TERM after the case's seconds= (it quits at its
# next frame, and its teardown prints the totals; BENCH_BOUNDED_QUIT, which
# says "bench: quake2: TERM after <n> s" in the log), and the whole group is
# stopped past the case's wall time.

# q2_scenario_args <file>: appends the cvars of a pin scenario to the global
# Q2_ARGS list file ("+set", the cvar, the value: one argument a line).
# The scenario is read by "scripts/pins.sh scenario-args", the one reader
# of the format (FIX122; this adapter keeps no list of its own): a scenario
# it refuses, or one it cannot read because it cannot be run, is refused
# here with its reason, and so is a line of its output that is not
# "<cvar> <value>". The adapter adds one restriction: a value holds only
# A-Z a-z 0-9 _ . - (pins.sh also takes "/").
q2_scenario_args() {
	_qa_out=${BENCH_TMP:?}/quake2-scenario-sets
	_qa_err=${BENCH_TMP:?}/quake2-scenario-refusal
	if ! /bin/bash "${BENCH_ROOT:?}/../pins.sh" scenario-args "$1" > "$_qa_out" 2> "$_qa_err"; then
		q2_say "the scenario is refused by scripts/pins.sh scenario-args: $(sed -n '$p' "$_qa_err" 2> /dev/null)"
		return 1
	fi
	if [ -s "$_qa_out" ] && [ -n "$(tail -c 1 "$_qa_out")" ]; then
		q2_say "scripts/pins.sh scenario-args gave a last line with no newline (cut short)"
		return 1
	fi
	while IFS= read -r _qa_l; do
		case $_qa_l in
		*' '*' '* | ' '* | *' ') _qa_k= ;;
		*' '*) _qa_k=${_qa_l%% *} _qa_v=${_qa_l#* } ;;
		*) _qa_k= ;;
		esac
		case $_qa_k in
		'' | *[!a-z0-9_]*)
			q2_say "scripts/pins.sh scenario-args gave a line that is not '<cvar> <value>': $_qa_l"
			return 1
			;;
		esac
		case $_qa_v in
		'' | *[!A-Za-z0-9_.-]*)
			q2_say "the scenario sets $_qa_k to a value the engine cannot take: $_qa_v"
			return 1
			;;
		esac
		printf '+set\n%s\n%s\n' "$_qa_k" "$_qa_v" >> "${Q2_ARGS:?}"
	done < "$_qa_out"
}

# q2_judge_log <log> <build dir>: "scripts/pins.sh judge-log", the one judge of
# a pin's log and its one table of fall backs, accepts the log (FIX372). The
# scenario is the measured commit's, so its log-line is of that engine; an
# empty one stands for none. Only status 0 with the line that says so is a
# pass: a judge that is missing, fails or is cut short refuses the run.
q2_judge_log() {
	_qj_s=$2/scenario.cfg
	if [ -z "$(q2_word scenario)" ]; then
		_qj_s=${BENCH_TMP:?}/no-scenario.cfg
		: > "$_qj_s"
	fi
	_qj_l=$1
	_qj_IFS=$IFS
	set -f
	IFS='|'
	# shellcheck disable=SC2046 # the case's lines; globbing is off
	set -- $(bench_case_get fallback)
	IFS=$_qj_IFS
	set +f
	_qj_st=0
	_qj_o=$(/bin/bash "${BENCH_ROOT:?}/../pins.sh" judge-log "$_qj_s" "$_qj_l" "$@" 2> "${BENCH_TMP:?}/quake2-judge") || _qj_st=$?
	case "$_qj_st $_qj_o" in
	'0 pins: the log is accepted') return 0 ;;
	'3 pins: '?*) q2_say "the run is refused (fallback= of the case names a line it may hold): ${_qj_o#pins: }" ;;
	*) q2_say "scripts/pins.sh judge-log did not judge the log (status $_qj_st), so the run is refused: $(sed -n '$p' "${BENCH_TMP:?}/quake2-judge")" ;;
	esac
	return 1
}

# q2_timing_refusals: the GPU lines of the Metal renderer that a timed run
# must not hold (FIX384), each as the fixed part before its number: the rows of
# fallback_may that say refuse, from "scripts/pins.sh timing-refusals", the one
# table of them (FIX388). pins.sh lets them through its audit, since a pin's
# image is still right; a frame dropped or not presented biases a frame time.
# Fails with no text, for a pins.sh that is missing, fails or says none.
q2_timing_refusals() {
	_qt=$(/bin/bash "${BENCH_ROOT:?}/../pins.sh" timing-refusals 2> "${BENCH_TMP:?}/quake2-timing") && [ -n "$_qt" ] || return 1
	printf '%s\n' "$_qt"
}

# q2_check_demo <log>: what the engine drew up to the TERM was the case's demo
# (FIX107). An error of the engine's (a demo that is not there or cannot be
# read) leaves it at the console: refused, also in a timedemo, whose line is
# printed there too. A demo's end shuts its game down, which prints
# "==== ShutdownGame ====", and so does the quit at the TERM while the demo
# plays. So with pace=own, which prints no timedemo line, that line comes after
# the TERM and not before it. A game that is paused is not seen here.
q2_check_demo() {
	_qd_s=$(awk -v own="$(q2_word pace)" '
		/bench: quake2: TERM after / { t = 1; next } # the TERM
		!t && (/^ERROR: / || /Couldn.t open demos\//) { print; f = 1; exit }
		/==== ShutdownGame ====/ { if (t) up = 1; else ended = 1 }
		END {
			if (f || own != "own") exit
			if (ended) print "ended"
			else if (!up) print "none"
		}' "$1") || return 1
	case $_qd_s in
	'') return 0 ;;
	ended) q2_say "the demo ended before the TERM (seconds=$(q2_word seconds)), so the run is refused: what the engine drew after it is the console; a case with pace=own needs a demo longer than its seconds=" ;;
	none) q2_say "no demo was playing at the TERM (seconds=$(q2_word seconds)), so the run is refused: the engine shut no game down at its quit" ;;
	*) q2_say "the engine met an error before the TERM, so the run is refused: what it drew after it is the console: $_qd_s" ;;
	esac
	return 1
}

# q2_check_log <log> [prewarm | timed <build dir>]: the run used the case's renderer, and the engine
# reports each capability the case requires; says what is missing. A timed run
# of a timedemo (pace is not own) must have printed the timedemo line before
# the TERM: with none, the demo did not end in seconds=, and a frame time over
# part of it is not the demo's (FIX248). The engine prints the line at a TERM
# too (CL_Disconnect), with the frames it got to, so one after the TERM is not
# the demo's (TASK354), nor is one of fewer frames than the case's frames=,
# from an engine that left the demo by itself. A pre-warm piece is cut short by
# design, is not timed, and is not asked for the line. Nor is it judged
# (q2_judge_log), since it can end before the frame that prints a line its
# scenario names; the warm-up and the counted runs after it all are. A timed
# run of either pace is one of its demo (q2_check_demo).
q2_check_log() {
	_ql_r=$(q2_word renderer)
	# the last renderer library loaded (the game module is loaded the same way)
	_ql_lib=$(sed -n 's/.*Loading library: \(ref_[A-Za-z0-9_]*\).*/\1/p' "$1" | sed -n '$p')
	case $_ql_r.$_ql_lib in
	metal.ref_metal) ;;
	*)
		q2_say "the engine ran the renderer '${_ql_lib:-none}', not $_ql_r"
		return 1
		;;
	esac
	if grep -q 'crashed! This should not happen' "$1"; then
		q2_say "the engine crashed"
		return 1
	fi
	[ "${2:-}" = prewarm ] || q2_check_demo "$1" || return 1
	_ql_td=
	if [ "${2:-}" != prewarm ] && [ "$(q2_word pace)" != own ] &&
		! _ql_td=$(awk '
			/bench: quake2: TERM after / { exit } # past the TERM
			match($0, /(^|[^0-9.])[0-9]+ frames, [0-9]+(\.[0-9]+)? seconds: [0-9]+(\.[0-9]+)? fps$/) {
				s = substr($0, RSTART)
				sub(/^[^0-9]/, "", s)
				print s + 0
				f = 1
				exit
			}
			END { exit !f }' "$1"); then
		q2_say "the timedemo did not end before the TERM (seconds=$(q2_word seconds)): the log has no timedemo line up to it, so a frame time would be over part of the demo; raise seconds="
		return 1
	fi
	_ql_n=$(q2_word frames)
	if [ -n "$_ql_td" ] && [ -n "$_ql_n" ] && [ "$_ql_td" -lt "$_ql_n" ]; then
		q2_say "the timedemo ended after $_ql_td frames, and the case says that the demo has $_ql_n (frames=): the engine left it early, so a frame time would be over part of the demo"
		return 1
	fi
	# the window the case asked for is the one the engine made: its last "Setting mode" line, read as
	# adapter_metrics reads it (the first one on a log line), says vid_fullscreen (0 after the
	# renderer's own fall back to a window); a case that asks for full screen and finds none, or a 0,
	# is refused rather than measured windowed
	_ql_fs=$(awk '{ i = index($0, "Setting mode "); s = i ? substr($0, i) : "" }
		s ~ /^Setting mode -?[0-9]+: [0-9]+x[0-9]+ \(vid_fullscreen [0-9]+\)/ { split(s, f, " "); v = f[6] + 0 }
		END { if (v != "") print v }' "$1")
	_ql_want=$(q2_word fullscreen)
	if [ "${_ql_want:-0}" = 1 ] && [ "${_ql_fs:-0}" != 1 ]; then
		q2_say "the case asks for full screen (vid_fullscreen 1) and the engine's window was not: its last mode line says vid_fullscreen ${_ql_fs:-nothing}"
		return 1
	fi
	# ref_metal prints that line before it asks for the window, and GLimp_InitGraphics falls back to a window of
	# 640x480 (r_mode 4) with no second one: the drawable the engine then has is smaller than the case's size
	if [ "${_ql_want:-0}" = 1 ]; then
		_ql_sz=$(q2_word size)
		_ql_dr=$(sed -n 's/.*Drawable size: \([0-9][0-9]*x[0-9][0-9]*\)$/\1/p' "$1" | sed -n '$p')
		_ql_dr=${_ql_dr:-0x0}
		if [ "${_ql_dr%x*}" -lt "${_ql_sz%x*}" ] || [ "${_ql_dr#*x}" -lt "${_ql_sz#*x}" ]; then
			q2_say "the case asks for full screen at $_ql_sz, and the engine drew $_ql_dr: it fell back to a window"
			return 1
		fi
	fi
	for _ql_q in $(bench_case_get requires); do
		case $_ql_q in
		raytracing)
			grep -q '^Metal supportsRaytracing: yes' "$1" || {
				q2_say "the engine reports no ray tracing on this device"
				return 1
			}
			;;
		metalfx)
			if q2_temporal; then
				# the engine sets a mode the device lacks back to one below it
				grep -q 'MetalFX supportsDevice: spatial [a-z]*, temporal yes' "$1" || {
					q2_say "the engine reports no temporal MetalFX scaler on this device"
					return 1
				}
			else
				grep -q 'MetalFX supportsDevice: spatial yes' "$1" || {
					q2_say "the engine reports no MetalFX scaler on this device"
					return 1
				}
			fi
			;;
		esac
	done
	# the judge first: one that is missing says so, before the table of GPU lines (also from pins.sh) fails
	[ "${2:-}" = prewarm ] || q2_judge_log "$1" "${3:-}" || return 1
	# a pre-warm piece is not measured, so a dropped frame in it does not matter
	if [ "${2:-}" != prewarm ]; then
		_ql_tab=$(q2_timing_refusals) || {
			q2_say "scripts/pins.sh timing-refusals gave no GPU lines to refuse, so the run is refused: $(sed -n '$p' "${BENCH_TMP:?}/quake2-timing")"
			return 1
		}
		_ql_gpu=$(printf '%s\n' "$_ql_tab" | grep -F -f - -m1 -- "$1") || :
		if [ -n "$_ql_gpu" ]; then
			q2_say "the engine logged a dropped frame, which biases a frame time, so the run is refused: $_ql_gpu"
			return 1
		fi
	fi
}

# q2_gamepolicyd_log <start> <end>: gamepolicyd's Game Mode lines between
# the two local times ("YYYY-MM-DD HH:MM:SS"; log show --start and --end).
# Always the system's log: no variable names a file in its place, so an
# inherited one cannot stand in for a real run's (the self-test redefines
# this function inside its own subshell instead).
q2_gamepolicyd_log() {
	bench_bounded 120 /usr/bin/log show --start "$1" --end "$2" --predicate 'process == "gamepolicyd" AND eventMessage CONTAINS[c] "game mode"'
}

# q2_game_mode <start> <end>: on, off or unknown, from what gamepolicyd
# logged between the two times (q2_gamepolicyd_log). "Game mode status is
# now on" (macOS 26) or "Game mode is on" anywhere in the window is on;
# else the same for off; anything else ("paused" alone, no line, a log that
# cannot be read) is unknown. There is no public API for the state
# (docs/runbook/TASK247.md).
q2_game_mode() {
	_qg_f=${BENCH_TMP:?}/quake2-gamepolicyd
	q2_gamepolicyd_log "$1" "$2" > "$_qg_f" 2> /dev/null || {
		echo unknown
		return 0
	}
	if grep -q -i -e 'game mode status is now on' -e 'game mode is on' "$_qg_f"; then
		echo on
	elif grep -q -i -e 'game mode status is now off' -e 'game mode is off' "$_qg_f"; then
		echo off
	else
		echo unknown
	fi
}

# q2_pre_set <name> <value>: the run's pre.<name> line. The core keeps the
# preflight's lines in BENCH_TMP/pre and writes them into every run's
# record, so the line replaces any earlier one there.
q2_pre_set() {
	_qe_p=${BENCH_TMP:?}/pre
	_qe_n=${BENCH_TMP:?}/pre.new
	{ grep -v "^pre\.$1=" "$_qe_p" 2> /dev/null || true; } > "$_qe_n"
	printf 'pre.%s=%s\n' "$1" "$2" >> "$_qe_n"
	mv "$_qe_n" "$_qe_p"
}

# q2_metallib_target <dir>: the system version the shader library of the
# case's renderer in <dir> was compiled for, <major>.<minor>: the 16-bit
# little-endian words at bytes 12 and 14 of the library, whose first four
# bytes are "MTLB" (tests/check-macos-app.sh reads the same). unknown for a
# file that is missing, cut short or no Metal library.
q2_metallib_target() {
	{ od -An -v -tu1 -N16 "$1/ref_$(q2_word renderer).metallib" 2> /dev/null || true; } | awk '
		{ for (i = 1; i <= NF; i++) b[++n] = $i }
		END {
			if (n == 16 && b[1] == 77 && b[2] == 84 && b[3] == 76 && b[4] == 66) printf "%d.%d\n", b[13] + 256 * b[14], b[15] + 256 * b[16]
			else print "unknown"
		}'
}

# q2_record_game_mode <start> <end>: the run's pre.game_mode line, on, off
# or unknown (anything else q2_game_mode gives, nothing included, is
# unknown).
q2_record_game_mode() {
	_qg_v=$(q2_game_mode "$1" "$2")
	case $_qg_v in on | off | unknown) ;; *) _qg_v=unknown ;; esac
	q2_pre_set game_mode "$_qg_v"
	q2_say "gamepolicyd: game_mode=$_qg_v between $1 and $2"
}

adapter_run() {
	q2_run "$1" "$2" "$3" timed
}

# q2_run <case> <build dir> <log> <timed|prewarm>: one run of the engine.
q2_run() {
	_qr_d=$2
	_qr_log=$3
	_qr_kind=$4 # kept: the engine's arguments take the positional ones below
	q2_quiet > /dev/null || return 1
	_qr_base=$(q2_basedir) || return 1
	_qr_bin=$_qr_d/release/quake2
	_qr_home=$_qr_d/release
	if [ "$(q2_word bundle)" = 1 ]; then
		_qr_home=$_qr_d/Quake2.app/Contents/MacOS
		_qr_bin=$_qr_home/quake2
	fi
	[ -x "$_qr_bin" ] || {
		q2_say "the build has no ${_qr_bin#"$_qr_d"/}"
		return 1
	}
	q2_safe "$_qr_d" || {
		q2_say "the temporary directory's path holds a character the engine cannot take; set TMPDIR"
		return 1
	}
	q2_pre_set metallib_target "$(q2_metallib_target "$_qr_home")"
	# every run starts without a saved configuration: -portable keeps it
	# beside the binary, and the previous run's would carry its cvars over
	rm -f "${_qr_home:?}/baseq2/config.cfg"
	_qr_demosrc=$(q2_demo_src) || return 1
	if [ -n "$_qr_demosrc" ]; then
		mkdir -p "$_qr_home/baseq2/demos" && cp "$_qr_demosrc" "$_qr_home/baseq2/demos/$(q2_word demo)" || {
			q2_say "cannot copy the demo into the run"
			return 1
		}
		# the demo is hashed where it is used (FIX248): the copy the engine
		# plays must be the file the preflight hashed and recorded
		_qr_want=$(bench_file_kv "${BENCH_TMP:?}/pre" pre.demo_sha256 2> /dev/null)
		_qr_h=$(shasum -a 256 < "$_qr_home/baseq2/demos/$(q2_word demo)" 2> /dev/null | awk '{ print $1 }')
		if [ -z "$_qr_want" ] || [ "$_qr_h" != "$_qr_want" ]; then
			q2_say "the demo $(q2_word demo) the run plays (sha256 ${_qr_h:-unknown}) is not the one the preflight hashed (${_qr_want:-no preflight hash}): it changed after the preflight"
			return 1
		fi
	fi
	_qr_run=$_qr_d/run-$BENCH_RUN_KIND-$BENCH_RUN_INDEX
	rm -rf "${_qr_run:?}"
	mkdir -p "$_qr_run"
	Q2_ARGS=${BENCH_TMP:?}/quake2-args
	printf '%s\n' -datadir "$_qr_base" -portable > "$Q2_ARGS"
	# TASK382: on by default in this commit's ref_metal; off here, so that a run compares with the stored
	# ones from before them. The scenario's and the case's own values come later and win.
	[ "$(q2_word renderer)" != metal ] || [ ! -f "$_qr_d/original-look" ] ||
		printf '+set\n%s\n0\n' r_pixel_dlights r_particle_fade r_water_ripple >> "$Q2_ARGS"
	if [ -n "$(q2_word scenario)" ]; then
		q2_scenario_args "$_qr_d/scenario.cfg" || return 1
	fi
	_qr_size=$(q2_word size)
	_qr_r=$(q2_word renderer)
	_qr_td=1
	[ "$(q2_word pace)" != own ] || _qr_td=0
	_qr_fs=$(q2_word fullscreen)
	_qr_hd=$(q2_word hidpi)
	{
		printf '+set\n%s\n%s\n' vid_renderer "$_qr_r" vid_fullscreen "${_qr_fs:-0}" r_mode -1
		printf '+set\n%s\n%s\n' r_customwidth "${_qr_size%x*}" r_customheight "${_qr_size#*x}"
		printf '+set\n%s\n%s\n' vid_highdpiaware "${_qr_hd:-0}" r_vsync "$(q2_word vsync)" s_initsound 0
		printf '+set\n%s\n%s\n' timedemo "$_qr_td"
		_qr_m=$(q2_word maxfps)
		[ -z "$_qr_m" ] || printf '+set\nvid_maxfps\n%s\n' "$_qr_m"
		for _qr_w in $(bench_case_get settings); do
			case $_qr_w in
			cvar.*=*)
				_qr_k=${_qr_w%%=*}
				printf '+set\n%s\n%s\n' "${_qr_k#cvar.}" "${_qr_w#*=}"
				;;
			esac
		done
		_qr_seed=$(q2_word seed)
		if [ -n "$_qr_seed" ]; then
			printf '+set\n%s\n%s\n' pins_dir "$_qr_run" pins_record trace.q2r pins_seed "$_qr_seed"
		fi
		_qr_demo=$(q2_word demo)
		printf '+demomap\n%s\n' "${_qr_demo:-demo1.dm2}"
	} >> "$Q2_ARGS"
	set -f
	_qr_IFS=$IFS
	IFS='
'
	# shellcheck disable=SC2046 # one argument a line; globbing is off
	set -- $(cat "$Q2_ARGS")
	IFS=$_qr_IFS
	set +f
	_qr_st=0
	BENCH_BOUNDED_QUIT=$(q2_word seconds)
	BENCH_BOUNDED_TAG='quake2: '
	# the engine's environment: MTL_GPU_TIME only when the case sets it
	unset MTL_GPU_TIME
	if [ "$(q2_word env.MTL_GPU_TIME)" = 1 ]; then
		MTL_GPU_TIME=1
		export MTL_GPU_TIME
	fi
	_qr_t0=$(date '+%Y-%m-%d %H:%M:%S')
	bench_bounded "$(bench_case_wall)" "$_qr_bin" "$@" > "${_qr_log:?}" 2>&1 || _qr_st=$?
	_qr_t1=$(date '+%Y-%m-%d %H:%M:%S')
	unset MTL_GPU_TIME
	BENCH_BOUNDED_QUIT=
	BENCH_BOUNDED_TAG=
	rm -rf "${_qr_run:?}"
	if [ "$(q2_word bundle)" = 1 ]; then
		q2_record_game_mode "$_qr_t0" "$_qr_t1"
	fi
	if [ -n "${BENCH_Q2_LOGS:-}" ]; then
		_qr_keep=$(
			bench_outside_repo "$BENCH_Q2_LOGS" "the log directory (BENCH_Q2_LOGS)"
			mkdir -p "$BENCH_Q2_LOGS" && printf '%s\n' "$BENCH_Q2_LOGS"
		) || return 1
		cp "$_qr_log" "$_qr_keep/$BENCH_CASE_NAME-$(date -u +%Y%m%dT%H%M%SZ)-$BENCH_RUN_KIND-$BENCH_RUN_INDEX.log" || return 1
	fi
	if [ "$_qr_st" -ne 0 ]; then
		tail -n 5 "$_qr_log" >&2
		q2_say "the engine exited with status $_qr_st"
		return 1
	fi
	q2_check_log "$_qr_log" "$_qr_kind" "$_qr_d" || return 1
	if [ "$_qr_kind" = prewarm ] || [ "$(q2_word game_mode)" != 1 ]; then return 0; fi
	_qr_gm=$(bench_file_kv "${BENCH_TMP:?}/pre" pre.game_mode)
	[ "$_qr_gm" = on ] || {
		q2_say "the case asks for Game Mode (game_mode=1) and the run had pre.game_mode=${_qr_gm:-none}, so it is refused: macOS gives Game Mode only to a game that is full screen and in front"
		return 1
	}
}

# adapter_prewarm <case> <build dir> <log> <seconds>: one piece of the
# core's pre-warm (TASK166): the case's own run with display sync off
# (vsync=0, so the GPU never waits for the display) and seconds= cut to
# <seconds> when that is shorter, through adapter_run on a copy of the
# case with those two words changed.
adapter_prewarm() {
	_qw_s=$(q2_word seconds)
	bench_is_uint "$4" || {
		q2_say "the pre-warm's length is not whole seconds"
		return 1
	}
	[ "$4" -ge "${_qw_s:-0}" ] || _qw_s=$4
	_qw_c=${BENCH_TMP:?}/quake2-prewarm.case
	awk -v s="$_qw_s" 'index($0, "settings=") == 1 {
		n = split(substr($0, 10), w, " ")
		out = ""
		for (i = 1; i <= n; i++) {
			if (w[i] ~ /^vsync=/) w[i] = "vsync=0"
			else if (w[i] ~ /^seconds=/) w[i] = "seconds=" s
			out = out (i > 1 ? " " : "") w[i]
		}
		print "settings=" out
		next
	} { print }' "$1" > "$_qw_c" || return 1
	_qw_keep=$BENCH_CASE_FILE
	BENCH_CASE_FILE=$_qw_c
	_qw_st=0
	q2_run "$_qw_c" "$2" "$3" prewarm || _qw_st=$?
	BENCH_CASE_FILE=$_qw_keep
	return "$_qw_st"
}

adapter_metrics() {
	_qm_log=$2
	_qm_skip=$(q2_word skip)
	_qm_d=${BENCH_TMP:?}/quake2-metrics
	rm -rf "${_qm_d:?}"
	mkdir -p "$_qm_d"
	# A line is found by its prefix anywhere on a log line: the engine's
	# console text does not always end in a newline before the next print,
	# and what writes to standard error, unbuffered, comes between them.
	_qm_after=$(q2_word after_frame)
	# the one reader of the gpu_ms lines (gpu_ms_frame, gpu_ms_why; TASK267)
	_qm_gpu=$(cat "${BENCH_SV_DIR:?}/gpu_ms.awk") || return 1
	awk -v skip="${_qm_skip:-0}" -v after="${_qm_after:-0}" -v d="$_qm_d" "$_qm_gpu"'
		function num(s) { return s ~ /^[0-9]+(\.[0-9]+)?$/ }
		# a pass line of b fields, then the traced size (6 more) and the RT7 rejections of TASK246 (6, or 4 with no share)
		function fits(n, b,   e) {
			e = (n >= b + 6 && f[b + 1] == "traced") ? b + 6 : b
			return n == e || (f[e + 1] == "rejected" && (n == e + 6 || n == e + 4))
		}
		function from(p,  i) { i = index($0, p); return i ? substr($0, i) : "" }
		!td && match($0, /(^|[^0-9.])[0-9]+ frames, [0-9]+(\.[0-9]+)? seconds: [0-9]+(\.[0-9]+)? fps$/) {
			s = substr($0, RSTART, RLENGTH)
			sub(/^[^0-9]/, "", s)
			split(s, f, " ")
			td = 1; tdf = f[1]; tds = f[3]; tdfps = f[5]
		}
		{ s = from("ref_metal: metal_stats: ") }
		s ~ /^ref_metal: metal_stats: [0-9]+ frames, [0-9]+ without a drawable, [0-9]+ skipped, [0-9]+ failed command buffers/ {
			split(s, f, " ")
			st = 1; fr = f[3]; nd = f[5]; sk = f[9]; fl = f[11]
		}
		s ~ /^ref_metal: metal_stats: metalfx / {
			if (++fx > skip + 0 && match(s, /, scaler [0-9]+(\.[0-9]+)? ms$/))
				print substr(s, RSTART + 9, RLENGTH - 12) > (d "/scaler_ms")
		}
		{ s = from("ref_metal: metal_rate: ") }
		s ~ /^ref_metal: metal_rate: [0-9]+(\.[0-9]+)? presented a second over [0-9]+(\.[0-9]+)? s from [0-9]+(\.[0-9]+)? s, [0-9]+ presented, [0-9]+ with every present slot held, [0-9]+ without a drawable/ {
			split(s, f, " ")
			rt = 1; rr = f[3]; rw = f[8]; rp = f[13]; rh = f[15]
		}
		{ s = from("ref_metal: rt shadows: frame ") }
		s ~ /^ref_metal: rt shadows: frame [0-9]+: / {
			n = split(s, f, " ")
			# TASK265: a shadow line printed after frame k completed and before frame k+1 does names frame k
			# (the slot of the pass is read during the next frame); the demo frames only, so none after the timedemo line
			if (!td && fits(n, 18)) { lit[gf] = 1; sl = 1 }
			if (++rs > skip + 0 && f[5] + 0 > after + 0 && fits(n, 18) && num(f[17])) {
				print f[17] > (d "/rts_ms")
				if (f[11] + 0 > 0) print f[17] > (d "/rts_traced_ms")
			}
		}
		{ s = from("ref_metal: rt ao: frame ") }
		s ~ /^ref_metal: rt ao: frame [0-9]+: / {
			n = split(s, f, " ")
			if (++ra > skip + 0 && f[5] + 0 > after + 0 && fits(n, 25) && num(f[24])) print f[24] > (d "/rtao_ms")
		}
		# the GPU time of a frame (MTL_GPU_TIME; scripts/lib/gpu_ms.awk), the frames past skip and before
		# the timedemo line (the engine draws on after the demo; those frames are not the demo)
		!td && (g = gpu_ms_frame($0)) >= 0 {
			if (++gf > skip + 0) print g > (d "/gpu_frame_ms")
			gt[gf] = g
		}
		# the temporal, model and water passes (r_rt_stats 2): a "-" is a pass that was not timed
		{ s = from("ref_metal: rt direct temporal: frame ") }
		s ~ /^ref_metal: rt direct temporal: frame [0-9]+: / {
			split(s, f, " ")
			if (++rd > skip + 0 && f[6] + 0 > after + 0 && f[8] ~ /^ms,?$/ && num(f[7])) print f[7] > (d "/rtdt_ms")
		}
		{ s = from("ref_metal: rt models: frame ") }
		s ~ /^ref_metal: rt models: frame [0-9]+: / {
			split(s, h, " ")
			if (++rm > skip + 0 && h[5] + 0 > after + 0 && match(s, /sky, sun and bounce rays, [0-9]+(\.[0-9]+)? ms/)) {
				split(substr(s, RSTART, RLENGTH), f, " ")
				print f[6] > (d "/rtmodels_ms")
			}
		}
		{ s = from("ref_metal: rt water: frame ") }
		s ~ /^ref_metal: rt water: frame [0-9]+: / {
			split(s, h, " ")
			if (++rw > skip + 0 && h[5] + 0 > after + 0 && match(s, /[0-9]+ none, [0-9]+(\.[0-9]+)? ms/)) {
				split(substr(s, RSTART, RLENGTH), f, " ")
				print f[3] > (d "/rtwater_ms")
			}
		}
		# the path each effect took (r_rt_stage): the last path line says
		{ s = from("ref_metal: rt shadows: ") }
		s ~ /^ref_metal: rt shadows: render stage / { sts = 1 }
		s ~ /^ref_metal: rt shadows: compute dispatch / { sts = 0 }
		{ s = from("ref_metal: rt ao: ") }
		s ~ /^ref_metal: rt ao: render stage / { sta = 1 }
		s ~ /^ref_metal: rt ao: compute dispatch / { sta = 0 }
		# the window the engine made: vid_fullscreen of the last "Setting mode" line (a fallback to a window
		# prints a later line with 0) and the last "Drawable size" line (the live one of a rotation has a suffix)
		{ s = from("Setting mode ") }
		s ~ /^Setting mode -?[0-9]+: [0-9]+x[0-9]+ \(vid_fullscreen [0-9]+\)/ { split(s, f, " "); fsv = f[6] + 0 }
		{ s = from("Drawable size: ") }
		s ~ /^Drawable size: [0-9]+x[0-9]+$/ { split(s, f, " "); split(f[3], z, "x"); dw = z[1]; dh = z[2] }
		END {
			# a gpu_ms line that was not read counts in no frame: said, and the numbers stay those of the rest
			if (gpu_ms_why() != "") print "quake2: " gpu_ms_why() > "/dev/stderr"
			# the frames with and without the shadow pass, only for a log that has shadow lines at all
			if (sl)
				for (k = skip + 1; k <= gf; k++)
					print gt[k] > (d (lit[k] ? "/gpu_frame_ms_lit" : "/gpu_frame_ms_unlit"))
			if (fsv != "") printf "metric.fullscreen=%d\n", fsv
			if (dw != "") printf "metric.drawable_w=%s\nmetric.drawable_h=%s\n", dw, dh
			if (sts != "") printf "metric.stage_shadows=%d\n", sts
			if (sta != "") printf "metric.stage_ao=%d\n", sta
			if (td && num(tdf) && num(tds) && num(tdfps))
				printf "metric.fps=%s\nmetric.td_frames=%s\nmetric.td_seconds=%s\n", tdfps, tdf, tds
			if (st && num(fr) && num(nd) && num(sk)) {
				printf "metric.frames=%s\nmetric.no_drawable=%s\nmetric.presented=%d\n", fr, nd, fr - nd
				printf "metric.skipped=%s\nmetric.failed=%d\n", sk, fl + 0
			}
			if (rt && num(rr) && num(rw) && rw + 0 > 0)
				printf "metric.presented_rate=%s\nmetric.rate_window_s=%s\nmetric.rate_presented=%s\nmetric.held=%s\n", rr, rw, rp, rh
		}' "${_qm_log:?}" || return 1
	for _qm_n in scaler_ms rts_ms rts_traced_ms rtao_ms; do
		[ -s "$_qm_d/$_qm_n" ] || continue
		_qm_s=$(bench_stats < "$_qm_d/$_qm_n") || return 1
		printf '%s\n' "$_qm_s" | awk -v m="$_qm_n" '{
			for (i = 1; i <= NF; i++) { e = index($i, "="); f[substr($i, 1, e - 1)] = substr($i, e + 1) }
			printf "metric.%s=%s\nmetric.%s_p90=%s\nmetric.%s_n=%s\n", m, f["median"], m, f["p90"], m, f["n"]
		}'
	done
	# the new metrics also give p95 (nearest rank, ceil(0.95 n), as bench_stats' p90)
	for _qm_n in gpu_frame_ms gpu_frame_ms_lit gpu_frame_ms_unlit rtdt_ms rtmodels_ms rtwater_ms; do
		[ -s "$_qm_d/$_qm_n" ] || continue
		_qm_s=$(bench_stats < "$_qm_d/$_qm_n") || return 1
		_qm_p=$(awk "$BENCH_AWK_LIB"'
			END {
				if (bad || n == 0) exit 2
				sortv(n)
				printf "%s\n", fmt(v[int((19 * n + 19) / 20)])
			}' "$_qm_d/$_qm_n") || return 1
		printf '%s\n' "$_qm_s" | awk -v m="$_qm_n" -v p95="$_qm_p" '{
			for (i = 1; i <= NF; i++) { e = index($i, "="); f[substr($i, 1, e - 1)] = substr($i, e + 1) }
			printf "metric.%s=%s\nmetric.%s_p90=%s\nmetric.%s_p95=%s\nmetric.%s_n=%s\n", m, f["median"], m, f["p90"], m, p95, m, f["n"]
		}'
	done
}
