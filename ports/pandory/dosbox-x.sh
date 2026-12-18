#!/bin/sh
# DOSBox-X launcher for Pandory DX. Lives in <card>/roms_pandory/scripts/; the program is in <card>/pandory/dosbox-x/.
# Your DOS games go in <card>/pandory/dosbox-x/games/<one folder per game>/ (see README.txt).
BIN_NAME="dosbox-x"
GAME_DIR=""
for DIR in \
    "/media/usb0/pandory/dosbox-x" \
    "/media/sdcard/pandory/dosbox-x" \
    "/mnt/sdcard/pandory/dosbox-x" \
    "/media/mmcblk1p1/pandory/dosbox-x"
do
    if [ -x "${DIR}/${BIN_NAME}" ]; then GAME_DIR="$DIR"; break; fi
done
if [ -z "$GAME_DIR" ]; then echo "ERROR: Could not find ${BIN_NAME}" >&2; exit 1; fi
cd "$GAME_DIR" || exit 1

for GOV in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do
    [ -w "$GOV" ] && echo performance > "$GOV"
done

# New port, test build (playbook 10.3): the log is on by default, an empty file called "nolog" in this folder switches it off.
if [ -e "${GAME_DIR}/nolog" ]; then LOG=/dev/null; else LOG="${GAME_DIR}/dosbox-x.log"; fi
echo "governor: $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null)" > "$LOG"
echo "stack limit: $(ulimit -s), $(grep -E 'MemAvailable|MemFree' /proc/meminfo 2>/dev/null | head -1)" >> "$LOG"

# Sound (CLAUDE.md 8.1, playbook 6.3): a standalone port is silent on the stock card unless this runs first.
# SDL's "default" PCM can be busy; the device's SDL honours AUDIODEV.
[ -x /usr/bin/av_config_hp.sh ] && /usr/bin/av_config_hp.sh --set-playback internal >/dev/null 2>&1
amixer cset name='Playback Path' 'HP' >/dev/null 2>&1
AUDIODEV=internal; export AUDIODEV
HOLD=""; for P in $(fuser /dev/snd/pcmC*p 2>/dev/null); do case "$P" in *[!0-9]*) continue;; esac; HOLD="$HOLD $P($(cat /proc/$P/comm 2>/dev/null))"; done
echo "audio: AUDIODEV=$AUDIODEV, card held by:${HOLD:- nobody}" >> "$LOG"
echo "volume: mixer at $(amixer cget name='Master Playback Volume' 2>/dev/null | sed -n 's/.*: values=//p')" >> "$LOG"

# ---------------------------------------------------------------------------------------------------------------
# The game list. No keyboard is needed: every folder in games/ becomes one entry of a list that is shown on the DOS screen.
#   one game      -> it starts at once, and the program ends when the game ends
#   several games -> the list: hold Start 1 and press A = play, hold Start 1 and press B = next entry
#   no game       -> the DOS prompt (a USB keyboard is needed there)
# What runs for a game folder: the first line of dosbox.cmd in it, else START.BAT / RUN.BAT / GO.BAT, else the first other .BAT,
# else <folder name>.EXE/.COM, else the first .EXE/.COM that is not a setup or install program (8.3 file names only).
# ---------------------------------------------------------------------------------------------------------------
GAMES="${GAME_DIR}/games"
mkdir -p "$GAMES" 2>/dev/null
MENU_CONF="/tmp/dosbox-x-pandory.conf"
NOT_SETUP='^(setup|install|instal|config|setsound|setsnd|sound|uninst|unins|readme|catalog|order|ordering|vendor)'
DOSNAME='^[A-Za-z0-9_$~!#-]{1,8}\.(BAT|EXE|COM)$'

pick_cmd() {   # $1 = game folder; prints the DOS command, nothing if nothing fits
    d="$1"
    if [ -f "$d/dosbox.cmd" ]; then head -n 1 "$d/dosbox.cmd" | tr -d '\r'; return; fi
    files=$(ls -1 "$d" 2>/dev/null | grep -E -i "$DOSNAME")
    for w in start run go; do
        f=$(echo "$files" | grep -i -E "^${w}\.bat$" | head -n 1)
        if [ -n "$f" ]; then echo "call ${f%.*}"; return; fi
    done
    f=$(echo "$files" | grep -i -E '\.bat$' | grep -v -i -E "$NOT_SETUP" | head -n 1)
    if [ -n "$f" ]; then echo "call ${f%.*}"; return; fi
    base=$(basename "$d")
    f=$(echo "$files" | grep -i -E "^${base}\.(exe|com)$" | head -n 1)
    if [ -n "$f" ]; then echo "${f%.*}"; return; fi
    f=$(echo "$files" | grep -i -E '\.(exe|com)$' | grep -v -i -E "$NOT_SETUP" | head -n 1)
    if [ -n "$f" ]; then echo "${f%.*}"; return; fi
}

SAFE_TITLE() { echo "$1" | sed 's/[^A-Za-z0-9 ._()-]/ /g' | cut -c1-44; }

