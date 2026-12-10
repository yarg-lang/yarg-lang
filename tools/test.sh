#!/bin/bash

TEST_ERROR=0

pushd hostyarg >/dev/null
go test ./... || TEST_ERROR=1
popd >/dev/null

pushd cyarg >/dev/null
ctest --output-on-failure --test-dir build/host -L cyarg || TEST_ERROR=1
ctest --output-on-failure --test-dir build/host -L benchmark || TEST_ERROR=1
echo "Benchmarks run on host only for execution correctness. Results are only meaningful on target"
ctest -V --test-dir build/host -L big-int || TEST_ERROR=1
popd >/dev/null

./test/cyarg-run.sh || TEST_ERROR=1

./bin/yarg runtests -tests "test/yarg-expect" -interpreter "bin/cyarg" -lib "yarg/specimen" || TEST_ERROR=1

echo "Tracked test suite"
pushd cyarg >/dev/null
ctest --output-on-failure --test-dir build/host-tracked -L cyarg || TEST_ERROR=1
popd >/dev/null
./bin/yarg runtests -tests "test/yarg-expect" -interpreter "cyarg/build/host-tracked/cyarg" -lib "yarg/specimen" || TEST_ERROR=1

exit $TEST_ERROR