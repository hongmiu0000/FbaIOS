// Experimental IGW conversion driver. Does not reuse/modify kovshpdde's opcode map.
// Requires igw_m68k_dispatch.h hook and offline tools/convert_igw.cjs output.
static struct BurnRomInfo kovfbaob2RomDesc[] = {
	{ "igw_program.bin", 0x700000, 0x054975b7, 1 | BRF_PRG | BRF_ESS },
	{ "t0600.rom", 0x800000, 0xb1526a98, 2 | BRF_GRA },
	{ "a0600.rom", 0x800000, 0x72643288, 3 | BRF_GRA },
	{ "a0601.rom", 0x800000, 0x85c26c90, 3 | BRF_GRA },
	{ "a0602.rom", 0x800000, 0xb1184173, 3 | BRF_GRA },
	{ "a0540.rom", 0x800000, 0xd86a1a20, 3 | BRF_GRA },
	{ "a0541.rom", 0x800000, 0x7d1ea95f, 3 | BRF_GRA },
	{ "a0542.rom", 0x800000, 0x6d4b6822, 3 | BRF_GRA },
	{ "a0543.rom", 0x800000, 0x8461c8fd, 3 | BRF_GRA },
	{ "b0600.rom", 0x800000, 0x0646c5ef, 4 | BRF_GRA },
	{ "b0540.rom", 0x800000, 0x689b0eaa, 4 | BRF_GRA },
	{ "b0601.rom", 0x800000, 0xe9b3b459, 4 | BRF_GRA },
	{ "b0602.rom", 0x800000, 0x08b4b9c0, 4 | BRF_GRA },
	{ "m0600.rom", 0x800000, 0xb68235e9, 5 | BRF_SND },
	{ "igw_arm.bin", 0x4000, 0x3ba5e5a5, 7 | BRF_PRG | BRF_ESS },
	{ "igw_dispatch.bin", 0x20000, 0xacad507a, BRF_PRG | BRF_ESS },
	// Optional full 32 KiB ARM ROM of the same hack family (kovytzyxcs32/34). The IGW conversion
	// only kept the first 16 KiB, without the damage tables / hooks at 0x4000-0x7fff, so the ASIC
	// returned 0 for skill/item damage (game clamps to 1). Loaded after igw_arm.bin => overwrites it.
	{ "kovshp_igs027a.bin", 0x8000, 0xb744ccef, 7 | BRF_PRG | BRF_OPT },
};
STDROMPICKEXT(kovfbaob2, kovfbaob2, pgm)
STD_ROM_FN(kovfbaob2)

#ifdef EMU_M68K
extern "C" void m68k_set_igw_dispatch(const unsigned short *table);
#endif
extern void install_protection_asic27a_igwb2();
static UINT16 kovfbaob2Dispatch[0x10000];
static UINT8 kovfbaob2ExtraRam[0x20000];

static INT32 kovfbaob2Exit()
{
#ifdef EMU_M68K
	m68k_set_igw_dispatch(NULL);
#endif
	return pgmExit();
}

static INT32 kovfbaob2Scan(INT32 action, INT32 *minimum)
{
	INT32 result = pgmScan(action, minimum);
	if (action & ACB_VOLATILE) {
		struct BurnArea area;
		memset(&area, 0, sizeof(area));
		area.Data = kovfbaob2ExtraRam;
		area.nLen = sizeof(kovfbaob2ExtraRam);
		area.szName = "IGW extended RAM";
		BurnAcb(&area);
	}
	return result;
}

static INT32 kovfbaob2Init()
{
#ifndef EMU_M68K
	// Cyclone lacks these instruction hooks: fail explicitly, never run wrong code.
	bprintf(PRINT_ERROR, _T("IGW driver requires the Musashi core (arm64/x86_64).\n"));
	return 1;
#else
	m68k_set_igw_dispatch(NULL);
	if (BurnLoadRom((UINT8*)kovfbaob2Dispatch, 15, 1)) return 1;
	for (INT32 i = 0; i < 0x10000; i++) {
		UINT8 *p = (UINT8*)kovfbaob2Dispatch + i * 2;
		UINT16 value = p[0] | (p[1] << 8);
		if (value && (value < 405 || value > 434)) return 1;
		kovfbaob2Dispatch[i] = value;
	}
	nPGMSpriteBufferHack = 1;
	nPgmAsicRegionHackAddress = 0x3f0d;
	// Matches all 16 KiB of selector 525's live ARM execution pages; 68K decoding is offline.
	// 32 KiB ARM present (kovshp_igs027a.bin, see ROM list): run it unpatched like kovytzyxcs32.
	// Missing: keep the old 16 KiB IGW ARM path exactly as before.
	bool fullArm = false;
	{
		static UINT8 probe[0x8000];
		struct BurnRomInfo ri;
		if (BurnDrvGetRomInfo(&ri, 16) == 0 && ri.nCrc == 0xb744ccef && BurnLoadRom(probe, 16, 1) == 0) fullArm = true;
	}
	pPgmInitCallback = fullArm ? NULL : kovshp_asic_patch;
	pPgmProtCallback = install_protection_asic27a_igwb2;
	INT32 result = pgmInit();
	if (result) return result;
	Arm7SetIdleLoopAddress(0x260);
	// Empty 0x76 samples must release their Z80 sound slots instead of exhausting all voices.
	bIcsEmptyIrq = 1;
	memset(kovfbaob2ExtraRam, 0, sizeof(kovfbaob2ExtraRam));
	SekOpen(0);
	SekMapMemory(kovfbaob2ExtraRam, 0x820000, 0x83ffff, MAP_RAM);
	SekClose();
	m68k_set_igw_dispatch(kovfbaob2Dispatch);
	return 0;
#endif
}

struct BurnDriver BurnDrvkovfbaob2 = {
	"kovfbaob2", NULL, "pgm", NULL, "2026",
	"IGW PGM second conversion (experimental)\0", "Experimental: protection and startup not gameplay-validated", "Hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	// Libretro requires the WORKING bit to attempt initialization; this is not a gameplay claim.
	BDF_GAME_WORKING | BDF_HACK, 4, HARDWARE_IGS_PGM | HARDWARE_IGS_USE_ARM_CPU, GBF_SCRFIGHT, 0,
	NULL, kovfbaob2RomInfo, kovfbaob2RomName, NULL, NULL, NULL, NULL, pgmInputInfo, kov115DIPInfo,
	kovfbaob2Init, kovfbaob2Exit, pgmFrame, pgmDraw, kovfbaob2Scan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
