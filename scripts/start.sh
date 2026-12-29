#!/bin/bash
set -e

cd "$(dirname "$0")/.."

if [ ! -x build/server ]; then
    cmake -S . -B build
    cmake --build build -j2
fi

if [ -z "${MINIIM_DB_PASSWORD:-}" ]; then
    read -rsp "Database password: " MINIIM_DB_PASSWORD
    echo
    export MINIIM_DB_PASSWORD
fi

exec ./build/server
