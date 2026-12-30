#!/usr/bin/env bash
# Compila FpsUnlock.wps. Necesita devkitPro (devkitPPC + wut) y git.
# En Windows, desde PowerShell:
#   C:\devkitPro\msys2\usr\bin\bash.exe -lc "cd /c/ruta/a/WiiU-FPS && ./compilar.sh"
set -e
cd "$(dirname "$0")"
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export DEVKITPPC=${DEVKITPPC:-$DEVKITPRO/devkitPPC}
export PATH="$PATH:$DEVKITPPC/bin:$DEVKITPRO/tools/bin"

# Librerias de plugins, compiladas dentro del proyecto (no tocan la instalacion de devkitPro).
# Se usan exactamente las versiones probadas.
sysroot="$PWD/deps/_sysroot"
if [ ! -f "$sysroot$DEVKITPRO/wups/lib/libwups.a" ] ||
   [ ! -f "$sysroot$DEVKITPRO/wums/lib/libnotifications.a" ]; then
    mkdir -p deps
    for lib in WiiUPluginSystem:0e26d9fd2d9db6c356c973a1a79000757802d883 \
        libnotifications:c7fc69e2f7a265fee017c87fe066b587c9e5003d; do
        name=${lib%:*}
        commit=${lib#*:}
        if [ ! -d "deps/$name/.git" ]; then
            git init -q "deps/$name"
            git -C "deps/$name" remote add origin "https://github.com/wiiu-env/$name.git"
        fi
        git -C "deps/$name" fetch -q --depth 1 origin "$commit"
        git -C "deps/$name" checkout -q FETCH_HEAD
        make -C "deps/$name" -j1                  # sin paralelo, para evitar fallos
        make -C "deps/$name" install DESTDIR="$sysroot"
    done
fi

make -j4
mkdir -p dist/sd/wiiu/environments/aroma/plugins
cp FpsUnlock.wps dist/sd/wiiu/environments/aroma/plugins/
echo "Listo: dist/sd/wiiu/environments/aroma/plugins/FpsUnlock.wps"
