// IGW selector 525 exposes all 64 bytes of the ARM shared window.
static void igw_asic27a_arm7_write_word(UINT32 address, UINT16 data)
{
	if ((address & 0xffffff80) == 0x50800000) {
		*((UINT16*)(PGMARMShareRAM + ((address >> 1) & 0x3e))) = BURN_ENDIAN_SWAP_INT16(data);
	}
}

void install_protection_asic27a_igwb2()
{
	install_protection_asic27a_kovytzy3();
	Arm7Open(0);
	Arm7SetWriteWordHandler(igw_asic27a_arm7_write_word);
	Arm7Close();
}
