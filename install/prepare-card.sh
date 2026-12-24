#!/bin/sh
# prepare-card.sh - puts Filmback on a memory card, on a Mac or on Linux.
#
#     sh prepare-card.sh /Volumes/EOS_DIGITAL
#
# It copies the files, and marks the card as one the camera may start from:
# the words EOS_DEVELOP and BOOTDISK in the card's first sector. Films of an
# older Filmback that now have another name are replaced, unless you changed
# them. Nothing else on the card changes; your photos stay where they are.
#
# It needs your password for that one sector. Before writing it, it checks
# that this really is a memory card's first sector, and afterwards it reads
# it back. Format the card in the camera first, if it is new.
#
# GPL-2.0-or-later. Part of Filmback.

set -u
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d "${TMPDIR:-/tmp}/filmback.XXXXXX") || exit 1
trap 'rm -rf "$T"' EXIT INT TERM

die() { echo "Stopped: $1" >&2; echo "Nothing was changed after this point." >&2; exit 1; }

# at FILE OFFSET COUNT: those bytes, as text
at() { dd if="$1" bs=1 skip="$2" count="$3" 2>/dev/null; }
hex() { dd if="$1" bs=1 skip="$2" count="$3" 2>/dev/null | od -An -tx1 | tr -d ' \n'; }

# mark OLD NEW: the same sector with the two words in it
mark() {
    [ "$(wc -c < "$1" | tr -d ' ')" = 512 ] || die "the card's first sector could not be read"
    [ "$(hex "$1" 510 2)" = 55aa ] || die "that is not the start of a memory card"
    if [ "$(at "$1" 82 5)" = FAT32 ]; then label=71; boot=92
    elif [ "$(at "$1" 54 5)" = FAT16 ]; then label=43; boot=64
    else die "the card is neither FAT16 nor FAT32. Format it in the camera first"
    fi
    [ "$(hex "$1" 11 2)" = 0002 ] || die "the card has an unusual sector size"
    cp "$1" "$2"
    printf 'EOS_DEVELOP' | dd of="$2" bs=1 seek=$label conv=notrunc 2>/dev/null
    printf 'BOOTDISK' | dd of="$2" bs=1 seek=$boot conv=notrunc 2>/dev/null
    # at most those 19 bytes may differ
    n=$(cmp -l "$1" "$2" 2>/dev/null | awk -v a=$label -v b=$boot \
        '{ p = $1 - 1; if (!((p >= a && p < a + 11) || (p >= b && p < b + 8))) bad++ } END { print bad + 0 }')
    [ "$n" = 0 ] || die "something went wrong while preparing the sector"
}

# for the tests: only the sector, in a file
if [ "${1:-}" = --sector ]; then mark "$2" "$3"; exit 0; fi

[ $# = 1 ] || { sed -n '2,16p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }
CARD=${1%/}
FILES=$HERE/card
[ -f "$FILES/AUTOEXEC.BIN" ] && [ -f "$FILES/FILMBACK/FILMBACK.BIN" ] || die "the folder 'card' is not beside this script"
[ -d "$CARD" ] || die "there is no card at $CARD"

DEV=$(df -P "$CARD" | awk 'NR == 2 { print $1 }')
WHERE=$(df -P "$CARD" | awk 'NR == 2 { $1 = $2 = $3 = $4 = $5 = ""; sub(/^ +/, ""); print }')
[ "$WHERE" = "$CARD" ] || die "$CARD is a folder, not a card"
case $(uname -s) in
Darwin)
    INFO=$(diskutil info "$DEV") || die "that is not a disk"
    echo "$INFO" | grep -q 'FAT' || die "the card is not formatted as FAT. Format it in the camera first"
    echo "$INFO" | grep -Eq 'Device Location: *External|Removable Media: *(Removable|Yes)|Internal: *No' || die "that disk is inside your Mac"
    RAW=$(echo "$DEV" | sed 's|/dev/disk|/dev/rdisk|')
    ;;
