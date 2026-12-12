// Experimental IGW conversion driver for game 424 (gsjj_2569b2c2.cyc / ytzyws).
// Requires igw_m68k_dispatch.h hook and offline tools/convert_igw_2569b2c2.cjs output.
static struct BurnRomInfo kovfbaob5RomDesc[] = {
	{ "igw_program.bin", 0x600000, 0x780503c4, 1 | BRF_PRG | BRF_ESS },
	{ "t0600.rom", 0x800000, 0x29e43d4f, 2 | BRF_GRA },
	{ "a0600.rom", 0x800000, 0xd8167834, 3 | BRF_GRA },
	{ "a0601.rom", 0x800000, 0xff7a4373, 3 | BRF_GRA },
	{ "a0602.rom", 0x800000, 0x5e73350f, 3 | BRF_GRA },
	{ "a0540.rom", 0x800000, 0x1cc2afa6, 3 | BRF_GRA },
	{ "a0541.rom", 0x800000, 0xaf7af251, 3 | BRF_GRA },
	{ "b0600.rom", 0x800000, 0x7d3cd059, 4 | BRF_GRA },
	{ "b0540.rom", 0x800000, 0x6f83d76c, 4 | BRF_GRA },
	{ "be001.rom", 0x800000, 0x51ef464e, 4 | BRF_GRA },
	{ "m0600.rom", 0x800000, 0x57379116, 5 | BRF_SND },
	{ "ytzyws.asic", 0x4000, 0x1728bce3, 7 | BRF_PRG | BRF_ESS },
	// Upper 16 KiB of ARM7 ROM (0x4000..0x7fff); subtype 0 skips pgmGetRoms so PGMARMROM+0 stays intact.
	{ "armxtx.asic", 0x4000, 0xc7f2c4fc, BRF_PRG | BRF_ESS },
	{ "igw_dispatch.bin", 0x20000, 0x2a2eb2d9, BRF_PRG | BRF_ESS },
};
STDROMPICKEXT(kovfbaob5, kovfbaob5, pgm)
STD_ROM_FN(kovfbaob5)

#ifdef EMU_M68K
extern "C" void m68k_set_igw_dispatch(const unsigned short *table);
#endif
extern void install_protection_asic27a_igwb2();
static UINT16 kovfbaob5Dispatch[0x10000];
static UINT8 kovfbaob5ExtraRam[0x20000];

static INT32 kovfbaob5Exit()
{
#ifdef EMU_M68K
	m68k_set_igw_dispatch(NULL);
#endif
	return pgmExit();
}

static INT32 kovfbaob5Scan(INT32 action, INT32 *minimum)
{
	INT32 result = pgmScan(action, minimum);
	if (action & ACB_VOLATILE) {
		struct BurnArea area;
		memset(&area, 0, sizeof(area));
		area.Data = kovfbaob5ExtraRam;
		area.nLen = sizeof(kovfbaob5ExtraRam);
		area.szName = "IGW extended RAM";
		BurnAcb(&area);
	}
	return result;
}

