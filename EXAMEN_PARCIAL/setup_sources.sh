#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

system_template="Core/Templates/system_stm32f4xx.c"
if [[ ! -f "$system_template" ]]; then
    echo "Error: no existe $system_template" >&2
    exit 1
fi

mkdir -p Core/Src
cp "$system_template" Core/Src/system_stm32f4xx.c

hal_source_dir="Drivers"
hal_target_dir="Drivers/STM32F4xx_HAL_Driver/Src"
mkdir -p "$hal_target_dir"

shopt -s nullglob
hal_files=("$hal_source_dir"/stm32f4xx_hal*.c)
if (( ${#hal_files[@]} == 0)); then
    echo "Error: no se encontraron archivos HAL en $hal_source_dir" >&2
    exit 1
fi

cp "${hal_files[@]}" "$hal_target_dir/"

echo "Archivos fuente copiados correctamente."
