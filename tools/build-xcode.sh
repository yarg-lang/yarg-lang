#!/bin/bash

BUILD_ERROR=0

pushd cyarg > /dev/null
cmake --preset xcode-host || BUILD_ERROR=1
cmake --build build/xcode-host || BUILD_ERROR=1
popd > /dev/null

exit $BUILD_ERROR