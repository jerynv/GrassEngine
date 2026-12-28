#!/bin/zsh
set -eu
cd "${0:A:h}"
engine="${GRASS_UE_ROOT:-/Users/Shared/Epic Games/UE_5.8/Engine}"
editor="$engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
if [[ ! -x "$editor" ]]
then
    printf 'Set GRASS_UE_ROOT to the Engine folder of Unreal Engine 5.8.\n' >&2
    exit 1
fi
printf 'U all habitats   L river tour   C controls   Y habitat   G seed   T season   K light   [ ] plants   M meadow\n'
exec "$editor" "$PWD/Meadow.uproject" /Game/RiverValley -game -windowed -ResX=1440 -ResY=810 -NoSplash -NoSound
