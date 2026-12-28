#!/bin/zsh
set -eu
cd "${0:A:h}"
runtime=()
if [[ -x "$PWD/Dist/Meadow.app/Contents/MacOS/Meadow" ]]
then
    runtime=(--app --startup)
fi
printf 'I mountain tour   O change mountain view   G enter seed   Y next habitat   T season   K light   C controls\n'
exec python3 Unreal/Scripts/valley.py play "${runtime[@]}" --seed 1337 --season summer --view 11 --topology traverse --height 900 "$@"
