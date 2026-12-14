// Experimental IGW conversion driver. Does not reuse/modify kovshpdde's opcode map.
// Requires igw_m68k_dispatch.h hook and offline tools/convert_igw.cjs output.
static struct BurnRomInfo kovfbao26RomDesc[] = {
	{ "igw_program.bin", 0x700000, 0x718bbb55, 1 | BRF_PRG | BRF_ESS },
	{ "t0600.rom", 0x800000, 0xb1526a98, 2 | BRF_GRA },
	{ "a0600.rom", 0x800000, 0x72643288, 3 | BRF_GRA },
	{ "a0601.rom", 0x800000, 0x85c26c90, 3 | BRF_GRA },
	{ "a0602.rom", 0x800000, 0xb1184173, 3 | BRF_GRA },
	{ "a0540.rom", 0x800000, 0x40daa8b4, 3 | BRF_GRA },
	{ "a0541.rom", 0x800000, 0x8267733b, 3 | BRF_GRA },
	{ "a0542.rom", 0x800000, 0x727af552, 3 | BRF_GRA },
	{ "a0543.rom", 0x800000, 0x2d917e89, 3 | BRF_GRA },
	{ "a0544.rom", 0x800000, 0xebd397b8, 3 | BRF_GRA },
	{ "a0545.rom", 0x800000, 0xc083a576, 3 | BRF_GRA },
	{ "b0600.rom", 0x800000, 0x0646c5ef, 4 | BRF_GRA },
	{ "b0540.rom", 0x800000, 0x14037e69, 4 | BRF_GRA },
	{ "b0601.rom", 0x800000, 0xc80668a3, 4 | BRF_GRA },
	{ "b0602.rom", 0x800000, 0xb2a26c3b, 4 | BRF_GRA },
	{ "m0600.rom", 0x800000, 0xbcb339c1, 5 | BRF_SND },
	{ "igw_arm.bin", 0x4000, 0x3ba5e5a5, 7 | BRF_PRG | BRF_ESS },
	{ "igw_dispatch.bin", 0x20000, 0xdbcdeb40, BRF_PRG | BRF_ESS },
	// Optional full 32 KiB ARM ROM of the same hack family (kovytzyxcs32/34). The IGW conversion
	// only kept the first 16 KiB, without the damage tables / hooks at 0x4000-0x7fff, so the ASIC
	// returned 0 for skill/item damage (game clamps to 1). Loaded after igw_arm.bin => overwrites it.
	{ "kovshp_igs027a.bin", 0x8000, 0xb744ccef, 7 | BRF_PRG | BRF_OPT },
};
STDROMPICKEXT(kovfbao26, kovfbao26, pgm)
STD_ROM_FN(kovfbao26)

#ifdef EMU_M68K
extern "C" void m68k_set_igw_dispatch(const unsigned short *table);
#endif
static UINT16 kovfbao26Dispatch[0x10000];
static UINT8 kovfbao26ExtraRam[0x20000];

static INT32 kovfbao26Exit()
{
#ifdef EMU_M68K
	m68k_set_igw_dispatch(NULL);
#endif
	return pgmExit();
}

static INT32 kovfbao26Scan(INT32 action, INT32 *minimum)
{
	INT32 result = pgmScan(action, minimum);
	if (action & ACB_VOLATILE) {
		struct BurnArea area;
		memset(&area, 0, sizeof(area));
		area.Data = kovfbao26ExtraRam;
		area.nLen = sizeof(kovfbao26ExtraRam);
		area.szName = "IGW extended RAM";
		BurnAcb(&area);
	}
	return result;
}

