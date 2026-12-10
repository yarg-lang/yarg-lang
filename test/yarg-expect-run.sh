#!/bin/bash
INTERPRETER=${1:-./bin/cyarg}

./bin/yarg runtests -tests "test/yarg-expect" -interpreter "$INTERPRETER" -lib yarg/specimen