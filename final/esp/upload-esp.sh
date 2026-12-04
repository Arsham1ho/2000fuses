#!/bin/bash
# Uploads the ESP sketch AND the website (data/) in one go, no IDE plugin needed.
# Usage: ./upload-esp.sh [port]    e.g. ./upload-esp.sh /dev/cu.usbserial-0001
# Before running: ESP on USB, Mega TX->ESP RX wire unplugged, Serial Monitor closed.
set -e
cd "$(dirname "$0")"

CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
PKG="$HOME/Library/Arduino15/packages/esp8266"
MKSPIFFS=$(ls "$PKG"/tools/mkspiffs/*/mkspiffs | head -1)
UPLOAD_PY=$(ls "$PKG"/hardware/esp8266/*/tools/upload.py | head -1)
FQBN="esp8266:esp8266:nodemcuv2:eesz=4M1M"   # 4MB flash, 1MB SPIFFS (course setting)

PORT="$1"
if [ -z "$PORT" ]; then
  PORT=$(ls /dev/cu.usbserial* /dev/cu.wchusbserial* /dev/cu.SLAB_USBtoUART* /dev/cu.usbmodem* 2>/dev/null | head -1)
fi
[ -z "$PORT" ] && { echo "No ESP port found. Plug in the ESP with a data USB cable."; exit 1; }
echo "Port: $PORT"

echo "== 1/3 Compile + upload sketch"
"$CLI" compile --fqbn "$FQBN" --upload --port "$PORT" .

echo "== 2/3 Build website image from data/"
"$MKSPIFFS" -c data -p 256 -b 8192 -s 0xFA000 /tmp/esp-spiffs.bin

echo "== 3/3 Flash website image to 0x300000"
python3 "$UPLOAD_PY" --chip esp8266 --port "$PORT" --baud 460800 \
  write_flash 0x300000 /tmp/esp-spiffs.bin

echo "Done. Open Serial Monitor at 9600 to see the IP address."
