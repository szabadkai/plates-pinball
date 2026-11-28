#!/bin/sh
# Runs strip.html in headless Chrome (GPU on) against serve.py; waits for bake_log.txt.
cd "$(dirname "$0")/.."
PORT=${PORT:-8798}
python3 bake/serve.py $PORT & SRV=$!
rm -f data/bake_log.txt
"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" --headless=new --no-first-run --user-data-dir=/tmp/pin3ds-chrome \
  --use-angle=metal --enable-gpu --ignore-gpu-blocklist "http://127.0.0.1:$PORT/3ds/bake/strip.html$1" >/dev/null 2>&1 & CH=$!
for i in $(seq 1 600); do [ -f data/bake_log.txt ] && break; sleep 1; done
kill $CH $SRV 2>/dev/null
cat data/bake_log.txt 2>/dev/null || echo "bake timed out"
