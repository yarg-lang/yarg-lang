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

compile_and_copy() {
    local source="$1"
    local yarg_binary="$2"
    local destination="$3"

    $HOSTYARG compile --interpreter bin/cyarg --source "$source" --output "$yarg_binary"
    $HOSTYARG cp -target $TARGET -fs $TARGETUF2 -src "$yarg_binary" -dest "$destination"
}

for test in main cheese scone interrupt alarm blinky coroutine-flash multicore-flash timed-flash
do
    compile_and_copy "test/hardware/$test.ya" "$BUILD_DIR/$test.yb" "$test.yb"
done

for specimen in hello_button
do
    compile_and_copy "yarg/specimen/$specimen.ya" "$BUILD_DIR/$specimen.yb" "$specimen.yb"
done

for specimen in hello_led
do
    compile_and_copy "yarg/specimen/${specimen}_${TARGET}.ya" "$BUILD_DIR/${specimen}_${TARGET}.yb" "$specimen.yb"
done
