#!/bin/sh
# sobe o servidor web na porta 8080, lendo tests/temp

DIR="$(cd "$(dirname "$0")" && pwd)"

mkdir -p "$DIR/temp"
cd "$DIR/../webserver" || exit 1
exec go run main.go -p 8080 "$DIR/temp"
