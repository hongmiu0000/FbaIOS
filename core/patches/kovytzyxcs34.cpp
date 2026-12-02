// ---------------------------------------------------------------------------
// [FbaPlayer] kovytzyxcs34 - ban doi ten file cua kovytzyxcs32 (cung CRC/kich thuoc, khac ten p0600KLsx.rom / khoaivshp_igs027a.bin).
// Dung chung kovytzyxcs32Init va kovytzyxcs32Scan khai bao ngay phia tren trong d_pgm.cpp.
static struct BurnRomInfo kovytzyxcs34RomDesc[] = {
	{ "p0600KLsx.rom",		0x0700000, 0x61011561, 1 | BRF_PRG | BRF_ESS },	//  0 68K Code

	{ "t0600.rom",			0x1000000, 0xb7cf8dce, 2 | BRF_GRA },			//  1 Tile data

	{ "arom",				0x4000000, 0xca7bc852, 3 | BRF_GRA },			//  2 Sprite Color Data

	{ "brom",				0x2000000, 0x50d26c88, 4 | BRF_GRA },			//  3 Sprite Masks & Color Indexes

	{ "m0600.rom",			0x0c00000, 0x762345d1, 5 | BRF_SND },			//  4 Samples

	{ "khoaivshp_igs027a.bin",	0x0008000, 0xb744ccef, 7 | BRF_PRG | BRF_ESS },	//  5 Internal ARM7 Rom
};

STDROMPICKEXT(kovytzyxcs34, kovytzyxcs34, pgm)
STD_ROM_FN(kovytzyxcs34)

struct BurnDriver BurnDrvkovytzyxcs34 = {
	"kovytzyxcs34", NULL, "pgm", NULL, "2025",
	"Knights of Valour Super Heroes / Yi Tong Zhong Yuan - New Legend (34)\0", "Imperfect Protection Emulation", "Hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING | BDF_HACK, 4, HARDWARE_IGS_PGM | HARDWARE_IGS_USE_ARM_CPU, GBF_SCRFIGHT, 0,
	NULL, kovytzyxcs34RomInfo, kovytzyxcs34RomName, NULL, NULL, NULL, NULL, pgmhInputInfo, kovchsDIPInfo,
	kovytzyxcs32Init, pgmExit, pgmFrame, pgmDraw, kovytzyxcs32Scan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
