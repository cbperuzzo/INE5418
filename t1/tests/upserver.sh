#!/bin/sh
# sobe o servidor de upload na porta padrao (9000), guardando os arquivos em tests/temp

DIR="$(cd "$(dirname "$0")" && pwd)"

make -s -C "$DIR/.." || exit 1
mkdir -p "$DIR/temp"
exec "$DIR/../server/server" 9000 "$DIR/temp"
