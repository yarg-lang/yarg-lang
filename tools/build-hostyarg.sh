#!/bin/bash

BUILD_ERROR=0

pushd hostyarg > /dev/null
go build -o ../bin/yarg ./cmd/yarg || BUILD_ERROR=1
popd > /dev/null


exit $BUILD_ERROR
