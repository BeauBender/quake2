#!/bin/bash
# scripts/mac-run.sh and scripts/mac-run-push.sh: the tests for a Mac without
# a coding agent end with results, say what failed, and send no name.
#
# It runs both real scripts in a scratch clone, with stand-ins for the build,
# the image, the download check, the bench harness, the game and the tools that
# ask about the hardware. GitHub is a folder, behind a stand-in for git that
# answers a stranger as GitHub does.
#   - all well: every case has a result, the size asked for is the one that
#     the game drew, and the folder of the game may have a blank in its name;
#   - a planted name and the list of running programs are in no result, and
#     the lines beside them are;
#   - the push: it goes to the private repository that a file, the checkout's
#     settings or the person names; a public one, one that cannot be judged and
#     a name that is none are refused; "n" sends nothing; "y" makes one commit of
#     the results alone on one new branch, by nobody, and the checkout, the
#     game's own repository and the other branches stay as they are;
#   - a case that fails once has a result by its second try; the first case
#     failing twice ends the speed tests; a later one does not;
#   - a build that fails, a time that is over and Ctrl-C leave a summary;
#   - it says who is needed and for how long, and before each case how much
#     time is left;
#   - each thing that the Mac lacks is named, status 2, and nothing starts.
# Not here: the real game, display and harness, which only a real run shows.
# Usage: tests/check-mac-run.sh
set -u
work=
_ok=0
trap '_rc=$?; [ -z "$work" ] || rm -rf "${work:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
LC_ALL=C
export LC_ALL
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_PREFIX CDPATH
cd "$(dirname "$0")/.." || exit 1
top=$(pwd -P)
[ "$(uname -s)" = Darwin ] || { echo "check-mac-run: this needs a Mac"; exit 1; }
work=$(mktemp -d "${TMPDIR:-/tmp}/check-mac-run.XXXXXX") || exit 1
work=$(cd "$work" && pwd -P)
fail=0
bad() { echo "check-mac-run: $*"; fail=1; }

# ---- the clone and its stand-ins ------------------------------------------

r=$work/clone bin=$work/bin
mkdir -p "$r/scripts/bench" "$r/scripts/lib" "$bin" "$work/my game/baseq2" || exit 1
: > "$work/my game/baseq2/pak0.pak"
cp scripts/mac-run.sh scripts/mac-run-push.sh "$r/scripts/" &&
	cp scripts/lib/supervise* "$r/scripts/lib/" && printf '/build/\n.claude/memory\n.claude/settings.local.json\n' > "$r/.gitignore" || exit 1
stand_in() { cat > "$1" && chmod +x "$1"; }
stand_in "$r/scripts/release-mac.sh" <<'END'
#!/bin/bash
[ -z "${RELEASE_MAC_IDENTITY:-}${RELEASE_MAC_NOTARY:-}" ] || exit 1
echo image > "$2/a.dmg"
END
stand_in "$r/scripts/check-mac-download.sh" <<'END'
#!/bin/bash
echo "$# $1" > "$T_DIR/download"
echo "PASS     Planted Name says hello to the pad of Fullname" > quake2-check.txt
[ -z "${T_STOP:-}" ] || { kill -TERM "$(cat "$T_DIR/pid")"; exit 130; }
END
# the harness: a case named in $T_FAIL fails as often as the number before it says
stand_in "$r/scripts/bench/bench.sh" <<'END'
#!/bin/bash
c=$(basename "$3" .case)
case "$1 $2" in
"baseline put")
	echo "$c" >> "$T_DIR/put"
	cp "$3" "$T_DIR/$c.case"
	find -L "$BENCH_Q2_BASEDIR" -type f | sed "s,$BENCH_Q2_BASEDIR/,," | sort > "$T_DIR/$c.data"
	[ -f "$BENCH_Q2_BASEDIR/baseq2/pak0.pak" ] || exit 3
	case $BENCH_Q2_BASEDIR in *[!A-Za-z0-9_./-]* | *..*) exit 3 ;; esac
	case " ${T_FAIL:-} " in *" $c:"*) n=${T_FAIL#*"$c:"}; [ "$(grep -cx "$c" "$T_DIR/put")" -gt "${n%% *}" ] || { echo "why it failed, planted name ${T_WHY:-}"; exit "${T_STATUS:-3}"; } ;; esac ;;
"baseline runs")
	for i in 1 2 3; do
		printf 'metric.fps=%s\nmetric.presented_rate=30\nmetric.drawable_w=300\nmetric.drawable_h=200\nfreq.gpu.mhz=900\npre.game_mode=on\nsnap.before.top.1=9 Secret App\nlog=/x/PLANTED name/y\n' "$((i * 10))" > "$T_DIR/$c.$i"
		echo "$T_DIR/$c.$i"
	done ;;
