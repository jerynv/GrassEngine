#!/bin/zsh
set -eu
cd "${0:A:h}"
if [[ -x "$PWD/Dist/Meadow.app/Contents/MacOS/Meadow" ]]
then
    printf 'I mountain tour   O mountains   U all habitats   L river tour   C controls   Y habitat   G seed   T season   K light   [ ] plants   M meadow\n'
    exec /usr/bin/open "$PWD/Dist/Meadow.app"
fi
exec "$PWD/Unreal/Meadow/Open Meadow.command"
