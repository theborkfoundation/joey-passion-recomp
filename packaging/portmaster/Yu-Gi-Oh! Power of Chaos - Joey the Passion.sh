#!/bin/bash

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source $controlfolder/control.txt
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR="/$directory/ports/joey"
cd "$GAMEDIR"

> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

if [ ! -f "$GAMEDIR/gamedata/Joey_Pc.exe" ] || [ ! -f "$GAMEDIR/gamedata/Data.dat" ] || \
   [ ! -f "$GAMEDIR/gamedata/Voice.dat" ]; then
  pm_show_error "Copy your Yu-Gi-Oh! Power of Chaos: Joey the Passion files (Joey_Pc.exe, Data.dat, Voice.dat) into ports/joey/gamedata/, then launch again." --title "Game files missing"
  pm_finish
  exit 1
fi

chmod +x "$GAMEDIR/joey"

export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

# The recompiled game reads the gamepad directly through SDL; gptokeyb2 only
# provides the Select+Start exit hotkey.
$GPTOKEYB2 "joey" &
pm_platform_helper "$GAMEDIR/joey"
./joey "$@" "$GAMEDIR/gamedata"

pm_finish