esac
END
cat > "$r/Makefile" <<'END'
macos-app:
	@[ -z "$$T_NOBUILD" ] || { echo no compiler; exit 1; }
	@n='Portmanbeau Quake II'; mkdir -p "build/release/$$n.app/Contents/MacOS" && cp game "build/release/$$n.app/Contents/MacOS/quake2"
	@mkdir -p build/release/Quake2.app/Contents/MacOS && cp old build/release/Quake2.app/Contents/MacOS/quake2
END
# the app of before its new name, which a checkout may still have
printf '#!/bin/bash\necho "Drawable size: 11x11"\n' > "$r/old" && chmod +x "$r/old"
# it gets an environment of its own, so what it says at vid_highdpiaware 1 is in a file
# with $work/slow there, Ctrl-C comes while it runs, and it would go on for 20 seconds
mkfifo "$work/never" || exit 1
stand_in "$r/game" <<END
#!/bin/bash
case "\$*" in *upscale_textures*)
	echo "\$*" > "$work/t/made"
	d="\$HOME/Library/Application Support/Portmanbeau/baseq2"
	[ ! -e "$work/nofine" ] || { echo "no scaler, planted name"; exit 0; }
	mkdir -p "\$d/textures/e1u1" && echo png > "\$d/textures/e1u1/a.png"
	case "\$*" in *import_md5*) mkdir -p "\$d/models/m/md5" && echo mesh > "\$d/models/m/md5/tris.md5mesh" ;; esac
	exit 0 ;;
esac
[ ! -e "$work/slow" ] || { kill -TERM "\$(cat "$work/t/pid")"; read -r -t 20 _ <> "$work/never"; echo > "$work/t/went_on"; }
case "\$*" in *"vid_highdpiaware 1"*) cat "$work/pixels" ;; *) echo "Drawable size: 150x100" ;; esac
END
# me/private is a folder; who asks for it without the person's settings is a stranger, whom $work/stranger answers
stand_in "$bin/git" <<END
#!/bin/bash
g=$(command -v git)
[ "\${GIT_CONFIG_GLOBAL:-}" != /dev/null ] || { cat "$work/stranger" >&2; exit "\$(cat "$work/stranger.st")"; }
a=()
for w in "\$@"; do
	case \$w in https://github.com/me/private.git | git@github.com:me/private.git) echo "\$w" >> "$work/asked"; w=$work/private ;;
	*github.com*) echo "no such repository, \${GIT_TERMINAL_PROMPT:-it asks for a password}" >&2; exit 128 ;; esac
	a+=("\$w")