NAMES=""; CMDS=""; PATHS=""; COUNT=0
TAB="$(printf '\t')"
for d in "$GAMES"/*/; do
    [ -d "$d" ] || continue
    d="${d%/}"
    cmd=$(pick_cmd "$d")
    if [ -z "$cmd" ]; then echo "games: ${d##*/}: no .BAT/.EXE/.COM with an 8.3 name found, skipped" >> "$LOG"; continue; fi
    COUNT=$((COUNT + 1))
    NAMES="${NAMES}$(SAFE_TITLE "${d##*/}")${TAB}"
    CMDS="${CMDS}${cmd}${TAB}"
    PATHS="${PATHS}${d}${TAB}"
    echo "games: $COUNT ${d##*/} -> $cmd" >> "$LOG"
done

nth() { echo "$1" | cut -d "$TAB" -f "$2"; }

{
    echo "[autoexec]"
    echo "@echo off"
    # volume (playbook 6.5): the system mixer may be at its maximum, so the emulator's own mix starts at 40%
    echo "mixer master 40:40 /noshow"
    if [ "$COUNT" -eq 0 ]; then
        echo "mount c \"$GAMES\""
        echo "c:"
    elif [ "$COUNT" -eq 1 ]; then
        echo "mount c \"$(nth "$PATHS" 1)\""
        echo "c:"
        echo "$(nth "$CMDS" 1)"
        echo "exit"
    else
        i=1
        while [ "$i" -le "$COUNT" ]; do
            next=$((i + 1))
            echo ":g$i"
            echo "cls"
            echo "echo."
            echo "echo   DOSBox-X     game $i of $COUNT"
            echo "echo."
            echo "echo   $(nth "$NAMES" "$i")"
            echo "echo."
            echo "echo   Hold Start 1 and press A = PLAY"
            echo "echo   Hold Start 1 and press B = next"
            echo "choice /c:yn /n"
            echo "if errorlevel 2 goto g$next"
            echo "mount -u c >nul"
            echo "mount c \"$(nth "$PATHS" "$i")\" >nul"
            echo "c:"
            echo "$(nth "$CMDS" "$i")"
            echo "z:"
            echo "goto g$i"
            i=$next
        done
        echo ":g$((COUNT + 1))"
        echo "cls"
        echo "echo."
        echo "echo   DOS prompt (needs a USB keyboard)"
        echo "echo."
        echo "echo   Hold Start 1 and press A = DOS prompt"
        echo "echo   Hold Start 1 and press B = next"
        echo "choice /c:yn /n"
        echo "if errorlevel 2 goto g$((COUNT + 2))"
        echo "mount c \"$GAMES\""
        echo "c:"
        echo "goto end"
        echo ":g$((COUNT + 2))"
        echo "cls"
        echo "echo."
        echo "echo   Leave DOSBox-X"
        echo "echo."
        echo "echo   Hold Start 1 and press A = LEAVE"
        echo "echo   Hold Start 1 and press B = back to the first game"
        echo "choice /c:yn /n"
        echo "if errorlevel 2 goto g1"
        echo "exit"
        echo ":end"
    fi
} > "$MENU_CONF"

# DOSBox-X keeps its files under ~/.config and ~/.local: with HOME set to the program folder they stay here.
mkdir -p "$GAME_DIR/.config" "$GAME_DIR/.local/share" 2>/dev/null

# SDL asserts (the device's SDL has them on) would wait for an answer on stdin: always ignore them.
export SDL_ASSERT=always_ignore

# Picture: the GPU scales the picture (SDL's renderer) and a second thread presents it. Empty files in this folder turn parts off
# (each one is logged): nogpu = the old window-surface output, nothread = the GPU on the emulation thread, nearest = sharp pixels.
if [ -e "${GAME_DIR}/nogpu" ]; then export DOSBOXX_GPU=0; echo "switch: nogpu (file found)" >> "$LOG"; fi
if [ -e "${GAME_DIR}/nothread" ]; then export DOSBOXX_RENDER_THREAD=0; echo "switch: nothread (file found)" >> "$LOG"; fi
if [ -e "${GAME_DIR}/nearest" ]; then export DOSBOXX_FILTER=nearest; echo "switch: nearest (file found)" >> "$LOG"; fi
# An empty file called "windowed" in this folder starts it in a window instead of fullscreen (a fallback if fullscreen fails).
if [ -e "${GAME_DIR}/windowed" ]; then
    echo "switch: windowed (file found)" >> "$LOG"
    set -- ./"$BIN_NAME" -conf dosbox-x.conf -conf "$MENU_CONF" -nomenu -fastlaunch -set "sdl fullscreen=false" "$@"
else
    set -- ./"$BIN_NAME" -conf dosbox-x.conf -conf "$MENU_CONF" -nomenu -fastlaunch -fullscreen "$@"
fi
# DOSBOXX_PROFILE=1 logs frame timing every 120 frames (test build: set; remove the line to switch it off).
HOME="$GAME_DIR" \
DOSBOXX_PROFILE=1 \
    "$@" >> "$LOG" 2>&1
EXIT_CODE=$?
echo "${BIN_NAME} exit code: $EXIT_CODE (128 + n: killed by signal n)" >> "$LOG"
unset BIN_NAME GAME_DIR DIR GOV LOG GAMES MENU_CONF
exit "$EXIT_CODE"
