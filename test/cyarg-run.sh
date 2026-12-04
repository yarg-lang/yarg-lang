#!/bin/bash

INTERPRETER=./bin/cyarg
ERROR=0

./test/cyarg/cyarg-compile-output.sh 2>&1 | diff - test/cyarg/simple.expected || ERROR=1
exit $ERROR