done
exec "\$g" "\${a[@]}"
END
stand_in "$bin/sleep" < /dev/null
stand_in "$bin/caffeinate" < /dev/null
stand_in "$bin/pgrep" <<'END'
#!/bin/bash
[ -n "$T_RUNNING" ]
END
stand_in "$bin/xcrun" <<'END'
#!/bin/bash
case "$*" in *show-sdk-version*) echo "${T_SDK:-27.0}" ;; *) [ -z "$T_NOMETAL" ] ;; esac
END
stand_in "$bin/xcode-select" <<'END'
#!/bin/bash
[ -z "${T_NOXCODE:-}" ]
END
stand_in "$bin/xcodebuild" < /dev/null
stand_in "$bin/id" <<'END'
#!/bin/bash
case $1 in -F) echo "Given Fullname" ;; *) exec /usr/bin/id "$@" ;; esac
END
stand_in "$bin/pmset" <<'END'
#!/bin/bash
echo "Now drawing from '${T_POWER:-AC Power}'"
END
stand_in "$bin/ioreg" <<'END'
#!/bin/bash
echo "+-o Root ${T_LOCKED:-}"
END
stand_in "$bin/sysctl" <<'END'
#!/bin/bash
case $2 in kern.hv_vmm_present) echo "${T_VM:-0}" ;; *) exec /usr/sbin/sysctl "$@" ;; esac
END
for f in "$bin"/*; do [ -s "$f" ] || printf '#!/bin/bash\nexit 0\n' > "$f"; done
printf 'Planted Name\nbeau\n' > "$work/names" # and one that is in the name of the game
echo "Drawable size: 300x200" > "$work/pixels"
git -c init.defaultBranch=main init -q --bare "$work/remote" && git -C "$work/remote" config maintenance.auto false
(
	cd "$r" && git -c init.defaultBranch=main init -q && git config maintenance.auto false && git add -A &&
		git -c user.name=t -c user.email=t@users.noreply.github.com commit -q -m one &&
		git remote add origin "$work/remote" && git push -q origin HEAD:main
) || { echo "check-mac-run: no scratch clone"; exit 1; }
git clone -q --bare "$work/remote" "$work/private" 2> /dev/null && git -C "$work/private" config maintenance.auto false || exit 1
stranger() { echo "$1" > "$work/stranger.st"; echo "$2" > "$work/stranger"; } # what GitHub says to one
stranger 128 "fatal: could not read Username for 'https://github.com': terminal prompts disabled"

# run [NAME=VALUE...] -- ARGUMENT...: mac-run.sh in the clone, from scratch
run()
{
	local set=()
	while [ "$1" != -- ]; do set+=("$1"); shift; done
	shift
	rm -rf "${r:?}/build" "${work:?}/t" && mkdir -p "$work/t" "$work/tmp"
	env PATH="$bin:$PATH" T_DIR="$work/t" MAC_RUN_TMP="$work/tmp" MAC_RUN_NAMES="$work/names" T_NOBUILD= T_RUNNING= T_NOMETAL= ${set[@]+"${set[@]}"} \
		/bin/bash -c 'echo $$ > "$T_DIR/pid"; exec "$0" "$@"' "$r/scripts/mac-run.sh" "$@" "$work/my game" > "$work/said" 2>&1 < /dev/null
	st=$?
	res=$(echo "$r"/build/mac-run/*)
}
has() { grep -e "$2" "$1" > /dev/null 2>&1 || { bad "$3: no \"$2\""; tail -n 15 "$1" "$work/said" 2> /dev/null; }; }
lacks() { ! grep -ri -e "$2" "$1" > /dev/null || bad "$3: \"$2\" is there"; }
push() { (cd "$r" && printf -- "$1" | env PATH="$bin:$PATH" HOME="$work/me" scripts/mac-run-push.sh > "$work/said" 2>&1); }
branches() { git -C "$work/private" for-each-ref --format='%(refname)' | wc -l | tr -d ' '; }

# ---- the cases ------------------------------------------------------------

run RELEASE_MAC_IDENTITY=x RELEASE_MAC_NOTARY=x --
[ "$st" = 0 ] || { bad "all well: status $st"; tail -n 20 "$work/said"; }
has "$res/summary.txt" '^stock  *10 20 30  *50.00  *30  *300x200  *900  *on on on$' "all well"
has "$res/summary.txt" '^raytraced-1of3  *10 20 30 ' "all well"
lacks "$res" 'FAIL\|SKIPPED  speed\|no result' "all well"
has "$work/t/stock.case" 'size=150x100 .*hidpi=1 .*r_presentation=0 ' "the case"
has "$work/t/points-enhanced-1of2.case" 'hidpi=0 .*r_presentation=1 cvar.r_metalfx=2 cvar.r_metalfx_scale=0.5 ' "the case"
has "$work/t/stock-ao-third.case" 'cvar.r_rt_ao=1 cvar.r_rt_ao_scale=0.33$' "the case"
has "$work/t/download" '^4 --automatic$' "no questions"
has "$work/said" '^Nobody is needed\. You can walk away now\.$' "the plan"
has "$work/said" '60 minutes after the first one, no new one starts\.$' "the plan"
has "$work/said" ' test 1 of 25: stock$' "the count"
has "$work/said" ' test 25 of 25: raytraced-1of3, about [0-9]* minutes left$' "the count"
has "$work/t/made" 'upscale_textures 4 metalfx quit$' "the better textures"
has "$work/t/fine-stock.data" '^baseq2/textures/e1u1/a\.png$' "the better textures"
has "$work/t/fine-stock.data" '^baseq2/pak0\.pak$' "the better textures"
[ "$(cat "$work/t/stock.data")" = baseq2/pak0.pak ] && [ "$(cat "$work/t/enhanced-1of3.data")" = baseq2/pak0.pak ] ||
	bad "the better textures: a look without them has more than the game's data"
has "$res/summary.txt" 'SKIPPED  the detailed models: there is no rerelease' "no re-release"
! grep '^fine-models' "$work/t/put" > /dev/null || bad "no re-release: a look with its models was run"
has "$res/summary.txt" '^Minutes:  [0-9]* (building [0-9]*, the check of the app [0-9]*, the better textures [0-9]*, the speed tests [0-9]*)$' "the times"
lacks "$res" 'planted\|fullname\|secret app' "the names"
has "$res/runs/stock-1.txt" '^log=/x/(name)/y$' "the names"
has "$res/summary.txt" '^Portmanbeau Quake II: tests on a real Mac$' "the names"
has "$res/download.txt" '(name) says hello' "the names"

refused() { [ "$1" = 1 ] && [ "$(branches)" = 1 ] || bad "$2: status $1, or something was sent"; has "$work/said" "$3" "$2"; }
mkdir -p "$work/me/.config/agents"
push 'me/private\nn\n'; refused $? "n" 'nothing was sent'
[ -z "$(git -C "$r" config mac-run.results)" ] || bad "n: the name was remembered"
push '\n'; refused $? "no name" 'no owner/name'
for w in private me/private/x '../private' '-x/y' 'me/pri vate' 'https://github.com/me/private'; do
	push "$w\\ny\\n"; refused $? "the name $w" 'no owner/name'
done
push 'me/other\ny\n'; refused $? "a repository that is not there" 'copy the folder build/mac-run/'
has "$work/said" 'no such repository, 0$' "a repository that is not there: no question for a password"
stranger 0 ""
push 'me/private\ny\n'; refused $? "a public repository" 'is PUBLIC'
stranger 128 "fatal: unable to access: Could not resolve host: github.com"
push 'me/private\ny\n'; refused $? "a network that is down for the question" 'not certain'
stranger 128 "fatal: could not read Username for 'https://github.com': terminal prompts disabled"
# a commit that is only here, and a person whose name git knows in every way: neither is sent
echo mine > "$r/mine" && git -C "$r" add mine && git -C "$r" -c user.name=t -c user.email=t@users.noreply.github.com commit -q -m mine ||
	bad "no commit of the person's own"
for k in user author committer; do printf '[%s]\n\tname = Jane Doe\n\temail = jane@example.org\n' "$k"; done > "$work/me/.gitconfig"
state() { git -C "$r" rev-parse HEAD; git -C "$r" status --porcelain; git -C "$work/remote" for-each-ref; git -C "$work/private" rev-parse main; }
before=$(state)
export GIT_AUTHOR_NAME="Jane Doe" GIT_AUTHOR_EMAIL=jane@example.org GIT_COMMITTER_NAME="Jane Doe" GIT_COMMITTER_EMAIL=jane@example.org
push 'me/private\ny\n' || { bad "y: it was not sent"; cat "$work/said"; }
unset GIT_AUTHOR_NAME GIT_AUTHOR_EMAIL GIT_COMMITTER_NAME GIT_COMMITTER_EMAIL
b=$(git -C "$work/private" for-each-ref --format='%(refname)' refs/heads/quake2-results)
who=$(git -C "$work/private" log -1 --format='%an %ae %cn %ce' "$b")
[ "$who" = "Mac test run mac-run@example.invalid Mac test run mac-run@example.invalid" ] || bad "y: the commit is by \"$who\""
[ "$(branches)" = 2 ] && [ "$b" = "refs/heads/quake2-results/mac-$(basename "$res")" ] || bad "y: the branch is \"$b\""
[ "$(git -C "$work/private" rev-list --count "$b")" = 1 ] || bad "y: not one commit alone"
[ "$(git -C "$work/private" ls-tree -r --name-only "$b" | sed "s,^quake2-mac-runs/$(basename "$res")/,," | sort)" = "$(cd "$res" && find . -type f | sed 's,^\./,,' | sort)" ] ||
	bad "y: not the results, or more than them"
[ "$before" = "$(state)" ] || bad "y: the checkout, the game's repository or main moved"
# the name is known now, by the checkout or by the file, and the way in is the checkout's own
git -C "$work/private" update-ref -d "$b" && push 'y\n' || bad "a second time: it asked again"
git -C "$work/private" update-ref -d "$b" && git -C "$r" config --unset mac-run.results
echo me/private > "$work/me/.config/agents/memory_repo"
git -C "$r" remote set-url origin git@github.com:some/game.git && : > "$work/asked"
push 'y\n' || { bad "the file: it was not read"; cat "$work/said"; }
! grep -v '^git@github.com:' "$work/asked" > /dev/null || bad "ssh: it went in another way"
git -C "$r" remote set-url origin "$work/remote"

run -- --questions
has "$work/t/download" '^4 --not-installed$' "--questions"
has "$work/said" 'THEN YOU ARE NEEDED, for about five minutes' "--questions"
! grep 'Nobody is needed' "$work/said" > /dev/null || bad "--questions: it says that nobody is needed"

# left_is WANT AT MINUTES GONE: the time left before case AT of 22, GONE seconds after the first one
left_is()
{
	local got
	got=$(eval "$(sed -n '/^left()$/,/^}$/p' "$r/scripts/mac-run.sh")"; at=$2 total=22 minutes=$3 end=$((1000 + $3 * 60)); left $((1000 + $4)))
	[ "$got" = ", about $1 minutes left" ] || bad "the time left before case $2 of 22, $4 s of $3 minutes: \"$got\", not $1"
}
left_is 60 2 60 0	# nothing is known yet: the whole time
left_is 20 3 60 60	# one case took a minute, 20 are left
left_is 50 3 60 600	# slow ones: the time ends first
left_is 2 22 60 2400	# the last one

run T_FAIL="enhanced-full:1 stock-ao:2" --
[ "$st" = 1 ] || bad "a case without a result: status $st"
has "$res/summary.txt" '^enhanced-full  *10 20 30 ' "a second try"
has "$res/summary.txt" '^stock-ao  *no result$' "a case without a result"
has "$res/summary.txt" '^raytraced-1of3  *10 20 30 ' "the cases after it"
has "$res/failures.txt" 'why it failed, (name)' "a case without a result"

run T_FAIL="stock:2" --
[ "$st" = 1 ] && [ "$(sort -u "$work/t/put")" = stock ] || bad "the first case fails: the others were run"
has "$res/summary.txt" 'SKIPPED  the other speed tests' "the first case fails"

run T_FAIL="stock:2" T_STATUS=1 --
has "$res/summary.txt" '^stock  *no result$' "busy at the start"
has "$res/summary.txt" '^enhanced-full  *10 20 30 ' "busy at the start"

run T_FAIL="enhanced-full:2" T_WHY="the timedemo did not end before the TERM" --
[ "$(grep -cx enhanced-full "$work/t/put")" = 1 ] || bad "a case too slow for its limit was tried again"

# the re-release in the game folder, and somewhere else
mkdir -p "$work/my game/rerelease/baseq2" && echo pak > "$work/my game/rerelease/baseq2/pak0.pak"
run --
[ "$st" = 0 ] || bad "the re-release: status $st"
has "$work/t/made" '+import_md5 [^ ]*/rerelease\.pak +upscale_textures' "the re-release"
has "$work/t/fine-models-enhanced-1of2.data" '^baseq2/models/m/md5/tris\.md5mesh$' "the re-release"
has "$work/t/fine-models-enhanced-1of2.case" 'cvar.r_retexturing=0 cvar.r_md5=1 ' "the re-release"
has "$work/t/fine-stock.case" 'cvar.r_retexturing=1 cvar.r_md5=1 ' "the re-release"
has "$work/t/fine-stock.case" 'cvar.con_notifytime=-1 ' "the messages over the picture"
has "$res/summary.txt" 'PASS     the better models and textures: 1 models, 1 textures of the world, [0-9]* MB, made in [0-9]* seconds' "the re-release"
mv "$work/my game/rerelease" "$work/other"
run -- --rerelease "$work/other/baseq2/pak0.pak"
has "$work/t/fine-models-enhanced-1of2.data" '^baseq2/models/m/md5/tris\.md5mesh$' "--rerelease"
run -- --rerelease "$work/other/none.pak"
[ "$st" = 2 ] && [ ! -e "$r/build" ] || bad "--rerelease without a file: status $st, or something was started"
: > "$work/nofine"
run --
rm -f "$work/nofine"
[ "$st" = 1 ] || bad "no better textures: status $st"
has "$res/summary.txt" 'FAIL     the better models and textures' "no better textures"
has "$res/failures.txt" 'no scaler, (name)' "no better textures"
! grep '^fine-' "$work/t/put" > /dev/null || bad "no better textures: a look with them was run"
has "$res/summary.txt" '^raytraced-1of3  *10 20 30 ' "no better textures"

