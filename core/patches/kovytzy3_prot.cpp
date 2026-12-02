

//-------------------------------
// [FbaPlayer] kovytzy3 - ban bien the bao ve kovshp (tuong duong install_protection_asic27a_kovytzy5 cua FbnHD).
// So voi install_protection_asic27a_kovshp:
//   - co them reset callback (xoa cac latch, arm_counter = 1), giong kovsh;
//   - vung chia se 68K 0x4f0000-0x4f003f la RAM (ghi duoc), chi 0x40 byte;
//   - handler 68K chi phu 0x500000-0x500005 (thay vi toi 0x600005);
//   - ROM trong cua ARM duoc map 0x0000-0x7fff (thay vi 0x0000-0x3fff);
//   - cac handler doc/ghi giu nguyen cua kovshp (kovsh_asic27a_read_word + kovshp_asic27a_write_word).
void install_protection_asic27a_kovytzy3()
{
	pPgmScanCallback  = kovsh_asic27aScan;
	pPgmResetCallback = reset_kovsh_asic27a;

	SekOpen(0);
	SekMapMemory(PGMARMShareRAM,	0x4f0000, 0x4f003f, MAP_RAM);

	SekMapHandler(4,				0x500000, 0x500005, MAP_READ | MAP_WRITE);
	SekSetReadWordHandler(4, 		kovsh_asic27a_read_word);
	SekSetWriteWordHandler(4, 		kovshp_asic27a_write_word);
	SekClose();

	Arm7Init(0);
	Arm7Open(0);
	Arm7MapMemory(PGMARMROM,	0x00000000, 0x00007fff, MAP_ROM);
	Arm7MapMemory(PGMARMRAM0,	0x10000000, 0x100003ff, MAP_RAM);
	Arm7MapMemory(PGMARMRAM2,	0x50000000, 0x500003ff, MAP_RAM);
	Arm7SetWriteWordHandler(kovsh_asic27a_arm7_write_word);
	Arm7SetWriteLongHandler(kovsh_asic27a_arm7_write_long);
	Arm7SetReadLongHandler(kovsh_asic27a_arm7_read_long);
	Arm7Close();
}
