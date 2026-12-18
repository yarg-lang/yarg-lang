package pico_uf2

import (
	"encoding/binary"
	"fmt"
	"io"
	"log"

	block_io "github.com/yarg-lang/yarg-lang/hostyarg/internal/block/io"
)

type Uf2Frame struct {
	MagicStart0 uint32
	MagicStart1 uint32
	Flags       uint32
	TargetAddr  uint32
	PayloadSize uint32
	BlockNo     uint32
	NumBlocks   uint32
	Reserved    uint32
	Data        [476]byte
	MagicEnd    uint32
}

const UF2_MAGIC_START0 uint32 = 0x0A324655
const UF2_MAGIC_START1 uint32 = 0x9E5D5157
const UF2_MAGIC_END uint32 = 0x0AB16F30
const UF2_FLAG_NOFLASH uint32 = 0x00000001
const UF2_FLAG_FILECONTAINER uint32 = 0x00001000
const UF2_FLAG_FAMILY_ID uint32 = 0x00002000
const UF2_FLAG_MD5_CHKSUM uint32 = 0x00004000
const UF2_FLAG_EXTENSION_TAGS uint32 = 0x00008000

const (
	// Source: https://github.com/raspberrypi/pico-sdk/blob/master/src/common/boot_uf2_headers/include/boot/uf2.h (f4563ce)
	RP2040_FAMILY_ID        uint32 = 0xe48bff56 // pico
	ABSOLUTE_FAMILY_ID      uint32 = 0xe48bff57 // pico & pico2 raw 0x10000000 flash address
	DATA_FAMILY_ID          uint32 = 0xe48bff58
	RP2350_ARM_S_FAMILY_ID  uint32 = 0xe48bff59 // pico2 ARM Secure
	RP2350_RISCV_FAMILY_ID  uint32 = 0xe48bff5a // pico2 RISC-V
	RP2350_ARM_NS_FAMILY_ID uint32 = 0xe48bff5b // pico2 ARM Non-Secure
)

func ReadFromUF2(input io.Reader, device block_io.BlockDeviceWriter) error {

	frame := Uf2Frame{}
	for binary.Read(input, binary.LittleEndian, &frame) != io.EOF {

		if frame.MagicStart0 != UF2_MAGIC_START0 {
			return fmt.Errorf("bad start0")
		}
		if frame.MagicStart1 != UF2_MAGIC_START1 {
			return fmt.Errorf("bad start1")
		}
		if frame.MagicEnd != UF2_MAGIC_END {
			return fmt.Errorf("bad end")
		}

		// erase a block before writing any pages to it.
		if device.IsBlockStart(block_io.DeviceAddress(frame.TargetAddr)) {
			device.EraseBlock(block_io.DeviceAddress(frame.TargetAddr))
		}

		device.WritePage(frame.Data[0:frame.PayloadSize], block_io.DeviceAddress(frame.TargetAddr))
	}
	return nil
}

func WriteAsUF2(familyID uint32, device block_io.BlockDeviceReader, output io.Writer) {
	pageTotal := device.BlocksInUse() * device.PagePerBlock()
	pageCursor := uint32(0)

	for b := range device.BlockCount() {
		// RP2040-E14, must write uf2's in multiples of whole blocks
		// (we could skip this for the last block, but that complicates things)
		pagesPresent := false
		for p := range device.PagePerBlock() {
			pagesPresent = pagesPresent || device.PagePresent(b, p)
		}
		if pagesPresent {
			for p := range device.PagePerBlock() {
				frame := Uf2Frame{
					MagicStart0: UF2_MAGIC_START0,
					MagicStart1: UF2_MAGIC_START1,
					Flags:       UF2_FLAG_FAMILY_ID,
					TargetAddr:  uint32(device.TargetAddress(b, p)),
					PayloadSize: uint32(device.ProgPageSize()),
					BlockNo:     pageCursor,
					NumBlocks:   uint32(pageTotal),
					Reserved:    familyID, // documented as FamilyID, Filesize or 0.
					MagicEnd:    UF2_MAGIC_END,
				}

				if device.PagePresent(b, p) {
					device.ReadPage(frame.Data[0:frame.PayloadSize], block_io.DeviceAddress(frame.TargetAddr))

					log.Printf("uf2page: %08x, %d\n", frame.TargetAddr, frame.PayloadSize)
				} else {
					log.Printf("zero uf2page: %08x, %d\n", frame.TargetAddr, frame.PayloadSize)
				}
				binary.Write(output, binary.LittleEndian, &frame)
				pageCursor++
			}
		}
	}
}
