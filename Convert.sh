#!/bin/bash
set -eu
cd -- "$(dirname -- "$0")"
command -v python3 >/dev/null || { echo 'Python 3 is required. See CONVERTER.md.'; exit 1; }
if [ ! -x .converter-venv/bin/python ]; then
  python3 -m venv .converter-venv
fi
.converter-venv/bin/python -m pip install -r requirements.txt
exec .converter-venv/bin/python converter/convert.py "$@"
