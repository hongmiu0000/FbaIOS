// Experimental IGW conversion driver for ytzy5 (gsjj_49f63679.cyc).
// Requires igw_m68k_dispatch.h hook and offline tools/convert_igw_49f63679.cjs output.
static struct BurnRomInfo kovfbaob6RomDesc[] = {
	{ "igw_program.bin", 0x600000, 0x1506286c, 1 | BRF_PRG | BRF_ESS },
	{ "ytzy5_t0600.rom", 0x800000, 0x29e43d4f, 2 | BRF_GRA },
	{ "ytzy5_t0601.rom", 0x800000, 0x32e82b98, 2 | BRF_GRA },
	{ "ytzy5_a0600.rom", 0x800000, 0xd8167834, 3 | BRF_GRA },
	{ "ytzy5_a0601.rom", 0x800000, 0xff7a4373, 3 | BRF_GRA },
	{ "ytzy5_a0602.rom", 0x800000, 0xe7a32959, 3 | BRF_GRA },
	{ "ytzy5_a0540.rom", 0x800000, 0xfc5c0c13, 3 | BRF_GRA },
	{ "ytzy5_a0541.rom", 0x800000, 0x17885303, 3 | BRF_GRA },
	{ "ytzy5_a0542.rom", 0x800000, 0x1ad2bc45, 3 | BRF_GRA },
	{ "ytzy5_a0543.rom", 0x800000, 0x1ad2bc45, 3 | BRF_GRA },
	{ "ytzy5_a0544.rom", 0x800000, 0x1ad2bc45, 3 | BRF_GRA },
	{ "ytzy5_b0600.rom", 0x800000, 0x7d3cd059, 4 | BRF_GRA },
	{ "ytzy5_b0540.rom", 0x800000, 0xee82081e, 4 | BRF_GRA },
	{ "ytzy5_b0541.rom", 0x800000, 0xd125605d, 4 | BRF_GRA },
	{ "ytzy5_b0542.rom", 0x800000, 0x1ad2bc45, 4 | BRF_GRA },
	{ "ytzy5_m0600.rom", 0x800f00, 0x6a2e79a2, 5 | BRF_SND },
	{ "ytzyws.asic", 0x4000, 0x5f98f7fe, 7 | BRF_PRG | BRF_ESS },
	// Upper 16 KiB of ARM7 ROM (0x4000..0x7fff); subtype 0 skips pgmGetRoms so PGMARMROM+0 stays intact.
	{ "armxtx.asic", 0x4000, 0xf1415990, BRF_PRG | BRF_ESS },
	{ "extram.rom", 0x200000, 0x8d89877e, 8 | BRF_PRG | BRF_ESS },
	{ "igw_dispatch.bin", 0x20000, 0x8644e76d, BRF_PRG | BRF_ESS },
};
STDROMPICKEXT(kovfbaob6, kovfbaob6, pgm)
STD_ROM_FN(kovfbaob6)

#ifdef EMU_M68K
extern "C" void m68k_set_igw_dispatch(const unsigned short *table);
#endif
extern void install_protection_asic27a_igwb2();
static UINT16 kovfbaob6Dispatch[0x10000];
static UINT8 kovfbaob6ExtraRam[0xe0000];

static INT32 kovfbaob6Exit()
{
#ifdef EMU_M68K
	m68k_set_igw_dispatch(NULL);
#endif
	return pgmExit();
}

static INT32 kovfbaob6Scan(INT32 action, INT32 *minimum)
{
	INT32 result = pgmScan(action, minimum);
	if (action & ACB_VOLATILE) {
		struct BurnArea area;
		memset(&area, 0, sizeof(area));
		area.Data = kovfbaob6ExtraRam;
		area.nLen = sizeof(kovfbaob6ExtraRam);
		area.szName = "IGW extended RAM";
		BurnAcb(&area);
	}
	return result;
}

