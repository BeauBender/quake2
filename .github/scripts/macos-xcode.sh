#!/bin/sh
# The Xcode step of every macOS job of .github/workflows/macos.yml but codeql,
# right after the checkout (PERF15, docs/runbook/PERF15.md). On the image
# macos-15, whose default Xcode is too old for this tree, it chooses the Xcode
# named below for the job's later steps, or fails when the image does not have it.
# On any other image it chooses nothing: the image's default is used. On both
# it prints the image, the Xcode and the SDK. Tested by
# tests/check-ci-map.sh.
#
# Usage: sh .github/scripts/macos-xcode.sh
set -eu
XCODE=/Applications/Xcode_26.3.app

os=$(sw_vers -productVersion)
case $os in
15.*)
	if [ ! -d "$XCODE/Contents/Developer" ]; then
		echo "::error::macos-xcode: $XCODE is not on this image (macOS $os); choose one that is, see docs/runbook/PERF15.md. The image has:" /Applications/Xcode*
		exit 1
	fi
	DEVELOPER_DIR=$XCODE/Contents/Developer
	export DEVELOPER_DIR
	echo "DEVELOPER_DIR=$DEVELOPER_DIR" >> "$GITHUB_ENV"
	;;
esac
echo "image: ${ImageOS:-unknown} ${ImageVersion:-}, macOS $os"
echo "Xcode: ${DEVELOPER_DIR:-the default of the image}"
xcodebuild -version
# on a line of its own: inside the echo, an xcrun that fails would pass
sdk=$(xcrun --show-sdk-version)
echo "SDK: $sdk"
