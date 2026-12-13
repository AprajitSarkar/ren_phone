#!/bin/sh
# Jalankan dari mana saja:  sh tests/es8311/run.sh   (profil ES3C35P, ES3C28P + profil tanpa codec)
set -e
cd "$(dirname "$0")"
INC=../../firmware/phone
for flags in "-DRP_BOARD_ES3C35P" "-DRP_BOARD_ES3C28P" "" "-DRP_DISPLAY_ST7796"; do
  g++ -std=c++17 -Wall -Wextra -Istub -I$INC $flags -o /tmp/test_es8311 test_es8311.cpp
  /tmp/test_es8311
done