static INT32 kovfbaob5Init()
{
#ifndef EMU_M68K
	// Cyclone lacks these instruction hooks: fail explicitly, never run wrong code.
	bprintf(PRINT_ERROR, _T("IGW driver requires the Musashi core (arm64/x86_64).\n"));
	return 1;
#else
	m68k_set_igw_dispatch(NULL);
	if (BurnLoadRom((UINT8*)kovfbaob5Dispatch, 13, 1)) return 1;
	for (INT32 i = 0; i < 0x10000; i++) {
		UINT8 *p = (UINT8*)kovfbaob5Dispatch + i * 2;
		UINT16 value = p[0] | (p[1] << 8);
		if (value && (value < 405 || value > 434)) return 1;
		kovfbaob5Dispatch[i] = value;
	}
	nPGMSpriteBufferHack = 1;
	nPgmAsicRegionHackAddress = 0x3f0d;
	pPgmInitCallback = kovytzy3Callback;
	pPgmProtCallback = install_protection_asic27a_igwb2;
	INT32 result = pgmInit();
	if (result) return result;
	if (BurnLoadRom(PGMARMROM + 0x4000, 12, 1)) {
		pgmExit();
		return 1;
	}
	// Unlock Stage 9 & Loop 2 without score grind (Phong Van mode, $813534==1):
	// 0x1a682c (30M score gate for Stage 9) and 0x1a687a (40M score gate for Loop 2)
	// both start with "moveq #1, d2" (74 01). Changing to "moveq #0, d2" (74 00)
	// clears the gate while keeping Loop 2's ending at 0x1a68dc intact.
	static const UINT32 scoreGates[] = { 0x1a682c, 0x1a687a };
	for (INT32 i = 0; i < 2; i++) {
		INT32 base = scoreGates[i] - 0x100000;
		if (PGM68KROM[base ^ 1] == 0x74 && PGM68KROM[(base + 1) ^ 1] == 0x01) {
			PGM68KROM[(base + 1) ^ 1] = 0x00;
		}
	}
	// Unlock all 6 special swords (0x18..0x1d) and item 0x21 (at rank 0) for all 24 chars:
	// normal 12 chars in 0x2ee000..0x2ef67f (60 rows), Vo Song 12 chars in 0x405400..0x405f9f.
	for (INT32 i = 0; i < 60; i++) {
		INT32 row = (0x2ee000 + i * 0x60) - 0x100000;
		for (INT32 b = 0x3c; b <= 0x41; b++) {
			if (PGM68KROM[(row + b) ^ 1] == 0) PGM68KROM[(row + b) ^ 1] = 1;
		}
		if ((i % 5) == 0 && PGM68KROM[(row + 0x45) ^ 1] == 0) PGM68KROM[(row + 0x45) ^ 1] = 1;
	}
	static const UINT32 vsItemTables[] = { 0x405400, 0x405600, 0x405800, 0x405a00, 0x405c00, 0x405e00 };
	for (INT32 t = 0; t < 6; t++) {
		for (INT32 r = 0; r < 5; r++) {
			INT32 row = (vsItemTables[t] + r * 0x60) - 0x100000;
			for (INT32 b = 0x18; b <= 0x1d; b++) {
				if (PGM68KROM[(row + b) ^ 1] == 0) PGM68KROM[(row + b) ^ 1] = 1;
			}
			if (r == 0 && PGM68KROM[(row + 0x21) ^ 1] == 0) PGM68KROM[(row + 0x21) ^ 1] = 1;
		}
	}
	Arm7SetIdleLoopAddress(0x260);
	// Empty 0x76 samples must release their Z80 sound slots instead of exhausting all voices.
	bIcsEmptyIrq = 1;
	memset(kovfbaob5ExtraRam, 0, sizeof(kovfbaob5ExtraRam));
	SekOpen(0);
	SekMapMemory(kovfbaob5ExtraRam, 0x820000, 0x83ffff, MAP_RAM);
	SekClose();
	m68k_set_igw_dispatch(kovfbaob5Dispatch);
	return 0;
#endif
}

struct BurnDriver BurnDrvkovfbaob5 = {
	"kovfbaob5", NULL, "pgm", NULL, "2026",
	"IGW ytzyws conversion (experimental)\0", "Experimental: protection and startup not gameplay-validated", "Hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING | BDF_HACK, 4, HARDWARE_IGS_PGM | HARDWARE_IGS_USE_ARM_CPU, GBF_SCRFIGHT, 0,
	NULL, kovfbaob5RomInfo, kovfbaob5RomName, NULL, NULL, NULL, NULL, pgmInputInfo, kov115DIPInfo,
	kovfbaob5Init, kovfbaob5Exit, pgmFrame, pgmDraw, kovfbaob5Scan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
