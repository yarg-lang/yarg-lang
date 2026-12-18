package config

type BlockDeviceStorageConfig struct {
	Size          int
	ErasePageSize int
	ProgPageSize  int
}

func (c *BlockDeviceStorageConfig) ErasePageCount() int {
	return int(c.Size / c.ErasePageSize)
}

func (c *BlockDeviceStorageConfig) PagePerBlock() int {
	return int(c.ErasePageSize / c.ProgPageSize)
}

func (c *BlockDeviceStorageConfig) TotalPages() int {
	return int(c.ErasePageCount() * c.PagePerBlock())
}
