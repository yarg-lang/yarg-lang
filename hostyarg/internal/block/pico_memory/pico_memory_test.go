package pico_memory

import (
	"testing"

	"github.com/yarg-lang/yarg-lang/hostyarg/internal/block/config"
	"github.com/yarg-lang/yarg-lang/hostyarg/internal/target"
)

func TestSetup(t *testing.T) {
	test := NewBlockDeviceStorage()

	test.blockPageLocation(0, 0)
	test.EraseBlock(0)
}

func sizeDevice(t *testing.T, config config.BlockDeviceStorageConfig) {
	test := NewBlockDeviceStorageConfig(config)

	if test.EraseBlockSize() != config.ErasePageSize {
		t.Errorf("Expected EraseBlockSize to be %v, got %v", config.ErasePageSize, test.EraseBlockSize())
	}
	if test.ProgPageSize() != config.ProgPageSize {
		t.Errorf("Expected progPageSize to be %v, got %v", config.ProgPageSize, test.ProgPageSize())
	}
	if test.PagePerBlock() != config.ErasePageSize/config.ProgPageSize {
		t.Errorf("Expected PagePerBlock to be %v, got %v", config.ErasePageSize/config.ProgPageSize, test.PagePerBlock())
	}
	if test.BlockCount() != config.Size/config.ErasePageSize {
		t.Errorf("Expected BlockCount to be %v, got %v", config.Size/config.ErasePageSize, test.BlockCount())
	}
}

func TestSizing(t *testing.T) {
	sizeDevice(t, target.AllTargets["pico"].FlashDevice)
	sizeDevice(t, target.AllTargets["pico2"].FlashDevice)
}

func TestWriteRead(t *testing.T) {
	test := NewBlockDeviceStorage()

	block := 0
	page := 0
	offset := 0
	size := 4

	buffer := []byte{1, 2, 3, 4}
	test.WritePage(buffer, block, page)

	readBack := [4]byte{}
	test.ReadPage(readBack[:], block, page, offset)

	for i := range buffer {
		if readBack[i] != buffer[i] {
			t.Errorf("Expected read data to match written data at index %v, got %v", i, readBack[i])
		}
	}

	testbuffer := make([]byte, size)
	test.ReadAt(testbuffer, 0)
	for i := range buffer {
		if testbuffer[i] != buffer[i] {
			t.Errorf("Expected read data to match written data at index %v, got %v", i, testbuffer[i])
		}
	}
}
