#!/bin/sh
# envia um arquivo para o servidor local
# uso: ./send.sh <arquivo>

DIR="$(cd "$(dirname "$0")" && pwd)"
SERVER=127.0.0.1:9000

if [ $# -ne 1 ]; then
    echo "uso: $0 <arquivo>"
    exit 1
fi

make -s -C "$DIR/.." || exit 1
exec "$DIR/../client/client" "$SERVER" "$1"
