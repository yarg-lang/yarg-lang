#!/bin/bash
BUILD_ERROR=0

./tools/build-hostyarg.sh

pushd cyarg
cmake --preset target-pico . || BUILD_ERROR=1
cmake --build build/target-pico || BUILD_ERROR=1

cmake --preset target-pico-debug . || BUILD_ERROR=1
cmake --build build/target-pico-debug || BUILD_ERROR=1

cmake --preset target-pico2 . || BUILD_ERROR=1
cmake --build build/target-pico2 || BUILD_ERROR=1
    
cmake --preset target-pico2-debug . || BUILD_ERROR=1
cmake --build build/target-pico2-debug || BUILD_ERROR=1
popd

mkdir -p build
cp cyarg/build/target-pico/cyarg.uf2 build/yarg-lang-pico.uf2 || BUILD_ERROR=1
cp cyarg/build/target-pico2/cyarg.uf2 build/yarg-lang-pico2.uf2 || BUILD_ERROR=1
    
./bin/yarg format -target pico -image build/yarg-lang-pico.uf2
./tools/add-yarg-stdlib.sh build/yarg-lang-pico.uf2 pico

./bin/yarg format -target pico2 -image build/yarg-lang-pico2.uf2
./tools/add-yarg-stdlib.sh build/yarg-lang-pico2.uf2 pico2

cp cyarg/build/target-pico-debug/cyarg.uf2 build/yarg-lang-pico-debug.uf2 || BUILD_ERROR=1
cp cyarg/build/target-pico2-debug/cyarg.uf2 build/yarg-lang-pico2-debug.uf2 || BUILD_ERROR=1
    
./bin/yarg format -target pico -image build/yarg-lang-pico-debug.uf2
./tools/add-yarg-stdlib.sh build/yarg-lang-pico-debug.uf2 pico

./bin/yarg format -target pico2 -image build/yarg-lang-pico2-debug.uf2
./tools/add-yarg-stdlib.sh build/yarg-lang-pico2-debug.uf2 pico2

./tools/build-test-hardware.sh
./tools/build-test-hardware.sh pico2

exit $BUILD_ERROR