#!/bin/zsh
set -eu
cd "${0:A:h}"
runtime=()
if [[ -x "$PWD/Dist/Meadow.app/Contents/MacOS/Meadow" ]]
then
    runtime=(--app --startup)
fi
printf 'Enter sky tour   Z clouds   , . cloud seed   B wind   Hold backslash to compare   Shift Z seasonal weather   Space altitude   K light   O mountains   G enter seed   C controls\n'
exec python3 Unreal/Scripts/valley.py play "${runtime[@]}" --seed 1337 --season summer --view 13 --height 900 "$@"