echo "Drawable size: 150x100" > "$work/pixels"
run --
lacks "$res" '^points-enhanced' "a display without extra pixels"
has "$res/summary.txt" '^points-raytraced-1of2  *10 20 30 ' "a display without extra pixels"

printf 'Reverting to windowed r_mode 4 (640x480).\nDrawable size: 640x480\n' > "$work/pixels"
run --
has "$res/summary.txt" "FAIL     the display's size" "a window in place of the full screen"
[ ! -e "$work/t/put" ] || bad "a window in place of the full screen: a case was run"
echo "Drawable size: 300x200" > "$work/pixels"

run T_NOBUILD=1 --
[ "$st" = 1 ] || bad "no build: status $st"
has "$res/summary.txt" 'FAIL     the game builds' "no build"
has "$res/failures.txt" 'no compiler' "no build"

run -- --minutes 0
[ "$st" = 1 ] || bad "no time: status $st, and tests are left out"
has "$res/summary.txt" 'SKIPPED  speed, enhanced-full: the 0 minutes were over' "no time"
has "$res/summary.txt" '^stock  *10 20 30 ' "no time"

run -- --minutes 09
[ "$st" = 0 ] || bad "09 minutes: status $st"
has "$res/summary.txt" '^raytraced-1of3  *10 20 30 ' "09 minutes"

