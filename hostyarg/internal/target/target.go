package target

import (
	"github.com/yarg-lang/yarg-lang/hostyarg/internal/block/config"
	"github.com/yarg-lang/yarg-lang/hostyarg/internal/pico_uf2"
)

type Target struct {
	Name             string
	FlashBaseAddr    uint32
	FlashDevice      config.BlockDeviceStorageConfig
	LittleFsBlocks   uint32
	LittleFsBaseAddr uint32
	UF2FamilyID      uint32
}

const (
	piFlashErasePageSize   = 4096
	piFlashProgPageSize    = 256
	rp2FlashBaseAddr       = 0x10000000
	picoFlashSize          = 512 * piFlashErasePageSize  // 2Mb
	pico2FlashSize         = 1024 * piFlashErasePageSize // 4Mb
	yargLittleFSBlockCount = 128
	picoLittleFsSize       = yargLittleFSBlockCount * piFlashErasePageSize // 512Kb
	pico2LittleFsSize      = yargLittleFSBlockCount * piFlashErasePageSize // 512Kb
)

var All = map[string]Target{
	"pico": {
		Name:             "pico",
		FlashBaseAddr:    rp2FlashBaseAddr,
		FlashDevice:      config.BlockDeviceStorageConfig{Size: picoFlashSize, ErasePageSize: piFlashErasePageSize, ProgPageSize: piFlashProgPageSize},
		LittleFsBaseAddr: rp2FlashBaseAddr + picoFlashSize - picoLittleFsSize,
		LittleFsBlocks:   yargLittleFSBlockCount,
		UF2FamilyID:      pico_uf2.RP2040_FAMILY_ID,
	},
	"pico2": {
		Name:             "pico2",
		FlashBaseAddr:    rp2FlashBaseAddr,
		FlashDevice:      config.BlockDeviceStorageConfig{Size: pico2FlashSize, ErasePageSize: piFlashErasePageSize, ProgPageSize: piFlashProgPageSize},
		LittleFsBaseAddr: rp2FlashBaseAddr + pico2FlashSize - pico2LittleFsSize,
		LittleFsBlocks:   yargLittleFSBlockCount,
		UF2FamilyID:      pico_uf2.RP2350_ARM_S_FAMILY_ID,
	},
}
