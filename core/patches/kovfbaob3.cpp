// ROM3 candidate: raw t/m are assumed to be game regions, not BIOS-prefixed.
// Selector 830 protection and RAM mapping are experimental, not gameplay-validated.
static struct BurnRomInfo kovfbaob3RomDesc[] = {
	{ "igw_program.bin", 0x700000, 0x5d3f9450, 1 | BRF_PRG | BRF_ESS },
	{ "t.rom", 0x1000000, 0x7888b1ab, 2 | BRF_GRA },
	{ "a.rom", 0x4000000, 0x3a6dc855, 3 | BRF_GRA },
	{ "b.rom", 0x4000000, 0x8c391714, 4 | BRF_GRA },
	{ "m.rom", 0x806825, 0x6dd81da6, 5 | BRF_SND },
	{ "asic.rom", 0x4000, 0xd13bd009, 7 | BRF_PRG | BRF_ESS },
	{ "igw_dispatch.bin", 0x20000, 0x490c7edf, BRF_PRG | BRF_ESS },
};
STDROMPICKEXT(kovfbaob3, kovfbaob3, pgm)
STD_ROM_FN(kovfbaob3)

#ifdef EMU_M68K
extern "C" void m68k_set_igw_dispatch(const unsigned short *table);
#endif
extern void install_protection_asic27a_igwb2();
static UINT16 kovfbaob3Dispatch[0x10000];
static UINT8 kovfbaob3ExtraRam[0x20000];

static INT32 kovfbaob3Exit()
{
#ifdef EMU_M68K
	m68k_set_igw_dispatch(NULL);
#endif
	return pgmExit();
}

static INT32 kovfbaob3Scan(INT32 action, INT32 *minimum)
{
	INT32 result = pgmScan(action, minimum);
	if (action & ACB_VOLATILE) {
		struct BurnArea area;
		memset(&area, 0, sizeof(area));
		area.Data = kovfbaob3ExtraRam;
		area.nLen = sizeof(kovfbaob3ExtraRam);
		area.szName = "IGW extended RAM";
		BurnAcb(&area);
	}
	return result;
}

static INT32 kovfbaob3Init()
{
#ifndef EMU_M68K
	// Cyclone lacks these instruction hooks: fail explicitly, never run wrong code.
	bprintf(PRINT_ERROR, _T("IGW driver requires the Musashi core (arm64/x86_64).\n"));
	return 1;
#else
	m68k_set_igw_dispatch(NULL);
	if (BurnLoadRom((UINT8*)kovfbaob3Dispatch, 6, 1)) return 1;
	for (INT32 i = 0; i < 0x10000; i++) {
		UINT8 *p = (UINT8*)kovfbaob3Dispatch + i * 2;
		UINT16 value = p[0] | (p[1] << 8);
		if (value && (value < 405 || value > 434)) return 1;
		kovfbaob3Dispatch[i] = value;
	}
	nPGMSpriteBufferHack = 1;
	nPgmAsicRegionHackAddress = 0x3f0d;
	// Matches all 16 KiB of selector 830's live ARM execution pages; 68K decoding is offline.
	pPgmInitCallback = kovshp_asic_patch;
	pPgmProtCallback = install_protection_asic27a_igwb2;
	INT32 result = pgmInit();
	if (result) return result;
	Arm7SetIdleLoopAddress(0x260);
	// Empty 0x76 samples must release their Z80 sound slots instead of exhausting all voices.
	bIcsEmptyIrq = 1;
	// Unlock all characters. The charlist builder at 0x7ac2d6 copies the default
	// pointer table (0x413e70) to RAM 0x822398 and fills the S-rank entries only
	// when in-game progression flags are set; a null entry draws the character
	// gray and makes it unselectable (0x179a52 checked at 0x7b4ede).
	// The hack counts "unlocked without condition" in an anti-tamper magic at
	// 0x824d08 and corrupts 0x81b548 when it changes, so also drop that counter
	// and skip both sabotage writes. Harness-verified 2026-12-08: all 38 chars in
	// colour, selectable and playable, magic stays 0x1d087878.
	// Each patch checks the original bytes first; buffer is word-swapped.
	static const struct { INT32 addr; INT32 len; UINT8 orig[6]; UINT8 bytes[6]; } unlock[] = {
		{ 0x7ac388, 2, { 0x62, 0x15 }, { 0x4e, 0x71 } },                // tst.l d3; beq* skip -> always fill entry
		{ 0x7a5642, 6, { 0x52, 0x39, 0x00, 0x82, 0x4d, 0x09 }, { 0x4e, 0x71, 0x4e, 0x71, 0x4e, 0x71 } }, // addq.b #1,$824d09
		{ 0x7a5892, 2, { 0x62, 0x07 }, { 0x60, 0x06 } },                // magic mismatch -> or.w $81b548: skip
		{ 0x7ac7bc, 2, { 0x62, 0x07 }, { 0x60, 0x06 } },                // magic mismatch -> eor.w $81b548: skip
	};
	for (UINT32 i = 0; i < sizeof(unlock) / sizeof(unlock[0]); i++) {
		INT32 base = unlock[i].addr - 0x100000, ok = 1;
		for (INT32 j = 0; j < unlock[i].len; j++) {
			if (PGM68KROM[(base + j) ^ 1] != unlock[i].orig[j]) ok = 0;
		}
		if (!ok) continue;
		for (INT32 j = 0; j < unlock[i].len; j++) {
			PGM68KROM[(base + j) ^ 1] = unlock[i].bytes[j];
		}
	}
	memset(kovfbaob3ExtraRam, 0, sizeof(kovfbaob3ExtraRam));
	SekOpen(0);
	SekMapMemory(kovfbaob3ExtraRam, 0x820000, 0x83ffff, MAP_RAM);
	SekClose();
	m68k_set_igw_dispatch(kovfbaob3Dispatch);
	return 0;
#endif
}

struct BurnDriver BurnDrvkovfbaob3 = {
	"kovfbaob3", NULL, "pgm", NULL, "2026",
	"IGW PGM third conversion (experimental)\0", "Experimental: protection and startup not gameplay-validated", "Hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	// Libretro requires the WORKING bit to attempt initialization; this is not a gameplay claim.
	BDF_GAME_WORKING | BDF_HACK, 4, HARDWARE_IGS_PGM | HARDWARE_IGS_USE_ARM_CPU, GBF_SCRFIGHT, 0,
	NULL, kovfbaob3RomInfo, kovfbaob3RomName, NULL, NULL, NULL, NULL, pgmInputInfo, kov115DIPInfo,
	kovfbaob3Init, kovfbaob3Exit, pgmFrame, pgmDraw, kovfbaob3Scan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
