#!/bin/bash

HOSTYARG="bin/yarg"
TARGET=${1:-pico}
TARGETUF2="build/test-hardware-$TARGET.uf2"


BUILD_DIR=build/test-hardware

if [ -e $TARGETUF2 ]
then
    rm $TARGETUF2
fi
mkdir -p "$BUILD_DIR"

cp build/yarg-lang-$TARGET.uf2 $TARGETUF2

for test in main cheese scone interrupt alarm blinky coroutine-flash multicore-flash timed-flash
do
    $HOSTYARG compile --interpreter bin/cyarg --source "test/hardware/$test.ya" --output "$BUILD_DIR/$test.yb"
    $HOSTYARG cp -target $TARGET -fs $TARGETUF2 -src "$BUILD_DIR/$test.yb" -dest "$test.yb"
done

for specimen in hello_led hello_button
do
    $HOSTYARG compile --interpreter bin/cyarg --source "yarg/specimen/$specimen.ya" --output "$BUILD_DIR/$specimen.yb"
    $HOSTYARG cp -target $TARGET -fs $TARGETUF2 -src "$BUILD_DIR/$specimen.yb" -dest "$specimen.yb"
done
