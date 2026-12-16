# ios-data.sh: which game data goes onto an iOS device or simulator (TASK345,
# AR-11). Sourced by scripts/ios-sim.sh and scripts/ios-device.sh; it sets no
# shell option and runs nothing when sourced. bash 3.2.
#
# The rule: the paks of baseq2/ (lower case .pak names, files) and its players/,
# video/ and music/ folders, and nothing else of the data folder.

# the folders of baseq2/ that are copied
ios_data_dirs() { echo "players video music"; }

# ios_data_refusal <name>: the name of an entry of baseq2/ and the reason it is
# not copied, or nothing and status 1 when it is (a pak or one of the folders)
ios_data_refusal()
{
	local d
	case ${1:?} in
	*.pak) return 1 ;;
	*.[Pp][Aa][Kk]) echo "a pak is copied only with a lower case name"; return 0 ;;
	*.cfg) echo "a config file is not game data"; return 0 ;;
	*.dylib|*.so|*.dll|*.a|*.lib) echo "a game library is not game data"; return 0 ;;
	esac
	for d in $(ios_data_dirs); do
		[ "$1" = "$d" ] && return 1
	done
	echo "only the paks and the folders $(ios_data_dirs) are copied"
}

# ios_data_has_pak <data>: status 0 when <data>/baseq2 holds a .pak file
ios_data_has_pak()
{
	local f
	for f in "${1:?}"/baseq2/*.pak; do
		[ -f "$f" ] && return 0
	done
	return 1
}

# ios_data_list <data>: the names under <data>/baseq2 to copy, one a line: the
# paks that are files, then the folders that exist
ios_data_list()
{
	local f d
	for f in "${1:?}"/baseq2/*.pak; do
		[ -f "$f" ] && echo "${f##*/}"
	done
	for d in $(ios_data_dirs); do
		[ -d "$1/baseq2/$d" ] && echo "$d"
	done
	return 0
}