static INT32 kovfbaob6Init()
{
#ifndef EMU_M68K
	// Cyclone lacks these instruction hooks: fail explicitly, never run wrong code.
	bprintf(PRINT_ERROR, _T("IGW driver requires the Musashi core (arm64/x86_64).\n"));
	return 1;
#else
	m68k_set_igw_dispatch(NULL);
	if (BurnLoadRom((UINT8*)kovfbaob6Dispatch, 19, 1)) return 1;
	for (INT32 i = 0; i < 0x10000; i++) {
		UINT8 *p = (UINT8*)kovfbaob6Dispatch + i * 2;
		UINT16 value = p[0] | (p[1] << 8);
		if (value && (value < 405 || value > 434)) return 1;
		kovfbaob6Dispatch[i] = value;
	}
	nPGMSpriteBufferHack = 1;
	nPgmAsicRegionHackAddress = 0x3f0d;
	pPgmInitCallback = kovytzy3Callback;
	pPgmProtCallback = install_protection_asic27a_igwb2;
	INT32 result = pgmInit();
	if (result) return result;
	if (BurnLoadRom(PGMARMROM + 0x4000, 17, 1)) {
		pgmExit();
		return 1;
	}
	// Allow selecting duplicate characters across P1-P4 (0x16b9f6: bne.b -> nop).
	if (PGM68KROM[(0x16b9f6 - 0x100000) ^ 1] == 0x66 &&
	    PGM68KROM[(0x16b9f7 - 0x100000) ^ 1] == 0xd0) {
		PGM68KROM[(0x16b9f6 - 0x100000) ^ 1] = 0x4e;
		PGM68KROM[(0x16b9f7 - 0x100000) ^ 1] = 0x71;
	}
	// Unlock Stage 9 (10M gate at 0x1a682c) & Loop 2 (12M gate at 0x1a687a) without score grind.
	static const UINT32 scoreGates[] = { 0x1a682c, 0x1a687a };
	for (INT32 i = 0; i < 2; i++) {
		INT32 base = scoreGates[i] - 0x100000;
		if (PGM68KROM[base ^ 1] == 0x74 && PGM68KROM[(base + 1) ^ 1] == 0x01) {
			PGM68KROM[(base + 1) ^ 1] = 0x00;
		}
	}
	// Unlock all 6 elemental swords (+0x3c..+0x41) across all 60 character-weapon rows.
	for (INT32 i = 0; i < 60; i++) {
		INT32 row = (0x2ee000 + i * 0x60) - 0x100000;
		for (INT32 b = 0x3c; b <= 0x41; b++) {
			if (PGM68KROM[(row + b) ^ 1] == 0) PGM68KROM[(row + b) ^ 1] = 1;
		}
	}
	Arm7SetIdleLoopAddress(0x260);
	// Empty 0x76 samples must release their Z80 sound slots instead of exhausting all voices.
	bIcsEmptyIrq = 1;
	memset(kovfbaob6ExtraRam, 0, sizeof(kovfbaob6ExtraRam));
	SekOpen(0);
	SekMapMemory(kovfbaob6ExtraRam, 0x820000, 0x8fffff, MAP_RAM);
	SekClose();
	m68k_set_igw_dispatch(kovfbaob6Dispatch);
	return 0;
#endif
}

struct BurnDriver BurnDrvkovfbaob6 = {
	"kovfbaob6", NULL, "pgm", NULL, "2026",
	"IGW ytzy5 conversion (experimental)\0", "Experimental: protection and startup not gameplay-validated", "Hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING | BDF_HACK, 4, HARDWARE_IGS_PGM | HARDWARE_IGS_USE_ARM_CPU, GBF_SCRFIGHT, 0,
	NULL, kovfbaob6RomInfo, kovfbaob6RomName, NULL, NULL, NULL, NULL, pgmInputInfo, kovshp101DIPInfo,
	kovfbaob6Init, kovfbaob6Exit, pgmFrame, pgmDraw, kovfbaob6Scan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
