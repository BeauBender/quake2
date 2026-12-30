#!/bin/sh
# Invariant: every reference a workflow in .github/workflows/ pulls from
# outside this repository is pinned to an immutable id, and so is every
# reference of every action in this repository a workflow uses.
#
# Every file in .github/workflows/ whose name ends in .yml or .yaml (any
# letter case, dot-files too) is parsed by ruby's yaml (Psych over
# libyaml), so every spelling of a key counts as YAML reads it. The whole
# file is parsed as a stream (YAML.parse_stream) and must hold exactly one
# document: an empty file and a file with a second document are refused.
# That document is loaded by YAML.safe_load, with no object classes and
# aliases allowed. The parsed tree is walked, and in every mapping at any
# depth, with each key below compared in any letter case (USES and Uses are
# uses too):
#   uses       is a string: <owner>/<repo>[/<path>]@<40 lowercase hex> (an
#              action or a reusable workflow), docker://<image>, or
#              ./<path>, a path from the repository root to a reusable
#              workflow file or to a directory with action.yml or
#              action.yaml. That file is walked by the same rules, each
#              file once, so a cycle ends; its physical path must be in
#              the repository (no .. or symbolic link out). Any other
#              form, $/<path> among them, is refused.
#   image      is a string <image>, whatever mapping holds it: a container,
#              a service, an action input (stricter than needed: an input
#              called image is held to the rule too).
#   container  is an <image> string, or a mapping with an image key.
#   services   is a mapping whose every value is an <image> string or a
#              mapping with an image key.
# An <image> ends in @sha256: and 64 lowercase hex digits and holds no
# ${{ expression. In a Docker action (runs.using is
# docker), runs.image is docker://<image>. A Dockerfile-built local action
# (any other runs.image, a Dockerfile path among them) is not supported and
# is refused: a Dockerfile pulls images by more than its FROM lines, and
# the scan does not read it. A wrong type or a missing value is refused.
#
# The shell of a run: step is held too (FIX495): with shell: "true {0}" a
# step ends ok and runs nothing. A defaults: at the top of a workflow or in
# a job is refused, whatever it holds, and so is a shell: of a step, in a
# workflow or in a local action and in a parallel: group at any depth, that
# is not one of SHELLS below, the shells in use today. Who needs another one
# writes shell: on the step that needs it and adds that exact string to
# SHELLS: a plain name (bash), never a command with {0}. A run: of such a step
# is refused when every line is blank or a comment once YAML has read it
# (FIX503): run: > can fold a comment and the command below it into one. Not
# held: any other way to make a step do nothing (docs/runbook/FIX495.md and
# FIX503.md).
#
# An image that a run: step gets by itself is held through its text (FIX564):
# docker, podman, buildah or skopeo as a word is refused there, in a comment too,
# but for "docker run --pull=never" with no second --pull in the same command,
# which starts an image that is there and gets none. The images of such steps come from .github/scripts/pull-image.sh, which
# refuses a name without a digest (tests/check-pull-image.sh), and cppcheck.yml
# names its image in an env: key IMAGE, an image key like any other here. Not
# held: the downloads of any other program (nerdctl, for one), and what a script
# that a step calls gets (docs/runbook/FIX564.md).
#
# A file that ruby and GitHub could read differently is refused and read no
# further (FIX503). One with any character but printable ASCII and line feeds is
# refused before YAML sees it: ruby skips a byte order mark at the start of any
# line, GitHub does not, and a # after it hides the rest of the line from ruby.
# Refused too is one with a tag anywhere, with an anchor name defined twice, or
# with a key that is an alias, a list, a mapping, << or twice in its mapping, by
# its text or by the value YAML reads in it. yes: and on: are both true, ruby
# keeps the last of them, and no rule here would see the other.
#
# The scan fails closed: no ruby on PATH, ruby's yaml that cannot be
# loaded, a file that cannot be read or parsed (a syntax error, a date, which
# safe_load refuses), a missing directory, a directory with no workflow
# file, a workflow name that is not a regular file, and any non-zero ruby
# status are refusals, never a clean result. Nothing in the tree can turn
# it off: it reads no configuration and honours no marker in the files it
# checks, and RUBYOPT and RUBYLIB are cleared. A refusal prints the file,
# the reference, key, tag or anchor (printable ASCII, at most 200 characters)
# and a fixed reason, and nothing else from the file but the place of a step:
# its job, cut the same way, and the step numbers, of a deep group the first and
# the last. Of each file at most 50 refusals are printed, then the number left
# out.
#
# The self-test runs first, every time, over fixture repositories it
# writes into a mktemp -d directory: each case is one assertion with the
# verdict it expects, in the forms of the workflows on main, of GitHub's
# workflow syntax reference and of the YAML spellings libyaml accepts. A
# wrong verdict fails the run before the tree is read, so a ruby that
# misreads the files cannot pass the tree.
#
# Usage: tests/check-workflow-pins.sh               (self-test, then the tree)
#        tests/check-workflow-pins.sh --selftest    (the self-test alone)
set -eu
CDPATH='' cd "$(dirname "$0")/.."
export LC_ALL=C
unset RUBYOPT RUBYLIB
me=check-workflow-pins

case $# in
0) mode=tree ;;
1)
	case $1 in
	--selftest) mode=selftest ;;
	*) echo "usage: $0 [--selftest]" >&2; exit 2 ;;
	esac
	;;
*) echo "usage: $0 [--selftest]" >&2; exit 2 ;;
esac

tmp=$(mktemp -d "${TMPDIR:-/tmp}/wfpins.XXXXXX")
_ok=0
trap '_rc=$?; chmod -R u+rwx "${tmp:?}" 2>/dev/null; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM
# Absolute, so the fixture paths do not depend on a relative TMPDIR.
tmp=$(CDPATH='' cd "${tmp:?}" && pwd)

# The walk. ARGV: the repository root, then the workflow files relative to
# it. It prints a line for each refusal and exits 1 when it printed one,
# 3 when yaml cannot be loaded.
prog='
ME = "check-workflow-pins"
begin
  require "yaml"
rescue LoadError
  puts ME + ": ruby cannot load its yaml library; nothing was checked"
  exit 3
