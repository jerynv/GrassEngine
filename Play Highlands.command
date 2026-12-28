#!/bin/zsh
set -eu
cd "${0:A:h}"
runtime=()
if [[ -x "$PWD/Dist/Meadow.app/Contents/MacOS/Meadow" ]]
then
    runtime=(--app --startup)
fi
printf '1 shore   2 fields   3 moor   4 ridge   5 trail   WASD walk   I tour   Tab river   C controls\n'
exec python3 Unreal/Scripts/valley.py play "${runtime[@]}" --seed 1337 --season summer --view 16 --topology traverse --height 900 "$@"
