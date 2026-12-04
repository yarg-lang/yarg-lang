#!/bin/bash
INTERPRETER=${1:-./bin/cyarg}
REPETITIONS=${2:-200}
SEED=${3:-$RANDOM}

if ! [[ "$REPETITIONS" =~ ^[1-9][0-9]*$ ]]; then
  echo "usage: $0 path/to/cyarg [repetitions]" >&2
  exit 2
fi

if ! [[ "$SEED" =~ ^[0-9]+$ ]]; then
  echo "usage: $0 path/to/cyarg [repetitions] [seed]" >&2
  exit 2
fi

if [ ! -d "build" ]
then
    mkdir build
fi

echo "${0} REPETITIONS=$REPETITIONS, SEED=$SEED"
echo "REPETITIONS=$REPETITIONS, SEED=$SEED" >> build/bc-seeds.txt

RESULT=0
$INTERPRETER --lib yarg/specimen test/bc/int.ya -- "$SEED" "$REPETITIONS" | bc -lLS 0 | diff - test/bc/int.expected || RESULT=$?

exit $RESULT