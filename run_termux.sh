#!/data/data/com.termux/files/usr/bin/bash
set -e
cd "$(dirname "$0")"
echo "=========================================="
echo " SPACEWEAVE v7 — Termux Studio Launcher"
echo "=========================================="
echo "Console: http://127.0.0.1:8080/index.html"
echo "Manual:  http://127.0.0.1:8080/SPACEWEAVE-Interactive-Manual.html"
python -m http.server 8080 --bind 127.0.0.1
