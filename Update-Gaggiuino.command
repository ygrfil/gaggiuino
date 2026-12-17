#!/bin/bash
# Double-click in Finder or run from any directory.
set -eu
project="${GAGGIUINO_DIR:-$HOME/Documents/Codex/gaggiuino}"
if [[ ! -f "$project/platformio.ini" ]]; then
    printf 'Project not found at %s. Set GAGGIUINO_DIR to the project folder.\n' "$project" >&2
    exit 1
fi
cd "$project"
tool="$HOME/.platformio/packages/tool-openocd"
rollback=c59cb2d728b381f4f36bf46b02de94b21c75a6ec8e3f3a068f7799a6534aff0e

list_images() {
    for file in .pio/Blackpill-Gen2-*.bin .pio/firmware-*.bin .pio/before-adc-*.bin; do
        [[ -f "$file" && "$file" =~ ^\.pio/[A-Za-z0-9._-]+\.bin$ ]] || continue
        stat -f '%B %N' "$file"
    done
    if [[ ! -f .pio/Blackpill-Gen2-pressure-c59cb2d7.bin ]]; then
        stat -f '%B %N' Blackpill-Gen2-pressure-c59cb2d7.bin
    fi
}

echo 'Gaggiuino • Blackpill Gen 2 • ST-Link'
printf '\n   Created (local time)     SHA-256   Firmware\n'
count=0
while read -r created file; do
    hash=$(shasum -a 256 "$file")
    hash=${hash%% *}
    count=$((count + 1))
    files[count]=$file
    hashes[count]=$hash
    label=''
    if [[ $count == 1 ]]; then label='  [NEWEST]'; fi
    if [[ $hash == "$rollback" ]]; then label="$label  [ROLLBACK]"; fi
    printf '%2d  %s  %.8s  %s%s\n' "$count" "$(date -r "$created" '+%Y-%m-%d %H:%M:%S')" "$hash" "${file##*/}" "$label"
done < <(list_images | sort -rn)

if (( count == 0 )); then echo 'No firmware found.'; exit 1; fi
echo
while true; do
    read -r -p 'Choose firmware number or Q to quit: ' choice || exit 0
    case "$choice" in q|Q|'') exit 0 ;; esac
    if [[ "$choice" =~ ^[1-9][0-9]{0,5}$ ]] && (( choice <= count )); then break; fi
done
file=${files[choice]}
printf '\nSelected %s\nSHA-256 %s\n' "$file" "${hashes[choice]}"
echo 'Unplug the machine and isolate the board from mains and all loads before connecting ST-Link.'
read -r -p 'Type FLASH to program, verify and reset, or press Return to cancel: ' answer || exit 0
if [[ "$answer" != FLASH ]]; then echo 'Cancelled.'; exit 0; fi
if [[ "$(shasum -a 256 "$file")" != "${hashes[choice]}  $file" ]]; then
    echo 'File changed. Reopen the updater.'
    exit 1
fi
if "$tool/bin/openocd" -s "$tool/openocd/scripts" \
    -f interface/stlink.cfg -f target/stm32f4x.cfg \
    -c "adapter speed 1000" -c "program $file verify reset exit 0x08000000"; then
    echo "Flashed and verified $file"
else
    echo 'Update failed. Check the OpenOCD messages above.'
    exit 1
fi
