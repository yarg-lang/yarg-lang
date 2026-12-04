#!/bin/bash

BUILD_ERROR=0

if [ ! -d "bin" ]
then
    mkdir bin
fi

pushd hostyarg
go build -o ../bin ./cmd/yarg || BUILD_ERROR=1
popd

pushd cyarg
cmake --preset host || BUILD_ERROR=1
cmake --build build/host || BUILD_ERROR=1
cmake --install build/host --prefix .. || BUILD_ERROR=1

cmake --preset host-interactive-debug || BUILD_ERROR=1
cmake --build build/host-interactive-debug || BUILD_ERROR=1

cmake --preset host-malloc || BUILD_ERROR=1
cmake --build build/host-malloc || BUILD_ERROR=1
popd

exit $BUILD_ERROR