end
REMOTE = %r{\A[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+(/[^@]*)?@[0-9a-f]{40}\z}
IMAGE = /@sha256:[0-9a-f]{64}\z/
SHELLS = ["sh"]
PULLS = /\b(?:docker(?! run --pull=never (?!(?:\\\n|.)*--pull))|podman|buildah|skopeo)\b/
SCAN = Psych::ScalarScanner.new(Psych::ClassLoader.new)
ROOT = File.realpath(ARGV.shift)
Dir.chdir(ROOT)
MOST = 50
$bad = Hash.new(0)
$done = {}
$vals = {}.compare_by_identity

def show(v)
  return "(not a string)" unless v.is_a?(String)
  v[0, 200].scrub("?").gsub(/[^ -~]/, "?")
end

# refuse(file, v, why, at): at is the place of v, a list of its parts: the job
# and the steps down to it. Of a deep one the middle is left out. Of each file
# the first MOST are printed, and the last lines of the program count the rest.
def refuse(file, v, why, at = [])
  return if ($bad[file] += 1) > MOST
  at = at[0, 4] + ["(#{at.length - 7} more) "] + at[-3..-1] if at.length > 11
  puts ME + ": " + show(file) + ": " + at.join + show(v) + ": " + why
end

def pinned_image?(v)
  v.is_a?(String) && !v.include?("${{") && IMAGE.match?(v)
end

def image(file, v)
  refuse(file, v, "not pinned by a sha256 digest") unless pinned_image?(v)
end

# inside(path): true when the physical path of path, which exists, is in
# ROOT.
def inside(path)
  File.realpath(path).start_with?(ROOT + "/")
end

def uses(file, v)
  if !v.is_a?(String)
    refuse(file, v, "not a string")
  elsif v.start_with?("./")
    local(file, v)
  elsif v.start_with?("docker://")
    refuse(file, v, "not pinned by a sha256 digest") unless pinned_image?(v)
  elsif !REMOTE.match?(v)
    refuse(file, v, "not pinned to a 40-hex commit SHA")
  end
end

def local(file, v)
  path = File.join(".", v[2..-1])
  target = path if File.file?(path)
  target ||= ["action.yml", "action.yaml"].map { |n| File.join(path, n) }.find { |p| File.file?(p) }
  if !target
    refuse(file, v, "no action.yml or action.yaml there")
  elsif !inside(target)
    refuse(file, v, "outside the repository")
  else
    walk_file(target)
  end
end

# vals(h, name): the values of the keys of the mapping h that are name in
# any letter case; name is upper case. A key is compared by its Unicode
# upper case, so USES, Uses and uses are one key. The keys of a mapping are
# read once, however many aliases share it.
def vals(h, name)
  $vals[h] ||= h.select { |k, _| k.is_a?(String) }.group_by { |k, _| k.upcase }
  ($vals[h][name] || []).map(&:last)
end

def container(file, v)
  if v.is_a?(String)
    image(file, v)
  elsif !(v.is_a?(Hash) && !vals(v, "IMAGE").empty?)
    refuse(file, v, "neither an image nor a mapping with an image")
  end
end

def services(file, v)
  if v.is_a?(Hash)
    v.each_value { |s| container(file, s) }
  else
    refuse(file, v, "not a mapping of services")
  end
end

# docker(file, runs): every image of a Docker action is a pinned
# docker://<image>. A Dockerfile can pull images by more than its FROM
# lines, so a Dockerfile-built action is refused, not read.
def docker(file, runs)
  imgs = vals(runs, "IMAGE")
  refuse(file, nil, "a Docker action with no image") if imgs.empty?
  imgs.each do |img|
    if !img.is_a?(String)
      refuse(file, img, "a Docker action with no image")
    elsif !img.start_with?("docker://")
      refuse(file, img, "a Dockerfile-built local action is not supported; use a pinned docker:// image")
    elsif !pinned_image?(img)
      refuse(file, img, "not pinned by a sha256 digest")
    end
  end
end

# each_step(steps, at, seen): yields each step and its place (see refuse),
# those of a parallel: group in it too, at any depth. A list that aliases share
# is read once, at the first place: seen holds the lists read.
def each_step(steps, at, seen, &blk)
  return if seen[steps]
  seen[steps] = true
  steps.each_with_index do |s, i|
    next unless s.is_a?(Hash)
    here = at + [(at.length > 1 ? "parallel " : "") + "step #{i + 1}: "]
    yield s, here
    vals(s, "PARALLEL").grep(Array).each { |g| each_step(g, here, seen, &blk) }
  end
end

# check_steps(file, tree): no defaults: in the workflow or a job, and in a
# step, of a job or of an action, no shell: that is not one of SHELLS, no run:
# with no command and none that can get an image by itself.
def check_steps(file, tree)
  return unless tree.is_a?(Hash)
  owners = [["", tree]]
  vals(tree, "JOBS").grep(Hash).each { |js| js.each { |n, j| owners << ["job #{show(n.to_s)}: ", j] } }
  vals(tree, "RUNS").each { |r| owners << ["runs: ", r] }
  # A text is one object however many aliases share it, and is read once.
  empty = Hash.new { |h, v| h[v] = v.nil? || v.is_a?(String) && v.lines.all? { |l| l.match?(/\A\s*(#|\z)/) } }
  empty.compare_by_identity
  pulls = Hash.new { |h, v| h[v] = v.is_a?(String) ? v[PULLS] : nil }
  pulls.compare_by_identity
  owners.each do |at, o|
    next unless o.is_a?(Hash)
    refuse(file, "defaults", "sets the shell of every run: step under it; not allowed", [at]) unless vals(o, "DEFAULTS").empty?
    seen = {}.compare_by_identity
    vals(o, "STEPS").grep(Array).each do |steps|
      each_step(steps, [at], seen) do |s, here|
        (vals(s, "SHELL") - SHELLS).each do |v|
          refuse(file, v, "not one of the shells in use (" + SHELLS.join(", ") + ")", here + ["shell: "])
        end
        vals(s, "RUN").each do |v|
          refuse(file, "run", "every line is blank or a comment, so the step runs nothing", here) if empty[v]
          refuse(file, pulls[v], "can get an image that nothing pins; pull it with .github/scripts/pull-image.sh and start it with docker run --pull=never, that option first and no second --pull", here + ["run: "]) if pulls[v]
        end
      end
    end
  end
end

# syntax(file, stream): true when the file has no tag, no anchor name defined
# twice, and no key that is an alias, a list, a mapping, << or there twice. A
# key is compared by its text, as GitHub reads it, and by the value YAML gives
# it: yes and on are both true. It reads the syntax tree: the data that ruby
# makes of it has lost all of this.
def syntax(file, stream)
  ok = true
  bad = lambda do |n, v, why|
    refuse(file, v, why, ["line #{n.start_line + 1}: "])
    ok = false
  end
  names = {}
  stream.each do |n|
    next if n.stream? || n.document? || n.alias?
    bad[n, n.tag, "a tag, which not every reader of YAML obeys; not allowed"] if n.tag
    bad[n, n.anchor, "an anchor name defined twice; not allowed"] if n.anchor && names[n.anchor]
    names[n.anchor] = true
    next unless n.mapping?
    had = {}
    n.children.each_slice(2) do |k, _|
      next bad[k, nil, "a key that is an alias, a list or a mapping; not allowed"] unless k.scalar?
      both = [k.value, k.quoted ? k.value : SCAN.tokenize(k.value)]
      if k.value == "<<"
        bad[k, k.value, "a merge key; not allowed, write its keys out"]
      elsif both.any? { |v| had[v] }
        bad[k, k.value, "the same key twice, as text or as YAML reads it; not allowed"]
      end
      both.each { |v| had[v] = true }
    end
  end
  ok
end

def walk(file, node, seen, exempt)
  return unless node.is_a?(Hash) || node.is_a?(Array)
  return if seen[node]
  seen[node] = true
  if node.is_a?(Array)
    node.each { |e| walk(file, e, seen, exempt) }
    return
  end
  node.each do |k, v|
    case k.is_a?(String) ? k.upcase : nil
    when "USES" then uses(file, v)
    when "IMAGE" then image(file, v) unless exempt[node]
    when "CONTAINER" then container(file, v)
    when "SERVICES" then services(file, v)
    end
    walk(file, v, seen, exempt)
  end
end

def walk_file(file)
  real = File.realpath(file)
  return if $done[real]
  $done[real] = true
  src = File.read(file, encoding: "UTF-8")
  plain = src.b[/\A[ -~\n]*/n]
  if plain.length < src.bytesize
    return refuse(file, "line #{plain.count("\n") + 1}", "a character that is neither printable ASCII nor a line feed; not allowed, write it as an escape in a quoted text")
  end
  # The whole file is parsed as a stream, so a second document is read
  # too; the one document is then loaded by safe_load, which reads the
  # first.
  stream = YAML.parse_stream(src)
  if stream.children.length != 1
    return refuse(file, "(the file)", "does not hold exactly one YAML document")
  end
  # With a bad key or a tag the data is not what the file says, and a list as a
  # key can take ruby very long to load.
  return unless syntax(file, stream)
  tree = YAML.safe_load(src, permitted_classes: [], aliases: true)
  # The runs of a Docker action: docker checks their images, so the walk
  # does not check them again.
  exempt = {}.compare_by_identity
  if tree.is_a?(Hash)
    vals(tree, "RUNS").each do |runs|
      next unless runs.is_a?(Hash) && vals(runs, "USING").include?("docker")
      docker(file, runs)
      exempt[runs] = true
    end
  end
  check_steps(file, tree)
  walk(file, tree, {}.compare_by_identity, exempt)
rescue StandardError, SystemStackError => e
  refuse(file, "(the file)", "cannot be read or parsed (" + e.class.name + ")")
end

ARGV.each { |f| walk_file(f) }
$bad.each { |f, n| puts ME + ": " + show(f) + ": refusals not printed: #{n - MOST}" if n > MOST }
exit($bad.empty? ? 0 : 1)
'

# scan <root>: prints a line for each refusal in the workflow files under
# <root>/.github/workflows and the local actions they use, and returns 1
# when there is one, or when the scan cannot run: no ruby, no workflow
# file (no directory either), a workflow name that is not a regular file,
# or a ruby that fails.
scan()
{
	if ! command -v ruby > /dev/null 2>&1; then
		echo "$me: no ruby on PATH (its yaml parses the workflows); nothing was checked" >&2
		return 1
	fi
	_n=0
	_rc=0
	set -- "$1"
	for _f in "$1"/.github/workflows/* "$1"/.github/workflows/.*; do
		case ${_f##*/} in
		*.[Yy][Mm][Ll] | *.[Yy][Aa][Mm][Ll]) ;;
		*) continue ;;
		esac
		_n=$((_n + 1))
		if [ ! -f "$_f" ]; then
			echo "$me: ${_f#"$1"/}: not a regular file; it was not checked" >&2
			_rc=1
			continue
		fi
		set -- "$@" "${_f#"$1"/}"
	done
	if [ "$_n" -eq 0 ]; then
		echo "$me: .github/workflows: no .yml or .yaml file (or no such directory); nothing was checked" >&2
		return 1
	fi
	_s=0
	ruby --disable-gems -e "$prog" -- "$@" >&2 || _s=$?
	if [ "$_s" -gt 1 ]; then
		echo "$me: ruby failed (status $_s); the workflows were not checked" >&2
	fi
	[ "$_s" -eq 0 ] || _rc=1
	return "$_rc"
}

selftest()
{
	# A commit SHA and an image digest as they are pinned on main, and
	# one-character mutations of each.
	sha=3d3c42e5aac5ba805825da76410c181273ba90b1
	sha39=${sha%?}
	sha41=${sha}0
	shauc=3D${sha#3d}
	dig=2d46f43b677a047cfab870549eea0d83d0a9bea2f55b3f481efc901043916c2a
	dig63=${dig%?}
	dig65=${dig}0
	diguc=2D${dig#2d}
	failed=0

	# wf <repo> <file> <line>...: a workflow <repo>/.github/workflows/<file>
	# in the shape of .github/workflows/macos.yml, with <line>s as its jobs.
	wf()
	{
		mkdir -p "${tmp:?}/$1/.github/workflows"
		_wd=$1
		_wf=$2
		shift 2
		printf '%s\n' 'name: Fixture' 'run-name: fixture' 'on:' '  push:' \
			'    branches:' "      - 'main'" '  pull_request:' '    types:' \
			'      - opened' '      - synchronize' 'jobs:' "$@" \
			> "${tmp:?}/$_wd/.github/workflows/$_wf"
	}

	# step <repo> <line>...: a workflow whose one job runs the step <line>s.
	step()
	{
		_sd=$1
		shift
		wf "$_sd" w.yml '  build_macos_aarch64:' '    runs-on: macos-latest' \
			'    permissions:' '      contents: read' '    steps:' "$@"
	}

	# act <repo> <file> <line>...: the action file <repo>/<file>.
	act()
	{
		mkdir -p "${tmp:?}/$1/${2%/*}"
		_ad=$1
		_af=$2
		shift 2
		printf '%s\n' "$@" > "${tmp:?}/$_ad/$_af"
	}

	# A composite action whose one step is <line>.
	comp()
	{
		act "$1" "$2" 'name: Fixture action' 'description: fixture' 'runs:' \
			'  using: composite' '  steps:' "$3"
	}

	# expect <accept|refuse> <case> <repo>: one assertion.
	expect()
	{
		if (scan "$tmp/$3") > /dev/null 2>&1; then
			_got=accept
		else
			_got=refuse
		fi
		if [ "$_got" != "$1" ]; then
			echo "$me: selftest: $2: expected $1, got $_got" >&2
			failed=1
		fi
	}

	pinstep="      uses: actions/checkout@$sha"
	pincomp="    - uses: actions/checkout@$sha"

	# Actions, in the forms of macos.yml on main and of
	# GitHub's workflow syntax reference.
	step sha '    - name: Check out repository code' "$pinstep"
	expect accept "uses: actions/checkout@<40 hex>" sha
	step shacomment '    - name: Check out repository code' "$pinstep # v7.0.1"
	expect accept "uses: actions/checkout@<40 hex> # v7.0.1" shacomment
	step dquote "      - uses: \"actions/checkout@$sha\""
	expect accept "- uses: \"actions/checkout@<40 hex>\"" dquote
	step squote "      - uses: 'actions/checkout@$sha'"
	expect accept "- uses: 'actions/checkout@<40 hex>'" squote
	step tag '    - name: Check out repository code' '      uses: actions/checkout@v7'
	expect refuse "uses: actions/checkout@v7" tag
	step sha39 "      - uses: actions/checkout@$sha39"
	expect refuse "uses: actions/checkout@<39 hex>" sha39
	step sha41 "      - uses: actions/checkout@$sha41"
	expect refuse "uses: actions/checkout@<41 hex>" sha41
	step shauc "      - uses: actions/checkout@$shauc"
	expect refuse "uses: actions/checkout@<40 hex, one uppercase>" shauc
	step noref '    - name: Check out repository code' '      uses: actions/checkout'
	expect refuse "uses: actions/checkout (no ref)" noref
	step local '    - name: Local action' '      uses: ./.github/actions/x'
	comp local .github/actions/x/action.yml "$pincomp"
	expect accept "uses: ./.github/actions/x (a pinned composite action)" local
	step dollar '      - uses: $/.github/actions/hello-world-action'
	comp dollar .github/actions/hello-world-action/action.yml "$pincomp"
	expect refuse "- uses: \$/.github/actions/hello-world-action" dollar
	step dollarsha "      - uses: \$/.github/actions/x@$sha"
	expect refuse "- uses: \$/.github/actions/x@<40 hex>" dollarsha
	wf reusable w.yml '  call-workflow:' \
		"    uses: octo-org/this-repo/.github/workflows/workflow-1.yml@$sha"
	expect accept "uses: owner/repo/.github/workflows/x.yml@<40 hex>" reusable
	wf reusablemain w.yml '  call-workflow:' \
		'    uses: octo-org/this-repo/.github/workflows/workflow-1.yml@main'
	expect refuse "uses: owner/repo/.github/workflows/x.yml@main" reusablemain
	step docker '      - name: Docker action' "        uses: docker://debian@sha256:$dig"
	expect accept "uses: docker://debian@sha256:<64 hex>" docker
	step dockertag '      - name: Docker action' '        uses: docker://debian:testing'
	expect refuse "uses: docker://debian:testing" dockertag
	step commented '    # uses: actions/checkout@v7' '    - name: Check out repository code' \
		"$pinstep"
	expect accept "# uses: actions/checkout@v7 (a comment)" commented
	step runline '    - name: Show the step' '      run: |' '        echo "uses: actions/checkout@v7"' \
		'        uses: actions/checkout@v7'
	expect accept "run: | with uses: lines in the script (not a key)" runline
	step usesmap '      - uses:' '          name: actions/checkout@v7'
	expect refuse "uses: with a mapping as its value" usesmap

	# Every spelling of the key that libyaml reads as uses. A tagged key and an
	# alias as a key are refused for that (kalias and ktag below).
	step qkey "      - \"uses\": actions/checkout@v7"
	expect refuse "- \"uses\": actions/checkout@v7 (a quoted key)" qkey
	wf flowseq w.yml '  build:' '    runs-on: macos-latest' '    steps: [uses: actions/checkout@v7]'
	expect refuse "steps: [uses: actions/checkout@v7]" flowseq
	step complex '      - ? uses' '        : actions/checkout@v7'
	expect refuse "- ? uses / : actions/checkout@v7 (a complex key)" complex
	step anchor '      - &k uses: actions/checkout@v7'
	expect refuse "- &k uses: actions/checkout@v7 (an anchored key)" anchor
	step flowcomplex '      - { ? uses : actions/checkout@v7 }'
	expect refuse "- { ? uses : actions/checkout@v7 }" flowcomplex
	step flow "      - { name: Check out repository code, uses: actions/checkout@$sha }"
	expect accept "a pinned step in a flow mapping" flow
	step flowbad '      - { name: Check out repository code, uses: actions/checkout@v7 }'
	expect refuse "an unpinned step in a flow mapping" flowbad

	# Images, in the forms that cppcheck.yml had until FIX564 and of
	# the container and services sections of the syntax reference.
	cjob()
	{
		_cd=$1
		shift
		wf "$_cd" w.yml '  cppcheck:' '    name: Cppcheck' '    runs-on: ubuntu-latest' \
			"$@" '    permissions:' '      contents: read' '    steps:' \
			'    - name: Check out repository code' "$pinstep"
	}
	cjob ctag '    container:' '      image: debian:testing'
	expect refuse "container: image: debian:testing" ctag
	cjob cdig '    container:' '      # The tag is in the comment.' \
		"      image: debian@sha256:$dig  # debian:testing" \
		'      env:' '        NODE_ENV: development'
	expect accept "container: image: debian@sha256:<64 hex>" cdig
	cjob cstr '    container: debian:testing'
	expect refuse "container: debian:testing" cstr
	cjob cstrdig "    container: debian@sha256:$dig"
	expect accept "container: debian@sha256:<64 hex>" cstrdig
	cjob cdig63 '    container:' "      image: debian@sha256:$dig63"
	expect refuse "container: image: debian@sha256:<63 hex>" cdig63
	cjob cdig65 '    container:' "      image: debian@sha256:$dig65"
	expect refuse "container: image: debian@sha256:<65 hex>" cdig65
	cjob cdiguc '    container:' "      image: debian@sha256:$diguc"
	expect refuse "container: image: debian@sha256:<64 hex, one uppercase>" cdiguc
	cjob cnext '    container:' '      debian:testing'
	expect refuse "container: with the image on the next line" cnext
	cjob ccomment '    container:  # the image is pinned below' "      image: debian@sha256:$dig"
	expect accept "container: # a comment, the pinned mapping below" ccomment
	cjob cnoimage '    container:' '      image:' '      env:' '        NODE_ENV: development'
	expect refuse "container: image: with no value" cnoimage
	cjob cnokey '    container:' '      env:' '        NODE_ENV: development'
	expect refuse "container: a mapping with no image key" cnokey
	cjob cseq '    container: [debian]'
	expect refuse "container: a sequence" cseq
	cjob cexpr '    container:' "      image: \${{vars.REGISTRY}}/debian@sha256:$dig"
	expect refuse "container: image: \${{vars.REGISTRY}}/debian@sha256:<64 hex>" cexpr
	cjob svc '    services:' '      nginx:' '        image: nginx' '        ports:' \
		'          - 8080:80'
	expect refuse "services: nginx: image: nginx" svc
	cjob svcdig '    services:' '      nginx:' "        image: nginx@sha256:$dig" \
		'        ports:' '          - 8080:80'
	expect accept "services: nginx: image: nginx@sha256:<64 hex>" svcdig
	cjob svcstr '    services:' '      redis: redis:7'
	expect refuse "services: redis: redis:7 (the string form)" svcstr
	cjob svcstrdig '    services:' "      redis: redis@sha256:$dig"
	expect accept "services: redis: redis@sha256:<64 hex>" svcstrdig
	cjob svcexpr '    services: ${{ fromJSON(vars.SVC) }}'
	expect refuse "services: \${{ fromJSON(vars.SVC) }}" svcexpr
	step input '    - name: Scan an image' "$pinstep" '      with:' '        image: debian:testing'
	expect refuse "an action input image: debian:testing" input

	# The forms of cppcheck.yml since FIX564: the image in an env: key, pulled
	# by a script and started by docker run --pull=never.
	cjob envimg '    env:' "      IMAGE: debian@sha256:$dig # debian:testing"
	expect accept "env: IMAGE: debian@sha256:<64 hex>" envimg
	cjob envimgtag '    env:' '      IMAGE: debian:testing'
	expect refuse "env: IMAGE: debian:testing" envimgtag
	step stepenvtag '    - name: Pull' '      env:' '        IMAGE: debian:testing' \
		'      run: sh .github/scripts/pull-image.sh "$IMAGE"'
	expect refuse "a step's env: IMAGE: debian:testing" stepenvtag
	step dnever '    - run: |' '        docker run --pull=never --rm "$PULLED_IMAGE" true'
	expect accept "run: docker run --pull=never" dnever
	step dpull '    - run: |' '        echo first' '        docker pull debian:testing'
	expect refuse "run: docker pull" dpull
	step drun '    - run: docker run --rm debian:testing true'
	expect refuse "run: docker run without --pull=never" drun
	step dsecond '    - run: |' '        docker run --pull=never --rm "$PULLED_IMAGE" true' \
		'        /usr/bin/docker build .'
	expect refuse "run: docker build after a docker run --pull=never" dsecond
	step dtwice '    - run: docker run --pull=never --rm --pull=always debian:testing true'
	expect refuse "run: docker run --pull=never and a second --pull" dtwice
	step dtwiceline '    - run: |' '        docker run --pull=never --rm \' '          --pull always debian:testing true'
	expect refuse "the same with the second --pull on a continued line" dtwiceline
	step dtwo '    - run: |' '        docker run --pull=never "$PULLED_IMAGE" true' \
		'        docker run --pull=never "$PULLED_IMAGE" true'
	expect accept "run: two commands with docker run --pull=never" dtwo
	step dother '    - run: podman run debian:testing true'
	expect refuse "run: podman run" dother
	step dlocal '      - uses: ./.github/actions/x'
	comp dlocal .github/actions/x/action.yml '    - run: docker pull debian:testing'
	expect refuse "a local action whose run: is docker pull" dlocal

	# Forms the old line scan could not read; the parser reads them.
	step twoword "      - uses: actions/checkout@$sha v7.0.1"
	expect refuse "uses: with a second word after the reference" twoword
	step unclosed "      - uses: \"actions/checkout@$sha"
	expect refuse "uses: with an unclosed quote (a parse error)" unclosed
	step nextline '      - uses:' "          actions/checkout@$sha"
	expect accept "uses: with the pinned reference on the next line" nextline
	step nextlinebad '      - uses:' '          actions/checkout@v7'
	expect refuse "uses: with an unpinned reference on the next line" nextlinebad
	step date '    - name: Check out repository code' "$pinstep" '      with:' \
		'        since: 2001-12-14'
	expect refuse "a value safe_load refuses (a date)" date
	step recursive '    - name: Check out repository code' "$pinstep" '      with:' \
		'        list: &a [x, *a]'
	expect accept "a pinned file with a recursive alias (the walk ends)" recursive

	# Local actions and reusable workflows in this repository.
	step localyaml '      - uses: ./.github/actions/y'
	comp localyaml .github/actions/y/action.yaml "$pincomp"
	expect accept "uses: ./.github/actions/y (action.yaml)" localyaml
	step localbad '      - uses: ./.github/actions/x'
	comp localbad .github/actions/x/action.yml '    - uses: actions/checkout@v7'
	expect refuse "a local composite action with an unpinned uses:" localbad
	step localmissing '      - uses: ./.github/actions/none'
	expect refuse "a local action with no action file" localmissing
	step dotdot/repo '      - uses: ./../outside'
	comp dotdot outside/action.yml "$pincomp"
	expect refuse "uses: ./../outside (out of the repository by ..)" dotdot/repo
	step symout/repo '      - uses: ./.github/actions/out'
	comp symout elsewhere/action.yml "$pincomp"
	mkdir -p "${tmp:?}/symout/repo/.github/actions"
	ln -s "${tmp:?}/symout/elsewhere" "${tmp:?}/symout/repo/.github/actions/out"
	expect refuse "a local action that is a symbolic link out of the repository" symout/repo
	step cycle '      - uses: ./.github/actions/a'
	comp cycle .github/actions/a/action.yml '    - uses: ./.github/actions/b'
	comp cycle .github/actions/b/action.yml '    - uses: ./.github/actions/a'
	expect accept "two local actions that use each other (the walk ends)" cycle
	wf calls w.yml '  call-workflow-2-in-local-repo:' '    uses: ./.github/workflows/called.yml'
	wf calls called.yml '  build:' '    runs-on: macos-latest' '    steps:' "$pinstep"
	expect accept "uses: ./.github/workflows/called.yml (a local reusable workflow)" calls

	# Local Docker actions.
	dact()
	{
		_dr=$1
		shift
		step "$_dr" '      - uses: ./.github/actions/d'
		act "$_dr" .github/actions/d/action.yml 'name: Fixture action' 'description: fixture' \
			'runs:' '  using: docker' "$@"
	}
	dact dhub "  image: docker://debian@sha256:$dig"
	expect accept "a Docker action, image: docker://debian@sha256:<64 hex>" dhub
	dact dhubtag '  image: docker://debian:testing'
	expect refuse "a Docker action, image: docker://debian:testing" dhubtag
	dact dnone '  env:' '    X: y'
	expect refuse "a Docker action with no image" dnone
	dact dnull '  image:'
	expect refuse "a Docker action, image: with no value" dnull
	# A Dockerfile-built action is refused, whatever the Dockerfile holds.
	dact dfpath '  image: build/Dockerfile'
	expect refuse "a Docker action, image: build/Dockerfile (a Dockerfile path)" dfpath
	dact dfpin '  image: Dockerfile'
	printf '%s\n' "FROM debian@sha256:$dig" > "${tmp:?}/dfpin/.github/actions/d/Dockerfile"
	expect refuse "a Docker action, image: Dockerfile, its FROM pinned" dfpin
	dact dfbare "  image: debian@sha256:$dig"
	expect refuse "a Docker action, image: debian@sha256:<64 hex> (no docker://)" dfbare
	step dupper '      - uses: ./.github/actions/d'
	act dupper .github/actions/d/action.yml 'name: Fixture action' 'description: fixture' \
		'RUNS:' '  USING: docker' "  IMAGE: debian@sha256:$dig"
	expect refuse "a Docker action, RUNS: USING: docker IMAGE: debian@sha256:<64 hex>" dupper
	dact dimage "  Image: docker://debian@sha256:$dig"
	expect accept "a Docker action, Image: docker://debian@sha256:<64 hex>" dimage

	# Every key the walk compares, in any letter case.
	step kuses '      - USES: actions/checkout@v7'
	expect refuse "- USES: actions/checkout@v7" kuses
	step kusespin "      - USES: actions/checkout@$sha"
	expect accept "- USES: actions/checkout@<40 hex>" kusespin
	cjob kimage '    container:' '      Image: debian:testing'
	expect refuse "container: Image: debian:testing" kimage
	cjob kimagepin '    container:' "      Image: debian@sha256:$dig"
	expect accept "container: Image: debian@sha256:<64 hex>" kimagepin
	cjob kcontainer '    CONTAINER: debian:testing'
	expect refuse "CONTAINER: debian:testing" kcontainer
	cjob kservices '    Services:' '      redis: redis:7'
	expect refuse "Services: redis: redis:7" kservices

	# The shell of a run: step (FIX495). says <case> <repo> <line>: the scan
	# prints that one line.
	says()
	{
		_out=$( (scan "$tmp/$2") 2>&1) || :
		if [ "$_out" != "$me: $3" ]; then
			echo "$me: selftest: $1: not refused for its own reason, but: ${_out:-accepted}" >&2
			failed=1
		fi
	}
	wfy=.github/workflows/w.yml
	job="$wfy: job build_macos_aarch64"
	runit='    - run: scripts/ci-checks.sh'
	nop='shell: "true {0}"'
	all='sets the shell of every run: step under it; not allowed'
	other='not one of the shells in use (sh)'
	step shsh "$runit" '      shell: sh' '      env:' '        SHELL: /bin/zsh' \
		"$pincomp" '      with:' '        shell: zsh' '        defaults: none'
	expect accept "shell: sh, and shell and defaults as names of other things" shsh
	step dtop "$runit" 'defaults:' '  run:' "    $nop"
	says "defaults: at the top of a workflow" dtop "$wfy: defaults: $all"
	step djob "$runit" '    defaults:' '      run:' "        $nop"
	says "defaults: in a job" djob "$wfy: job build_macos_aarch64: defaults: $all"
	step dkey "$runit" '"DEFAULTS": { run: { shell: sh } }'
	says "\"DEFAULTS\": in a flow mapping" dkey "$wfy: defaults: $all"
	step snop "$pincomp" "$runit" "      $nop"
	says "shell: on a step" snop "$wfy: job build_macos_aarch64: step 2: shell: true {0}: $other"
	step sbash "$runit" '      "Shell": bash'
	says "\"Shell\": bash on a step" sbash "$wfy: job build_macos_aarch64: step 1: shell: bash: $other"
	step snull "$runit" '      shell:'
	says "shell: with no value" snull "$wfy: job build_macos_aarch64: step 1: shell: (not a string): $other"
	wf salias w.yml '  a:' '    runs-on: macos-latest' '    steps: &s' "$runit" "      $nop" \
		'  b:' '    runs-on: macos-latest' '    steps: *s'
	says "a list of steps that two jobs share, named for each" salias "$wfy: job a: step 1: shell: true {0}: $other
$me: $wfy: job b: step 1: shell: true {0}: $other"
	step sact '    - uses: ./.github/actions/x'
	comp sact .github/actions/x/action.yml "    - { run: scripts/ci-checks.sh, $nop }"
	says "shell: on a step of a local action" sact "./.github/actions/x/action.yml: runs: step 1: shell: true {0}: $other"
	step spar '    - parallel:' '      - run: scripts/ci-checks.sh' "        $nop"
	says "shell: on a step of a parallel group" spar "$wfy: job build_macos_aarch64: step 1: parallel step 1: shell: true {0}: $other"
	step snest "$pincomp" '    - parallel:' '      - run: x' '      - Parallel:' "        - { run: x, $nop }"
	says "shell: on a step of a group in a group" snest "$wfy: job build_macos_aarch64: step 2: parallel step 2: parallel step 1: shell: true {0}: $other"

	# Lists of steps that aliases share (FIX503). Each line is one visit: with
	# two aliases a level, the paths to the one step are 1 + 2 + 4.
	step spaths "    - parallel: &a [{ run: x, $nop }]" \
		'    - parallel: &b [{ parallel: *a }, { parallel: *a }]' \
		'    - parallel: [{ parallel: *b }, { parallel: *b }]'
	says "a step on seven paths of aliases, read once" spaths "$job: step 1: parallel step 1: shell: true {0}: $other"
	step stwin "    - parallel: [{ run: x, $nop }]" "    - parallel: [{ run: x, $nop }]"
	says "two groups that say the same, neither skipped" stwin "$job: step 1: parallel step 1: shell: true {0}: $other
$me: $job: step 2: parallel step 1: shell: true {0}: $other"
	step sloop "    - parallel: &a [{ parallel: *a }, { run: x, $nop }]"
	says "a group that holds itself" sloop "$job: step 1: parallel step 2: shell: true {0}: $other"

	# A run: with no command (FIX503).
	none='every line is blank or a comment, so the step runs nothing'
	step rfold "$pincomp" '    - name: Unit tests' '      run: >' \
		'        # tests/unit against the q2ded objects.' '        make -j3 test'
	says "run: > that folds the command into the comment" rfold "$job: step 2: run: $none"
	step rblank '    - "Run": "\n \t\n\t # make\n  "'
	says "\"Run\": blank lines and an indented comment" rblank "$job: step 1: run: $none"
	step rnull '    - run: # make'
	says "run: with no value" rnull "$job: step 1: run: $none"
	step ract '    - uses: ./.github/actions/x'
	comp ract .github/actions/x/action.yml '    - run: "# make"'
	says "a comment as the run: of a local action" ract "./.github/actions/x/action.yml: runs: step 1: run: $none"
	step rpar "$pincomp" '    - parallel:' '      - run: x' '      - parallel:' '        - run: "# make"'
	says "a comment as the run: of a group in a group" rpar "$job: step 2: parallel step 2: parallel step 1: run: $none"
	# Of a deep place the middle is left out, never the step; a long name is cut.
	_deep='{ run: x }, { run: "# make" }'
	for _i in 1 2 3 4 5 6 7 8 9 10 11 12; do _deep="{ parallel: [$_deep] }"; done
	step rdeep "    - $_deep"
	_p='parallel step 1: '
	says "a comment as the run: of a step twelve groups deep" rdeep "$job: step 1: $_p$_p(7 more) $_p${_p}parallel step 2: run: $none"
	_x=$(printf '%200s' '' | tr ' ' x)
	wf rname w.yml "  $_x$_x:" '    steps:' '    - run: "# make"'
	says "a job with a name of 400 characters" rname "$wfy: job $_x: step 1: run: $none"
	# What aliases share is read once: a ruby that counts the calls on a text of
	# more than 200 characters, for two jobs that share three steps.
	mkdir -p "${tmp:?}/count"
	printf '%s\n' 'n = Hash.new(0)' 'String.prepend(Module.new { %i[lines scrub upcase].each { |m|' \
		'  define_method(m) { |*a| n[m] += 1 if size > 200; super(*a) } } })' \
		'at_exit { puts "check-workflow-pins: " + n.sort.join(" ") }' > "${tmp:?}/count/c.rb"
	printf '%s\n' '#!/bin/sh' "exec \"$(command -v ruby)\" -r \"$tmp/count/c.rb\" \"\$@\"" > "${tmp:?}/count/ruby"
	chmod 755 "${tmp:?}/count/ruby"
	wf rcount w.yml "  a: { steps: &s [&r { run: &t $_x$_x, y$_x: x }, *r, { run: *t, shell: $_x$_x }] }" '  b: { steps: *s }'
	(PATH=$tmp/count:$PATH; says "a text and a key that aliases share, each read once" rcount "$wfy: job a: step 3: shell: $_x: $other
$me: $wfy: job b: step 3: shell: $_x: $other
$me: lines 1 upcase 2"; exit "$failed") || failed=1
	# A comment before a command, run as the name of other things, and what a
	# shell reads as nothing but the rule does not (docs/runbook/FIX503.md).
	step rkeep '    - run: |' '        # A comment \' '' '        make' '    - run: >-' '        make' '        # test' \
		"$pincomp" '      with:' '        run: "# x"' '      env: { run: }' \
		'    - run: ":"' '    - run: true' '    - run: "\\\n# make"' '    - run: ": <<E\n# make\nE"'
	expect accept "run: with a line that is no comment" rkeep

	# The keys (FIX503).
	twice='the same key twice, as text or as YAML reads it; not allowed'
	merge='a merge key; not allowed, write its keys out'
	plain='a key that is an alias, a list or a mapping; not allowed'
	tagged='a tag, which not every reader of YAML obeys; not allowed'
	step kstep "$runit" "      $nop" '      "shell": sh'
	says "shell: twice on a step" kstep "$wfy: line 19: shell: $twice"
	step kjob "$runit" '    steps:' "$pincomp"
	says "steps: twice in a job" kjob "$wfy: line 18: steps: $twice"
	step kfile "$runit" 'jobs: {}'
	says "jobs: twice in a workflow" kfile "$wfy: line 18: jobs: $twice"
	step kact '    - uses: ./.github/actions/x'
	comp kact .github/actions/x/action.yml "    - { run: x, $nop, shell: sh }"
	says "shell: twice on a step of a local action" kact "./.github/actions/x/action.yml: line 6: shell: $twice"
	step kmerge "    - &r { run: x, $nop }" '    - { "<<": *r, shell: sh }' '    - { <<: *r, shell: sh }'
	says "a merge key, quoted and plain" kmerge "$wfy: line 18: <<: $merge
$me: $wfy: line 19: <<: $merge"
	step kalias "    - { name: &k shell, $nop, *k : sh }"
	says "an alias as a key" kalias "$wfy: line 17: (not a string): $plain"
	step klist '    - { run: x, [shell]: sh }'
	says "a list as a key" klist "$wfy: line 17: (not a string): $plain"
	wf kvalue w.yml '  yes:' '    steps:' '    - uses: actions/checkout@v7' '  on:' '    steps:' "$runit"
	says "jobs yes: and on:, both true for YAML" kvalue "$wfy: line 15: on: $twice"
	step kvalues "$runit" '      env: { no: a, Off: a, ~: a, Null: a, ? : a, 8: a, 010: a, 0x8: a, "8": a, 1.0: a, 1.00: a }'
	says "keys with one value, each in another spelling" kvalues "$wfy: line 18: Off: $twice
$me: $wfy: line 18: Null: $twice
$me: $wfy: line 18: : $twice
$me: $wfy: line 18: 010: $twice
$me: $wfy: line 18: 0x8: $twice
$me: $wfy: line 18: 8: $twice
$me: $wfy: line 18: 1.00: $twice"
	step kquote "$runit" '"on": push'
	says "on: and \"on\":, one text" kquote "$wfy: line 18: on: $twice"
	step kcase "$runit" '      env: { Path: a, PATH: a, x: "<<", yes: a, "true": a, "": a, ~: a, 1: a, 1.0: a }' \
		'    - { run: x, &k shell: sh }' '    - run: |' '        cat <<E' '        <<: x' '        E'
	expect accept "keys that differ in letter case or in value, a key with an anchor, and << as text" kcase

	step kboth '    - { run: x, shell: sh, Shell: bash }' '    - { run: x, Shell: bash, shell: sh }' \
		'    - { run: x, Run: "# y" }' '    - { Run: "# y", run: x }' \
		'    - { parallel: [{ run: x }], Parallel: [{ run: "# y" }] }' \
		'    - { Parallel: [{ run: "# y" }], parallel: [{ run: x }] }' \
		'  b: { steps: [{ run: x }], Steps: [{ run: "# y" }] }' '  c: { Steps: [{ run: "# y" }], steps: [{ run: x }] }'
	says "keys that differ in letter case, the values of both read" kboth "$job: step 1: shell: bash: $other
$me: $job: step 2: shell: bash: $other
$me: $job: step 3: run: $none
$me: $job: step 4: run: $none
$me: $job: step 5: parallel step 1: run: $none
$me: $job: step 6: parallel step 1: run: $none
$me: $wfy: job b: step 1: run: $none
$me: $wfy: job c: step 1: run: $none"

	# No tag, and no anchor name defined twice (FIX503).
	wf tlist w.yml '  a:' '    steps: !!omap' '    - name: x' '      uses: actions/checkout@v7' '      if: true'
	says "steps: !!omap, which hides the uses: from ruby" tlist "$wfy: line 13: tag:yaml.org,2002:omap: $tagged"
	step tmap '    - !ruby/object:Object { run: x }'
	says "a tag on a mapping, refused before ruby loads it" tmap "$wfy: line 17: !ruby/object:Object: $tagged"
	step tval '    - run: !!str make'
	says "a tag on a value" tval "$wfy: line 17: tag:yaml.org,2002:str: $tagged"
	step ktag "    - { run: x, $nop, !!binary c2hlbGw= : sh }"
	says "a tag on a key: shell: in base64" ktag "$wfy: line 17: tag:yaml.org,2002:binary: $tagged"
	step atwice '    - &r { run: x }' '    - *r' '    - *r' '    - &r { run: y }'
	says "an anchor name defined twice" atwice "$wfy: line 20: r: an anchor name defined twice; not allowed"

	# No character but printable ASCII and line feeds (FIX503): each of these in
	# a comment, which goes on in a second one where the character ends the line.
	odd='a character that is neither printable ASCII nor a line feed; not allowed, write it as an escape in a quoted text'
	for _c in '\t' '\r' '\r\n' '\0177' '\0302\0205' '\0342\0200\0250' '\0377'; do
		step char "$runit" "$(printf '    - run: x # a%b# b' "$_c")"
		says "a comment with the character ${_c##*\\}" char "$wfy: line 18: $odd"
	done
	mkdir -p "${tmp:?}/bom/.github/workflows"
	printf '\357\273\277on: push\n' > "${tmp:?}/bom/$wfy"
	says "a byte order mark at the start of a file" bom "$wfy: line 1: $odd"
	wf bomline w.yml '  a:' '    steps: [ { run: make, env: { A:' \
		"$(printf '\357\273\277')#}, name: x }, { uses: actions/checkout@v7 }, { run: '# make', env: { B: c" '     } } ]'
	says "a byte order mark at the start of a line, which hides two steps from ruby" bomline "$wfy: line 14: $odd"
	step escape '    - { run: "make\t\r", name: "caf\u00E9 \x7F \N \L \uFEFF" }'
	expect accept "such characters as escapes in a quoted text" escape

	# Of each file at most 50 refusals are printed, and the number left out:
	# v.yml has 50 and w.yml 60.
	_s=$(printf '{ run: x, shell: bash }, %.0s' 1 2 3 4 5 6 7 8 9 10)
	set -- "  a: { steps: &s [$_s] }" '  b: { steps: *s }' '  c: { steps: *s }' '  d: { steps: *s }' '  e: { steps: *s }'
	wf bound v.yml "$@"
	wf bound w.yml "$@" '  f: { steps: *s }'
	expect refuse "more refusals than are printed" bound
	_out=$( (scan "$tmp/bound") 2>&1 | sed 's/ job .*//' | sort | uniq -c | sed 's/^ *//') || :
	if [ "$_out" != "50 $me: .github/workflows/v.yml:
50 $me: $wfy:
1 $me: $wfy: refusals not printed: 10" ]; then
		echo "$me: selftest: 50 and 60 refusals in two files printed something else: $_out" >&2
		failed=1
	fi

	# A file is one YAML document.
	mkdir -p "${tmp:?}/multidoc/.github/workflows"
	printf '%s\n' 'on: push' 'jobs: {}' '---' 'jobs:' '  build:' '    runs-on: macos-latest' \
		'    steps:' '    - uses: actions/checkout@v7' > "${tmp:?}/multidoc/.github/workflows/w.yml"
	expect refuse "jobs: {}, then ---, then an unpinned uses: (a second document)" multidoc
	mkdir -p "${tmp:?}/nodoc/.github/workflows"
	: > "${tmp:?}/nodoc/.github/workflows/w.yml"
	expect refuse "an empty file (no document)" nodoc
	step leaddoc '    - name: Check out repository code' "$pinstep"
	{ printf '%s\n' '---'; cat "${tmp:?}/leaddoc/.github/workflows/w.yml"; } \
		> "${tmp:?}/leaddoc/.github/workflows/w.yml.new"
	mv "${tmp:?}/leaddoc/.github/workflows/w.yml.new" "${tmp:?}/leaddoc/.github/workflows/w.yml"
	expect accept "a pinned file that starts with ---" leaddoc

	# The directory, the file names and the files.
	mkdir -p "${tmp:?}/nowf/.github/workflows"
	printf '%s\n' 'not a workflow' > "${tmp:?}/nowf/.github/workflows/README.md"
	expect refuse "a directory with no .yml or .yaml file" nowf
	expect refuse "a missing directory" missing
	step unreadable '    - name: Check out repository code' "$pinstep"
	chmod 000 "${tmp:?}/unreadable/.github/workflows/w.yml"
	if [ -r "${tmp:?}/unreadable/.github/workflows/w.yml" ]; then
		[ "${CHECK_WORKFLOW_PINS_REQUIRE:-0}" != 1 ] || { echo "$me: selftest: CHECK_WORKFLOW_PINS_REQUIRE=1 and this user reads a mode 000 file" >&2; failed=1; }
		echo "$me: selftest: the unreadable-file case is skipped: this user reads a mode 000 file" >&2
	else
		expect refuse "a file the scan cannot read" unreadable
	fi
	step notfile '    - name: Check out repository code' "$pinstep"
	mkdir -p "${tmp:?}/notfile/.github/workflows/d.yml"
	expect refuse "a .yml that is not a regular file" notfile
	step yaml '    - name: Check out repository code' "$pinstep"
	mv "${tmp:?}/yaml/.github/workflows/w.yml" "${tmp:?}/yaml/.github/workflows/w.yaml"
	expect accept "a pinned .yaml file alone" yaml
	step mixyaml '    - name: Check out repository code' "$pinstep"
	wf mixyaml bad.yaml '  build:' '    runs-on: macos-latest' '    steps:' \
		'    - uses: actions/checkout@v7'
	expect refuse "an unpinned .yaml beside a pinned .yml" mixyaml
	step mixyml '    - name: Check out repository code' "$pinstep"
	mv "${tmp:?}/mixyml/.github/workflows/w.yml" "${tmp:?}/mixyml/.github/workflows/w.yaml"
	wf mixyml bad.yml '  build:' '    runs-on: macos-latest' '    steps:' \
		'    - uses: actions/checkout@v7'
	expect refuse "an unpinned .yml beside a pinned .yaml" mixyml
	step upper '    - name: Check out repository code' "$pinstep"
	wf upper BAD.YML '  build:' '    runs-on: macos-latest' '    steps:' \
		'    - uses: actions/checkout@v7'
	expect refuse "an unpinned .YML" upper
	step dot '    - name: Check out repository code' "$pinstep"
	wf dot .bad.yml '  build:' '    runs-on: macos-latest' '    steps:' \
		'    - uses: actions/checkout@v7'
	expect refuse "an unpinned dot-file .yml" dot

	# No ruby, a ruby without its yaml, and a failing ruby are failed
	# scans, never clean ones.
	mkdir -p "${tmp:?}/noruby" "${tmp:?}/shim" "${tmp:?}/noyaml/lib"
	if (PATH=$tmp/noruby; scan "$tmp/sha") > /dev/null 2>&1; then
		echo "$me: selftest: no ruby on PATH: expected refuse, got accept" >&2
		failed=1
	fi
	printf '%s\n' '#!/bin/sh' 'exit 2' > "${tmp:?}/shim/ruby"
	chmod 755 "${tmp:?}/shim/ruby"
	if (PATH=$tmp/shim:$PATH; scan "$tmp/sha") > /dev/null 2>&1; then
		echo "$me: selftest: a failing ruby: expected refuse, got accept" >&2
		failed=1
	fi
	printf '%s\n' 'raise LoadError, "no yaml here"' > "${tmp:?}/noyaml/lib/yaml.rb"
	printf '%s\n' '#!/bin/sh' "exec \"$(command -v ruby)\" -I \"$tmp/noyaml/lib\" \"\$@\"" \
		> "${tmp:?}/noyaml/ruby"
	chmod 755 "${tmp:?}/noyaml/ruby"
	if (PATH=$tmp/noyaml:$PATH; scan "$tmp/sha") > /dev/null 2>&1; then
		echo "$me: selftest: a ruby that cannot load yaml: expected refuse, got accept" >&2
		failed=1
	fi

	# A refusal names the file and the reference, and nothing else from
	# the file.
	_out=$( (scan "$tmp/tag") 2>&1) || :
	_want="$me: .github/workflows/w.yml: actions/checkout@v7: not pinned to a 40-hex commit SHA"
	if [ "$_out" != "$_want" ]; then
		echo "$me: selftest: the refusal of uses: actions/checkout@v7 printed something else" >&2
		failed=1
	fi
	# A Dockerfile-built action is refused once, with its fixed reason, and
	# a Docker action's image that is not a string is named as such.
	_out=$( (scan "$tmp/dfpath") 2>&1) || :
	_want="$me: ./.github/actions/d/action.yml: build/Dockerfile: a Dockerfile-built local action is not supported; use a pinned docker:// image"
	if [ "$_out" != "$_want" ]; then
		echo "$me: selftest: the refusal of image: build/Dockerfile printed something else" >&2
		failed=1
	fi
	_out=$( (scan "$tmp/dnull") 2>&1) || :
	_want="$me: ./.github/actions/d/action.yml: (not a string): a Docker action with no image"
	if [ "$_out" != "$_want" ]; then
		echo "$me: selftest: the refusal of a Docker action's image: with no value printed something else" >&2
		failed=1
	fi
	# A reference is printed as printable ASCII, at most 200 characters.
	_xs=$(printf '%300s' '' | tr ' ' x)
	step long "      - uses: \"actions/checkout@v7\\t$_xs\""
	_out=$( (scan "$tmp/long") 2>&1) || :
	_want="$me: .github/workflows/w.yml: actions/checkout@v7?$(printf '%180s' '' | tr ' ' x): not pinned to a 40-hex commit SHA"
	if [ "$_out" != "$_want" ]; then
		echo "$me: selftest: a reference with a tab and 300 more characters was not printed as 200 printable ones" >&2
		failed=1
	fi

	return "$failed"
}

if [ "$mode" = selftest ]; then
	selftest
	echo "$me: selftest ok"
	_ok=1
	exit 0
fi
( selftest ) || { echo "$me: the self-test failed; the tree was not checked" >&2; exit 1; }
scan . || exit 1
echo "$me: ok"
_ok=1
