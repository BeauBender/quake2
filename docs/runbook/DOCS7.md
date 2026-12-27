# DOCS7: the texts are true before and after the first release

Card: DOCS7 (#1703). Texts only. The text of the release and the read-me in the disk image link to the guide at the commit of the
release, so that commit must not say that there is no download.

## Which sentences

| place | now |
|---|---|
| `README.md`, "What you need" | Xcode only for a person who builds the game |
| `README.md`, "How to play" | the download first, the build after it under "Build it yourself" |
| `README.md`, "iPhone, iPad, Apple TV and Vision Pro" | no download for these |
| `doc/020_installation.md`, "Getting the game" (new) and "Executables" | where the download is, then the build from source |
| `doc/070_packaging.md`, first lines | the Mac download is the one package |
| `doc/010_index.md`, "A macOS app" | a link to "Getting the game" |

No sentence says that a release exists. A person looks on the page "Releases" for the entry "Portmanbeau Quake II" with a version
number, which is the title that `scripts/release-mac.sh` gives. Without that entry there is no download yet. The texts also name
"Pull request evidence", the other entry there, as not the game.

"If macOS refuses" holds for the ad hoc signature of today and for a Developer ID.

## On the day of the release

None of these sentences needs a change. They would need one if the title were not the script's, or if "Pull request evidence" got
another name.

If the release is signed with a Developer ID, "This way has not been run yet" in `doc/070_packaging.md` is out of date after that
run. It is a note for the maintainer, and older than this card.

## Not shown

Nobody clicked through the steps on a file downloaded with a browser. They are those of the image's read-me.