# the signal of Ctrl-C to the script while the download check runs, which ends
# by it too. TERM, for a gate may start this with INT ignored; the trap is one
run T_STOP=1 --
[ "$st" = 130 ] || bad "stopped: status $st"
has "$res/summary.txt" '^It was stopped before its end\.$' "stopped"
has "$res/download.txt" '(name) says hello' "stopped"
lacks "$res" 'planted\|fullname' "stopped"
[ ! -e "$res/quake2-check.txt" ] && [ ! -e "$work/t/put" ] || bad "stopped: a file with names is left, or it went on"
: > "$work/slow"
run --
rm -f "$work/slow"
[ "$st" = 130 ] && [ ! -e "$work/t/went_on" ] || bad "stopped while the game says its size: status $st, or the game went on"

for c in 'T_LOCKED=CGSSessionScreenIsLocked|screen is locked' 'T_POWER=Battery Power|battery' 'T_VM=1|virtual machine' \
	'T_NOXCODE=1|Xcode is missing' 'T_NOMETAL=1|Metal compiler is missing' 'T_RUNNING=1|quake2 is running' \
	'T_SDK=15.5|Xcode is too old'; do
	mkdir -p "$work/precious"
	run "${c%%|*}" d="$work/precious" --
	[ -d "$work/precious" ] || bad "${c%%|*}: a folder that a variable of the caller names is gone"
	[ "$st" = 2 ] && [ ! -e "$r/build" ] || bad "${c%%|*}: status $st, or something was started"
	has "$work/said" "${c#*|}" "${c%%|*}"
done
echo x > "$r/extra"
run --
has "$work/said" 'changes of its own' "a changed checkout"

[ -z "$(ls "$work/tmp")" ] || bad "a scratch folder is left"
[ "$fail" = 0 ] || exit 1
echo "check-mac-run: ok"
_ok=1
exit 0
