#!/bin/sh
# Launch the Smokin' Guns Dæmon port built in ./build
# (cmake --build build, with DAEMON_DIR pointing at the Dæmon engine).
#
# SG_DATA: folder holding smokinguns/{sg-pak0,included-fanpak0,baseq3.pak0}_1.1.dpk
#          (links to the 1.1 .pk3 files). Default: ~/Games/SmokinGuns/daemon-pkg
# SG_HOME: settings folder. Default: ~/Library/Application Support/SmokinGuns-Daemon
#          Not the engine's default ("Unvanquished"), which may hold
#          Unvanquished's key bindings and settings.
#
# Extra arguments go to the engine, e.g. ./run-macos.sh -set r_fullscreen 0

cd "$(dirname "$0")" || exit 1

SG_DATA="${SG_DATA:-$HOME/Games/SmokinGuns/daemon-pkg}"
SG_HOME="${SG_HOME:-$HOME/Library/Application Support/SmokinGuns-Daemon}"

exec build/daemon -homepath "$SG_HOME" \
	-pakpath pkg -pakpath "$SG_DATA" \
	-set fs_basepak smokinguns/sgpx -set fs_legacypaks 1 \
	-set vm.sgame.type 3 -set vm.cgame.type 3 \
	"$@"
