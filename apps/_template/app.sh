#!/bin/bash
# The commands are the lab's for every ESP-IDF app: tools/lab <app> help.
. "$(dirname "$0")/../../tools/lib/idf_app.sh"
idf_app_main "$@"
