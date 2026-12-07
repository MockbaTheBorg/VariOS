#!/bin/sh
# Put a built program into ModCard/, the master copy of the PC card: as "NAME.app" for the launcher (chainload/), or,
# given two digits, as "VPI-NN for VariOS.BIN" (flash loader menu slot NN). `Tools/mycard sync` then updates the card.
# usage: install.sh build/instrument.BIN NAME|NN
set -eu
BIN=$1; SLOT=$2
case $SLOT in
    [0-9][0-9]) [ "$SLOT" != 00 ] || { echo "SLOT 00 is not scanned by the loader" >&2; exit 1; }
                NAME="VPI-$SLOT for VariOS.BIN" ;;
    */*|"")     echo "need a program name or a two-digit slot, got '$SLOT'" >&2; exit 1 ;;
    *)          NAME="$SLOT.app" ;;
esac
DIR=$(dirname "$0")/../../ModCard
[ -d "$DIR" ] || { echo "no ModCard/ folder" >&2; exit 1; }
# FAT is case-insensitive: drop any differently-cased copy first so the name is exact
for f in "$DIR"/*; do
    [ "$(printf %s "${f##*/}" | tr a-z A-Z)" = "$(printf %s "$NAME" | tr a-z A-Z)" ] && rm -f "$f"
done
cp "$BIN" "$DIR/$NAME"
echo "put in ModCard/: $NAME    (update the card: Tools/mycard sync)"
