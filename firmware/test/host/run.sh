#!/bin/sh
# Compile et lance les tests de logique sur PC (g++, AddressSanitizer, UBSan).
# ARDUINOJSON : chemin vers les sources d'ArduinoJson (par défaut, celles de PlatformIO).
set -e
cd "$(dirname "$0")"
AJ=${ARDUINOJSON:-$(ls -d ../../.pio/libdeps/*/ArduinoJson/src 2>/dev/null | head -1)}
SRC=../../src
g++ -std=gnu++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
  -DARDUINOJSON_ENABLE_ARDUINO_STRING=1 -Istubs -I$SRC -I"$AJ" \
  test_main.cpp $SRC/core/Config.cpp $SRC/core/ModeManager.cpp $SRC/display/Display.cpp \
  $SRC/apps/ClockApp.cpp $SRC/apps/AmbientApp.cpp $SRC/games/Tetris.cpp $SRC/games/Maze.cpp $SRC/games/SandGame.cpp $SRC/games/SandSim.cpp \
  $SRC/core/Motion.cpp $SRC/sensors/EnvMath.cpp $SRC/update/Version.cpp -o /tmp/ledarcade_tests
/tmp/ledarcade_tests
