package target

import "testing"

const (
	bytes1K   = 1024
	bytes512K = 512 * bytes1K
	bytes2M   = 2 * bytes1K * bytes1K
	bytes4M   = 4 * bytes1K * bytes1K
)

func TestSizing(t *testing.T) {
	TargetPico := AllTargets["pico"]

	if TargetPico.LittleFsBlocks*uint32(TargetPico.FlashDevice.ErasePageSize) != bytes512K {
		t.Errorf("Pico LittleFsSize = %d; want %d", TargetPico.LittleFsBlocks*uint32(TargetPico.FlashDevice.ErasePageSize), bytes512K)
	}
	if TargetPico.FlashDevice.Size != bytes2M {
		t.Errorf("Pico FlashDevice.Size = %d; want %d", TargetPico.FlashDevice.Size, bytes2M)
	}

	TargetPico2 := AllTargets["pico2"]

	if TargetPico2.LittleFsBlocks*uint32(TargetPico2.FlashDevice.ErasePageSize) != bytes512K {
		t.Errorf("Pico2 LittleFsSize = %d; want %d", TargetPico2.LittleFsBlocks*uint32(TargetPico2.FlashDevice.ErasePageSize), bytes512K)
	}
	if TargetPico2.FlashDevice.Size != bytes4M {
		t.Errorf("Pico2 FlashDevice.Size = %d; want %d", TargetPico2.FlashDevice.Size, bytes4M)
	}
}