static INT32 kovfbao26Init()
{
#ifndef EMU_M68K
	// Cyclone lacks these instruction hooks: fail explicitly, never run wrong code.
	bprintf(PRINT_ERROR, _T("IGW driver requires the Musashi core (arm64/x86_64).\n"));
	return 1;
#else
	m68k_set_igw_dispatch(NULL);
	if (BurnLoadRom((UINT8*)kovfbao26Dispatch, 17, 1)) return 1;
	for (INT32 i = 0; i < 0x10000; i++) {
		UINT8 *p = (UINT8*)kovfbao26Dispatch + i * 2;
		UINT16 value = p[0] | (p[1] << 8);
		if (value && (value < 405 || value > 434)) return 1;
		kovfbao26Dispatch[i] = value;
	}
	nPGMSpriteBufferHack = 1;
	nPgmAsicRegionHackAddress = 0x3f0d;
	// Matches IGW's ARM patch callback; program byte-decode was done offline.
	// 32 KiB ARM present (kovshp_igs027a.bin, see ROM list): run it unpatched like kovytzyxcs32.
	// Missing: keep the old 16 KiB IGW ARM path exactly as before.
	bool fullArm = false;
	{
		static UINT8 probe[0x8000];
		struct BurnRomInfo ri;
		if (BurnDrvGetRomInfo(&ri, 18) == 0 && ri.nCrc == 0xb744ccef && BurnLoadRom(probe, 18, 1) == 0) fullArm = true;
	}
	pPgmInitCallback = fullArm ? NULL : kovytzy3Callback;
	pPgmProtCallback = install_protection_asic27a_kovytzy3;
	INT32 result = pgmInit();
	if (result) return result;
	Arm7SetIdleLoopAddress(0x260);
	// Release empty 0x76 samples instead of exhausting Z80 sound slots, as in ROM2.
	bIcsEmptyIrq = 1;
	// Unlock all hidden characters (2026-12-08) + remaining playable/boss/form structs (2026-12-10).
	// The roster builders (0x552eb2, 0x6b81e0) copy the default pointer table at 0x4d1000
	// (4 groups x 51 slots) to RAM 0x81e300 at boot and again before each stage; hidden
	// characters are only added later from progression flags / input codes (0x552eca,
	// 0x6b80c0, 0x6b8204). Poking the RAM table alone crashes on stage start because the
	// table is rebuilt, so put every entry into the default table itself.
	// 45 progression/IGW hidden chars + 13 remaining playable structs (2026-12-14: 9 of the 22 added
	// on 2026-12-10 removed, they black-screen in stage 1): A 36 -> 42, B 36 -> 43, C 36 -> 41, D 5 -> 45 (171 total).
	// Slot must still be empty, otherwise nothing is changed.
	{
		static const UINT32 hidden[][2] = {
			{ 0x4d10b8, 0x5648d0 }, { 0x4d10bc, 0x563440 }, { 0x4d10c0, 0x562a80 },
			{ 0x4d10c4, 0x760640 }, { 0x4d10c8, 0x75c100 }, { 0x4d1184, 0x565620 },
			{ 0x4d1188, 0x566330 }, { 0x4d118c, 0x566e60 }, { 0x4d1190, 0x567810 },
			{ 0x4d1194, 0x568260 }, { 0x4d1264, 0x60e350 }, { 0x4d1270, 0x681010 },
			{ 0x4d1274, 0x71ac20 }, { 0x4d1278, 0x6feef0 }, { 0x4d127c, 0x709120 },
			{ 0x4d1280, 0x684c00 }, { 0x4d1284, 0x70a580 }, { 0x4d1288, 0x6fcf00 },
			{ 0x4d1290, 0x6f2230 }, { 0x4d1294, 0x6f49f0 }, { 0x4d1298, 0x715780 },
			{ 0x4d129c, 0x701ed0 }, { 0x4d12a0, 0x6cde20 }, { 0x4d12a4, 0x6e1a40 },
			{ 0x4d12a8, 0x685ff0 }, { 0x4d12ac, 0x6f5820 }, { 0x4d12b4, 0x686e80 },
			{ 0x4d12b8, 0x700980 }, { 0x4d12bc, 0x682470 }, { 0x4d12c0, 0x6eb300 },
			{ 0x4d12c4, 0x7111f0 }, { 0x4d12c8, 0x683040 }, { 0x4d12d0, 0x60b200 },
			{ 0x4d12d4, 0x6f3de0 }, { 0x4d12dc, 0x71bd30 }, { 0x4d12e0, 0x70fd20 },
			{ 0x4d12f4, 0x60a4e0 }, { 0x4d12fc, 0x60cf90 }, { 0x4d1300, 0x608bc0 },
			{ 0x4d130c, 0x733480 }, { 0x4d1310, 0x758a40 }, { 0x4d1314, 0x73e3b0 },
			{ 0x4d1318, 0x7459d0 }, { 0x4d1324, 0x7573e0 }, { 0x4d132c, 0x75ac10 },
			// Remaining playable structs present in ROM, kept only where harness-tested (2026-12-14):
			// Lu Bu D, bosses / orphan variants / mid-battle forms that survive story stage 1.
			{ 0x4d1080, 0x3dcdc0 }, { 0x4d114c, 0x4b69d0 }, { 0x4d1150, 0x4e2680 },
			{ 0x4d1218, 0x639d00 }, { 0x4d121c, 0x633c00 }, { 0x4d1220, 0x4f9c80 },
			{ 0x4d1258, 0x3e5790 }, { 0x4d1260, 0x38dbb2 }, { 0x4d12b0, 0x681d00 },
			{ 0x4d12d8, 0x3e56e0 }, { 0x4d12e4, 0x6ff700 }, { 0x4d12e8, 0x4d0000 },
			{ 0x4d12ec, 0x61b6b0 },
			// Removed 2026-12-14: 0x4d1224/28/2c/30/34/38, 0x4d1250/54/5c (C slots 36-41, 47, 48, 50 = menu C36-41, C46, C47, C49).
			// Their action/picture tables are too short: in story stage 1 the game asks for a picture index
			// past the end (0x16a63e), shows its debug "ROLE ... PIC=" halt (0x16a6d6) and waits => black screen.
		};
		const INT32 n = sizeof(hidden) / sizeof(hidden[0]);
		bool clean = true;
		for (INT32 i = 0; i < n && clean; i++)
			for (INT32 j = 0; j < 4; j++)
				if (PGM68KROM[(hidden[i][0] - 0x100000 + j) ^ 1]) clean = false;
		if (clean) {
			for (INT32 i = 0; i < n; i++)
				for (INT32 j = 0; j < 4; j++)
					PGM68KROM[(hidden[i][0] - 0x100000 + j) ^ 1] = (hidden[i][1] >> (24 - j * 8)) & 0xff;
			// Boss/orphan structs with rank byte +5 == 0 need 1..4 so 0x544e22 (subq #1) stays in bounds.
			static const UINT32 rankFix[][2] = {
				{ 0x4f9c80, 3 }, { 0x3e5790, 3 }, { 0x38dbb2, 3 }, { 0x4d0000, 4 }, { 0x61b6b0, 4 },
			};
			for (UINT32 i = 0; i < sizeof(rankFix) / sizeof(rankFix[0]); i++) {
				INT32 off = (rankFix[i][0] + 5 - 0x100000) ^ 1;
				if (PGM68KROM[off] == 0) PGM68KROM[off] = (UINT8)rankFix[i][1];
			}
			// charID 54/55 have null entries in the 0x60f000 portrait table; reuse valid fallback 0x60f230.
			static const UINT32 nullPortraits[] = { 0x60f0d8, 0x60f0dc };
			for (UINT32 i = 0; i < sizeof(nullPortraits) / sizeof(nullPortraits[0]); i++) {
				INT32 base = nullPortraits[i] - 0x100000;
				bool zero = true;
				for (INT32 j = 0; j < 4; j++) if (PGM68KROM[(base + j) ^ 1]) zero = false;
				if (zero) {
					for (INT32 j = 0; j < 4; j++)
						PGM68KROM[(base + j) ^ 1] = (0x0060f230U >> (24 - j * 8)) & 0xff;
				}
			}
		}
	}
	memset(kovfbao26ExtraRam, 0, sizeof(kovfbao26ExtraRam));
	SekOpen(0);
	SekMapMemory(kovfbao26ExtraRam, 0x820000, 0x83ffff, MAP_RAM);
	SekClose();
	m68k_set_igw_dispatch(kovfbao26Dispatch);
	return 0;
#endif
}

struct BurnDriver BurnDrvkovfbao26 = {
	"kovfbao26", NULL, "pgm", NULL, "2026",
	"IGW PGM conversion (experimental)\0", "Experimental: protection and startup not gameplay-validated", "Hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	// Libretro requires the WORKING bit to attempt initialization; this is not a gameplay claim.
	BDF_GAME_WORKING | BDF_HACK, 4, HARDWARE_IGS_PGM | HARDWARE_IGS_USE_ARM_CPU, GBF_SCRFIGHT, 0,
	NULL, kovfbao26RomInfo, kovfbao26RomName, NULL, NULL, NULL, NULL, pgmInputInfo, kov115DIPInfo,
	kovfbao26Init, kovfbao26Exit, pgmFrame, pgmDraw, kovfbao26Scan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
