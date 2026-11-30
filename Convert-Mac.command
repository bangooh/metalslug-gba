#!/bin/bash
cd -- "$(dirname -- "$0")"
bash ./Convert.sh "$@"
result=$?
read -r -p 'Press Return to close.' unused
exit "$result"
