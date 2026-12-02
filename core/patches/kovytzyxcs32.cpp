// ---------------------------------------------------------------------------
// [FbaPlayer] kovytzyxcs32 - Knights of Valour Super Heroes / Yi Tong Zhong Yuan - New Legend (hack, 2025)
// PGM + ARM7 IGS027A:
//   - p0600xcs.rom (7 MB) da giai ma san (khong chay pgm_decrypt_kovshp).
//   - kovshp_igs027a.bin (32 KB) da va san kovshp_asic_patch (khong chay lai kovshp_asic_patch).
//   - Dung install_protection_asic27a_kovytzy3: map ASIC 0x500000-0x500005 (khong de len code/bang o 0x500400..0x5fffff)
//     va map tron 32 KB ARM7 ROM (0x0000-0x7fff).
//   - Cap RAM 68K rieng tai 0x820000-0x8fffff (tranh de len RAM chinh 0x800000-0x81ffff).
static struct BurnRomInfo kovytzyxcs32RomDesc[] = {
	{ "p0600xcs.rom",		0x0700000, 0x61011561, 1 | BRF_PRG | BRF_ESS },	//  0 68K Code

	{ "t0600.rom",			0x1000000, 0xb7cf8dce, 2 | BRF_GRA },			//  1 Tile data

	{ "arom",				0x4000000, 0xca7bc852, 3 | BRF_GRA },			//  2 Sprite Color Data

	{ "brom",				0x2000000, 0x50d26c88, 4 | BRF_GRA },			//  3 Sprite Masks & Color Indexes

	{ "m0600.rom",			0x0c00000, 0x762345d1, 5 | BRF_SND },			//  4 Samples

	{ "kovshp_igs027a.bin",	0x0008000, 0xb744ccef, 7 | BRF_PRG | BRF_ESS },	//  5 Internal ARM7 Rom
};

STDROMPICKEXT(kovytzyxcs32, kovytzyxcs32, pgm)
STD_ROM_FN(kovytzyxcs32)

extern void install_protection_asic27a_kovytzy3();

static UINT8 kovytzyxcs32Ram2[0xe0000];   // RAM rieng tai 68K 0x820000-0x8fffff

static INT32 kovytzyxcs32Scan(INT32 nAction, INT32 *pnMin)
{
	pgmScan(nAction, pnMin);

	if (nAction & ACB_MEMORY_RAM) {
		struct BurnArea ba;
		memset(&ba, 0, sizeof(ba));
		ba.Data		= kovytzyxcs32Ram2;
		ba.nLen		= sizeof(kovytzyxcs32Ram2);
		ba.nAddress	= 0x820000;
		ba.szName	= "68K RAM 2";
		BurnAcb(&ba);
	}

	return 0;
}

static INT32 kovytzyxcs32Init()
{
	nPGMSpriteBufferHack      = 1;
	nPgmAsicRegionHackAddress = 0x3f0d;
	pPgmInitCallback          = NULL;
	pPgmProtCallback          = install_protection_asic27a_kovytzy3;

	INT32 nRet = pgmInit();
	if (nRet) return nRet;

	Arm7SetIdleLoopAddress(0x00000260);

	memset(kovytzyxcs32Ram2, 0, sizeof(kovytzyxcs32Ram2));
	SekOpen(0);
	SekMapMemory(kovytzyxcs32Ram2, 0x820000, 0x8fffff, MAP_RAM);
	SekClose();

	return 0;
}

struct BurnDriver BurnDrvkovytzyxcs32 = {
	"kovytzyxcs32", NULL, "pgm", NULL, "2025",
	"Knights of Valour Super Heroes / Yi Tong Zhong Yuan - New Legend (hack)\0", "Imperfect Protection Emulation", "Hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING | BDF_HACK, 4, HARDWARE_IGS_PGM | HARDWARE_IGS_USE_ARM_CPU, GBF_SCRFIGHT, 0,
	NULL, kovytzyxcs32RomInfo, kovytzyxcs32RomName, NULL, NULL, NULL, NULL, pgmhInputInfo, kovchsDIPInfo,
	kovytzyxcs32Init, pgmExit, pgmFrame, pgmDraw, kovytzyxcs32Scan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
