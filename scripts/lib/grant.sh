# scripts/lib/grant.sh -- builds the heavy-job lock's grant on first use
# (TASK258 slice 3a). Sourced; POSIX sh, safe on bash 3.2.
#
#   . scripts/lib/grant.sh
#   g=$(gr_path) || exit 1
#   "$g" --dir "$state" --needs cpu --cpu 2 -- cmd args...
#
# gr_path prints the physical path of the binary built from grant.c beside
# this file, building it when it is not there, on supervise.sh's cache
# rules, whose functions it uses: the same tool cache (SUPERVISE_CACHE,
# else XDG_CACHE_HOME/quake2-tools, else HOME/.cache/quake2-tools), checked
# the same way (sv_safe, sv_parents: owned by this user, not writable by
# group or others, no ACL), the name keyed by the SHA-256 of the compiler's
# version line, the flags and the source, grant.c and the header it includes,
# supervise_group.h, a line that no C holds between them (grant-<key>), or by
# two cksum CRCs with no shasum on PATH (grant-crc-<key>), and built into a
# temporary name moved into place. Any failure prints no path, says why on
# standard error (lines starting "grant: " or, for the cache's own setting,
# "supervise: ") and returns 1.

GR_SRC_DIR=$(cd "$(dirname "${BASH_SOURCE:-$0}")" 2> /dev/null && pwd -P) || GR_SRC_DIR=
GR_CFLAGS="-O2 -Wall -Wextra"
# shellcheck source=scripts/lib/supervise.sh
[ -z "$GR_SRC_DIR" ] || . "$GR_SRC_DIR/supervise.sh"

gr_path() {
	_gr_src=$GR_SRC_DIR/grant.c
	_gr_inc=$GR_SRC_DIR/supervise_group.h
	if [ -z "$GR_SRC_DIR" ] || [ ! -f "$_gr_src" ] || [ ! -f "$_gr_inc" ] || ! command -v sv_cache > /dev/null 2>&1; then
		echo "grant: no source or no supervise.sh beside scripts/lib/grant.sh" >&2
		return 1
	fi
	command -v cc > /dev/null 2>&1 || {
		echo "grant: cc is not on PATH" >&2
		return 1
	}
	_gr_dir=$(sv_cache) || return 1
	_gr_cc=$(cc --version 2> /dev/null | sed -n 1p) || _gr_cc=
	[ -n "$_gr_cc" ] || {
		echo "grant: cc --version printed nothing" >&2
		return 1
	}
	if command -v shasum > /dev/null 2>&1; then
		_gr_key=$( {
			printf '%s\n%s\n' "$_gr_cc" "$GR_CFLAGS"
			cat "$_gr_src" && printf '\n== supervise_group.h\n' && cat "$_gr_inc"
		} | shasum -a 256) || _gr_key=
		_gr_key=${_gr_key%% *}
		case $_gr_key in
		*[!0-9a-f]* | '')
			echo "grant: shasum -a 256 gave no digest" >&2
			return 1
			;;
		esac
		_gr_name=grant-$(printf '%s\n' "$_gr_key" | cut -c1-16)
	else
		_gr_a=$( {
			printf '%s\n%s\n' "$_gr_cc" "$GR_CFLAGS"
			cat "$_gr_src" && printf '\n== supervise_group.h\n' && cat "$_gr_inc"
		} | cksum) || _gr_a=
		_gr_b=$( {
			printf 'grant\n%s\n%s\n' "$_gr_cc" "$GR_CFLAGS"
			cat "$_gr_src" && printf '\n== supervise_group.h\n' && cat "$_gr_inc"
		} | cksum) || _gr_b=
		_gr_a=${_gr_a%% *}
		_gr_b=${_gr_b%% *}
		if ! sv_crc "$_gr_a" || ! sv_crc "$_gr_b"; then
			echo "grant: neither shasum nor cksum gave a digest" >&2
			return 1
		fi
		_gr_name=grant-crc-$(printf '%08x%08x' "$_gr_a" "$_gr_b")
	fi
	if [ ! -d "$_gr_dir" ]; then
		(umask 077 && mkdir -p "$_gr_dir") || {
			echo "grant: cannot make the tool cache" >&2
			return 1
		}
	fi
	_gr_real=$(cd "$_gr_dir" 2> /dev/null && pwd -P) || _gr_real=
	case $_gr_real in
	/*) _gr_dir=$_gr_real ;;
	*)
		echo "grant: the tool cache is refused: its physical path cannot be read" >&2
		return 1
		;;
	esac
	if ! sv_safe "$_gr_dir/." || ! sv_parents "$_gr_dir"; then
		echo "grant: the tool cache is refused: it or a directory above it is not owned by this user (or root), is writable by group or others, or has an ACL" >&2
		return 1
	fi
	_gr_bin=$_gr_dir/$_gr_name
	if [ -h "$_gr_bin" ] || { [ -e "$_gr_bin" ] && { [ ! -f "$_gr_bin" ] || ! sv_safe "$_gr_bin"; }; }; then
		echo "grant: the cached grant is refused: not a regular file owned by this user, writable by group or others, or with an ACL" >&2
		return 1
	fi
	if [ ! -x "$_gr_bin" ]; then
		_gr_tmp=$(mktemp "$_gr_bin.XXXXXX") || {
			echo "grant: cannot make a file in the tool cache" >&2
			return 1
		}
		_gr_log=$(mktemp "$_gr_dir/grant-log.XXXXXX") || {
			rm -f "$_gr_tmp"
			echo "grant: cannot make a file in the tool cache" >&2
			return 1
		}
		# shellcheck disable=SC2086 # the flag list
		if ! cc $GR_CFLAGS -o "$_gr_tmp" "$_gr_src" > "$_gr_log" 2>&1; then
			sed 's/^/grant: cc: /' "$_gr_log" >&2
			rm -f "$_gr_tmp" "$_gr_log"
			echo "grant: cannot build scripts/lib/grant.c" >&2
			return 1
		fi
		rm -f "$_gr_log"
		chmod 755 "$_gr_tmp" && mv -f "$_gr_tmp" "$_gr_bin" || {
			rm -f "$_gr_tmp"
			echo "grant: cannot move the binary into the tool cache" >&2
			return 1
		}
	fi
	printf '%s\n' "$_gr_bin"
}
