#!/usr/bin/env bash
# 打包 Linux 单文件可执行：dist/chimera-ctl
set -euo pipefail
cd "$(dirname "$0")"
PY="${PYTHON:-python3}"
$PY -m pip install --user --upgrade pyinstaller
$PY -m PyInstaller --noconfirm --clean --onefile --name chimera-ctl chimera_ctl.py
echo "Done: $(pwd)/dist/chimera-ctl"
