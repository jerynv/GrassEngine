#!/bin/zsh
set -eu
cd "${0:A:h}"
runtime=()
if [[ -x "$PWD/Dist/Meadow.app/Contents/MacOS/Meadow" ]]
then
    runtime=(--app --startup)
fi
printf 'Winter ridge   W/A/S/D move   Q/E descend/rise   B wind   V grass shadows   C controls\n'
exec python3 Unreal/Scripts/valley.py "${runtime[@]}" --seed 1337 --season winter --light day --view 3 --height 810 "$@"
