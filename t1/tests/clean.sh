#!/bin/sh
# apaga tudo dentro de tests/temp (arquivos recebidos e .lbt), mantendo a pasta

DIR="$(cd "$(dirname "$0")" && pwd)"

if [ -d "$DIR/temp" ]; then
    find "$DIR/temp" -mindepth 1 -delete
fi
echo "tests/temp limpo"