Linux)
    case $(df -PT "$CARD" | awk 'NR == 2 { print $2 }') in vfat|msdos) ;; *) die "the card is not formatted as FAT. Format it in the camera first" ;; esac
    RAW=$DEV
    ;;
*) die "this script is for a Mac or Linux" ;;
esac

# Filmback leaves its notes there once it has started
ran=0
{ [ -f "$CARD/FILMBACK/STATE1.DAT" ] || [ -f "$CARD/FILMBACK/STATE2.DAT" ]; } && ran=1

echo "Card:   $CARD"
echo "Device: $DEV"
echo "Copying Filmback ..."
export COPYFILE_DISABLE=1               # no ._ files from a Mac
mkdir -p "$CARD/FILMBACK/FILMS" || die "the card can't be written"
cp "$FILES/FILMBACK/FILMBACK.BIN" "$CARD/FILMBACK/" || die "the card can't be written"
for f in "$FILES"/FILMBACK/FILMS/*; do cp "$f" "$CARD/FILMBACK/FILMS/" || die "the card can't be written"; done
cp "$FILES/AUTOEXEC.BIN" "$CARD/" || die "the card can't be written"
sync
for f in AUTOEXEC.BIN FILMBACK/FILMBACK.BIN; do cmp -s "$FILES/$f" "$CARD/$f" || die "$f arrived damaged. Try again, or another card"; done
# The twelve films of Filmback 0.1 and 0.2 have new recipes and names. Their
# files go, unless somebody has changed one: then it is that person's film.
while read -r sum size f; do
    old=$CARD/FILMBACK/FILMS/$f
    [ -f "$old" ] && [ "$(cksum < "$old" | tr -s ' ' | sed 's/^ //')" = "$sum $size" ] && rm -f "$old"
done <<'END'
2933189614 593 ALPINE50.FLM
4216746964 572 CARMINE.FLM
3735131031 644 CORNER.FLM
1141478803 581 HONEY200.FLM
1690152201 583 LINEN400.FLM
2283797370 664 MATINEE.FLM
3720558646 359 MIDNIGHT.FLM
1446078336 582 MINT400.FLM
1647965839 329 NEWSPRNT.FLM
1548121920 578 POSTCARD.FLM
2312484366 372 SILVER.FLM
3329976177 580 STUDIO.FLM
END
rm -f "$CARD"/._* "$CARD"/FILMBACK/._* "$CARD"/FILMBACK/FILMS/._* 2>/dev/null

echo "Marking the card as one to start from (this asks for your password) ..."
if [ "$(uname -s)" = Darwin ]; then diskutil unmount "$DEV" > /dev/null || die "the card is in use. Close the windows that show it"
else sudo umount "$CARD" || die "the card is in use"; fi
sudo dd if="$RAW" of="$T/old" bs=512 count=1 2>/dev/null || die "the card can't be read"
sudo chmod 644 "$T/old" 2>/dev/null
mark "$T/old" "$T/new"
if cmp -s "$T/old" "$T/new"; then echo "It was marked already."
else
    sudo dd if="$T/new" of="$RAW" bs=512 count=1 conv=notrunc 2>/dev/null || die "the card can't be marked"
    sync
    sudo dd if="$RAW" of="$T/check" bs=512 count=1 2>/dev/null
    if ! cmp -s "$T/new" "$T/check"; then
        sudo dd if="$T/old" of="$RAW" bs=512 count=1 conv=notrunc 2>/dev/null
        die "the mark did not stay; the sector is as it was"
    fi
fi
[ "$(uname -s)" = Darwin ] && diskutil eject "$DEV" > /dev/null 2>&1
echo
echo "The card is ready."
[ $ran = 1 ] && exit 0
cat <<'END'

The camera needs one thing too, once: its start-up switch turned on. Until
then it ignores this card and is a plain 5D. The trash button does nothing.

  If Magic Lantern, Soup Engine or Filmback has started on this camera, the
  switch is on. Put the card in, switch on and press the trash button.

  If not, do step 2 now:
  https://github.com/au12/Filmback-5DC/blob/main/docs/install.md
END
exit 0
