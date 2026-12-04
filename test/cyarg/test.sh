#!/bin/bash
OUTPUT="$1"
EXPECTED_EXIT=$2

${@:3} 2>&1 | diff - $OUTPUT
statuses=( "${PIPESTATUS[@]}" )
command_status=${statuses[0]}
if [[ $command_status -ne $EXPECTED_EXIT ]]; then
    exit 1
fi
diff_status=${statuses[1]}
if [[ "$diff_status" -ne 0 ]]; then
    exit 1
fi
