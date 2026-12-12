// Experimental IGW conversion driver for gsjj_7038dd84.cyc (HERO v100 / kovshp hack).
// Requires igw_m68k_dispatch.h hook and offline tools/convert_igw_7038dd84.cjs output.
static struct BurnRomInfo kovfbaob8RomDesc[] = {
	{ "igw_program.bin", 0x700000, 0x67fed512, 1 | BRF_PRG | BRF_ESS },
	{ "t.rom", 0x1000000, 0x8807b36e, 2 | BRF_GRA },
	{ "a.rom", 0x4000000, 0xf3a5c7fc, 3 | BRF_GRA },
	{ "b.rom", 0x2000000, 0x7a14e318, 4 | BRF_GRA },
	{ "m.rom", 0x800000, 0xc613fb9b, 5 | BRF_SND },
	{ "igw_arm.bin", 0x4000, 0xae526645, 7 | BRF_PRG | BRF_ESS },
	{ "igw_dispatch.bin", 0x20000, 0x0ffde933, BRF_PRG | BRF_ESS },
};
STDROMPICKEXT(kovfbaob8, kovfbaob8, pgm)
STD_ROM_FN(kovfbaob8)

#ifdef EMU_M68K
extern "C" void m68k_set_igw_dispatch(const unsigned short *table);
#endif
static UINT16 kovfbaob8Dispatch[0x10000];
static UINT8 kovfbaob8ExtraRam[0xe0000];

static INT32 kovfbaob8Exit()
{
#ifdef EMU_M68K
	m68k_set_igw_dispatch(NULL);
#endif
	return pgmExit();
}

static INT32 kovfbaob8Scan(INT32 action, INT32 *minimum)
{
	INT32 result = pgmScan(action, minimum);
	if (action & ACB_VOLATILE) {
		struct BurnArea area;
		memset(&area, 0, sizeof(area));
		area.Data = kovfbaob8ExtraRam;
		area.nLen = sizeof(kovfbaob8ExtraRam);
		area.szName = "IGW extended RAM";
		BurnAcb(&area);
	}
	return result;
}

static INT32 kovfbaob8Init()
{
#ifndef EMU_M68K
	// Cyclone lacks these instruction hooks: fail explicitly, never run wrong code.
	bprintf(PRINT_ERROR, _T("IGW driver requires the Musashi core (arm64/x86_64).\n"));
	return 1;
#else
	m68k_set_igw_dispatch(NULL);
	if (BurnLoadRom((UINT8*)kovfbaob8Dispatch, 6, 1)) return 1;
	for (INT32 i = 0; i < 0x10000; i++) {
		UINT8 *p = (UINT8*)kovfbaob8Dispatch + i * 2;
		UINT16 value = p[0] | (p[1] << 8);
		if (value && (value < 405 || value > 434)) return 1;
		kovfbaob8Dispatch[i] = value;
	}
	nPGMSpriteBufferHack = 1;
	nPgmAsicRegionHackAddress = 0x3f0d;
	pPgmInitCallback = kovytzy3Callback;
	pPgmProtCallback = install_protection_asic27a_igwb2;
	INT32 result = pgmInit();
	if (result) return result;
	Arm7SetIdleLoopAddress(0x260);
	bIcsEmptyIrq = 1;

	// Unlock all 24 character flags at $801100..$801117 before building the $8220a0 roster.
	// Setting any zero flag to 1 satisfies both char-select checks (0x4a03e0..0x4a168e)
	// and the in-game anti-tamper reset guard (0x4a1f42..0x4a20aa).
	{
		static const UINT8 origHook[6] = { 0x48, 0xe7, 0xe0, 0x80, 0x74, 0x00 };
		static const UINT8 jmpHook[6]  = { 0x4e, 0xf9, 0x00, 0x60, 0x00, 0x00 };
		static const UINT8 unlockStub[34] = {
			0x48, 0xe7, 0xe0, 0x80,             // movem.l d0-d2/a0, -(a7)
			0x41, 0xf9, 0x00, 0x80, 0x11, 0x00, // lea.l   $801100.l, a0
			0x70, 0x17,                         // moveq   #$17, d0 (24 bytes)
			0x4a, 0x10,                         // tst.b   (a0)
			0x66, 0x04,                         // bne.b   +4
			0x10, 0xbc, 0x00, 0x01,             // move.b  #$1, (a0)
			0x52, 0x88,                         // addq.l  #$1, a0
			0x51, 0xc8, 0xff, 0xf4,             // dbf     d0, loop
			0x74, 0x00,                         // moveq   #$0, d2
			0x4e, 0xf9, 0x00, 0x4a, 0x16, 0x0c  // jmp     $4a160c.l
		};
		INT32 hookOff = 0x4a1606 - 0x100000;
		INT32 stubOff = 0x600000 - 0x100000;
		INT32 ok = 1;
		for (INT32 j = 0; j < 6; j++) {
			if (PGM68KROM[(hookOff + j) ^ 1] != origHook[j]) ok = 0;
		}
		for (UINT32 j = 0; j < sizeof(unlockStub); j++) {
			if (PGM68KROM[(stubOff + j) ^ 1] != 0x00) ok = 0;
		}
		if (ok) {
			for (UINT32 j = 0; j < sizeof(unlockStub); j++) {
				PGM68KROM[(stubOff + j) ^ 1] = unlockStub[j];
			}
			for (INT32 j = 0; j < 6; j++) {
				PGM68KROM[(hookOff + j) ^ 1] = jmpHook[j];
			}
		}
	}

	memset(kovfbaob8ExtraRam, 0, sizeof(kovfbaob8ExtraRam));
	SekOpen(0);
	SekMapMemory(kovfbaob8ExtraRam, 0x820000, 0x8fffff, MAP_RAM);
	SekClose();
	m68k_set_igw_dispatch(kovfbaob8Dispatch);
	return 0;
#endif
}

struct BurnDriver BurnDrvkovfbaob8 = {
	"kovfbaob8", NULL, "pgm", NULL, "2026",
	"IGW HERO 7038dd84 conversion (full roster)\0", "Experimental: GSJJ 7038dd84 (HERO v100) with all 24 roster flags unlocked", "Hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING | BDF_HACK, 4, HARDWARE_IGS_PGM | HARDWARE_IGS_USE_ARM_CPU, GBF_SCRFIGHT, 0,
	NULL, kovfbaob8RomInfo, kovfbaob8RomName, NULL, NULL, NULL, NULL, pgmInputInfo, kovshp101DIPInfo,
	kovfbaob8Init, kovfbaob8Exit, pgmFrame, pgmDraw, kovfbaob8Scan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
