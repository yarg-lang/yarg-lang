#!/bin/bash

BENCHMARKS="fib stable-interrupt int-perform small-int-perform equality string_equality instantiation invocation \
                method_call properties trees zoo zoo_batch binary_trees interrupt_rate"

./tools/build-benchmark.sh
picotool load -f build/benchmark.uf2
sleep 2
for bench in $BENCHMARKS
do
    ./tools/pico-reset &> /dev/null
    ./bin/yarg run device:$bench.ya
done
