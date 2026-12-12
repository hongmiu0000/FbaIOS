// Experimental IGW conversion driver for kov2pws4 / Yitong Zhongyuan 4 (gsjj_509dce36.cyc).
// Requires igw_m68k_dispatch.h hook and offline tools/convert_igw_509dce36.cjs output.
static struct BurnRomInfo kovfbaob7RomDesc[] = {
	{ "igw_program.bin", 0x700000, 0xf4522f4b, 1 | BRF_PRG | BRF_ESS },
	{ "t1200.rom", 0x800000, 0x58bf9a9b, 2 | BRF_GRA },
	{ "a1200.rom", 0x800000, 0xf93967d6, 3 | BRF_GRA },
	{ "a1201.rom", 0x800000, 0x21063ca7, 3 | BRF_GRA },
	{ "a1202.rom", 0x800000, 0x6c85d1f9, 3 | BRF_GRA },
	{ "a1203.rom", 0x800000, 0x34abdd35, 3 | BRF_GRA },
	{ "a1204.rom", 0x800000, 0xf3db5011, 3 | BRF_GRA },
	{ "b1200.rom", 0x800000, 0xd9cdb53e, 4 | BRF_GRA },
	{ "b1201.rom", 0x800000, 0x6960aa13, 4 | BRF_GRA },
	{ "b1202.rom", 0x800000, 0x79a23aee, 4 | BRF_GRA },
	{ "m1200_lo.rom", 0x200000, 0xffc741ac, 5 | BRF_SND },
	{ "m1200_hi.rom", 0x800000, 0x69979b18, 5 | BRF_SND },
	{ "igw_arm.bin", 0x004000, 0x66e4719a, 7 | BRF_PRG | BRF_ESS },
	{ "v200-16.rom", 0x400000, 0x19134a5f, 8 | BRF_PRG | BRF_ESS },
	{ "igw_dispatch.bin", 0x20000, 0xe0da53c3, BRF_PRG | BRF_ESS },
};
STDROMPICKEXT(kovfbaob7, kovfbaob7, pgm)
STD_ROM_FN(kovfbaob7)

#ifdef EMU_M68K
extern "C" void m68k_set_igw_dispatch(const unsigned short *table);
#endif
static UINT16 kovfbaob7Dispatch[0x10000];
static UINT8 kovfbaob7ExtraRam[0xe0000];

static INT32 kovfbaob7Exit()
{
#ifdef EMU_M68K
	m68k_set_igw_dispatch(NULL);
#endif
	return pgmExit();
}

static INT32 kovfbaob7Scan(INT32 action, INT32 *minimum)
{
	INT32 result = pgmScan(action, minimum);
	if (action & ACB_VOLATILE) {
		struct BurnArea area;
		memset(&area, 0, sizeof(area));
		area.Data = kovfbaob7ExtraRam;
		area.nLen = sizeof(kovfbaob7ExtraRam);
		area.szName = "IGW extended RAM";
		BurnAcb(&area);
	}
	return result;
}

static INT32 kovfbaob7Init()
{
#ifndef EMU_M68K
	// Cyclone lacks these instruction hooks: fail explicitly, never run wrong code.
	bprintf(PRINT_ERROR, _T("IGW driver requires the Musashi core (arm64/x86_64).\n"));
	return 1;
#else
	m68k_set_igw_dispatch(NULL);
	if (BurnLoadRom((UINT8*)kovfbaob7Dispatch, 14, 1)) return 1;
	for (INT32 i = 0; i < 0x10000; i++) {
		UINT8 *p = (UINT8*)kovfbaob7Dispatch + i * 2;
		UINT16 value = p[0] | (p[1] << 8);
		if (value && (value < 405 || value > 434)) return 1;
		kovfbaob7Dispatch[i] = value;
	}
	nPGMSpriteBufferHack = 1;
	nPgmAsicRegionHackAddress = 0x26ed;
	pPgmInitCallback = NULL;
	pPgmProtCallback = install_protection_asic27a_martmast;
	INT32 result = pgmInit();
	if (result) return result;
	// Original 14 MiB m1200 splits across ICS 0x200000..0x3fffff (2 MiB) and 0x800000..0xffffff (8 MiB).
	memcpy(ICSSNDROM + 0x200000, ICSSNDROM + 0x400000, 0x200000);
	memmove(ICSSNDROM + 0x800000, ICSSNDROM + 0x600000, 0x800000);
	memset(ICSSNDROM + 0x400000, 0, 0x400000);
	Arm7SetIdleLoopAddress(0x80000a6);
	bIcsEmptyIrq = 1;
	memset(kovfbaob7ExtraRam, 0, sizeof(kovfbaob7ExtraRam));

	// Unlock all hidden characters, EX forms, costumes, and VIP mode flags in $83f030..$83f0bc.
	// 0x49a8f6 clears $83f030..$83f0ff before SELECT MODE (0x498820) and character build (0x499516);
	// hooking there populates all platform key bytes cleanly without altering kovfbaob7.zip CRCs.
	{
		static const UINT8 origHook[6] = { 0x20, 0x7c, 0x00, 0x83, 0xf0, 0x30 };
		static const UINT8 jmpHook[6]  = { 0x4e, 0xf9, 0x00, 0x5d, 0x00, 0x00 };
		static const UINT8 unlockStub[86] = {
			0x48, 0xe7, 0xe0, 0xc0,             // movem.l d0-d2/a0-a1, -(a7)
			0x41, 0xf9, 0x00, 0x83, 0xf0, 0x30, // lea.l   $83f030.l, a0
			0x30, 0x3c, 0x00, 0xcf,             // move.w  #$cf, d0
			0x42, 0x18,                         // clr.b   (a0)+
			0x51, 0xc8, 0xff, 0xfc,             // dbf     d0, clr_loop
			0x43, 0xfa, 0x00, 0x2a,             // lea.l   tbl(pc), a1
			0x70, 0x00,                         // moveq   #$0, d0
			0x10, 0x19,                         // move.b  (a1)+, d0
			0x67, 0x18,                         // beq.b   done
			0x41, 0xf9, 0x00, 0x83, 0xf0, 0x00, // lea.l   $83f000.l, a0
			0xd1, 0xc0,                         // adda.l  d0, a0
			0x12, 0x19,                         // move.b  (a1)+, d1
			0x74, 0x00,                         // moveq   #$0, d2
			0x14, 0x19,                         // move.b  (a1)+, d2
			0x10, 0xc1,                         // move.b  d1, (a0)+
			0x52, 0x01,                         // addq.b  #$1, d1
			0x51, 0xca, 0xff, 0xfa,             // dbf     d2, inner
			0x60, 0xe2,                         // bra.b   outer
			0x4c, 0xdf, 0x03, 0x07,             // movem.l (a7)+, d0-d2/a0-a1
			0x4e, 0xf9, 0x00, 0x49, 0xa9, 0x06, // jmp     $49a906.l
			// tbl: (offset, start, count-1)
			0x30, 0x30, 0x0e,
			0x40, 0x40, 0x09,
			0x50, 0x50, 0x0c,
			0x60, 0x60, 0x02,
			0xae, 0x7e, 0x00,
			0xb0, 0x50, 0x04,
			0xb8, 0x58, 0x04,
			0x00
		};
		INT32 hookOff = 0x49a8f6 - 0x100000;
		INT32 stubOff = 0x5d0000 - 0x100000;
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

	SekOpen(0);
	SekMapMemory(kovfbaob7ExtraRam, 0x820000, 0x8fffff, MAP_RAM);
	SekClose();
	m68k_set_igw_dispatch(kovfbaob7Dispatch);
	return 0;
#endif
}

struct BurnDriver BurnDrvkovfbaob7 = {
	"kovfbaob7", NULL, "pgm", NULL, "2026",
	"IGW Yitong Zhongyuan 4 conversion\0", "Experimental: GSJJ 509dce36 (kov2pws4) conversion", "Hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING | BDF_HACK, 4, HARDWARE_IGS_PGM | HARDWARE_IGS_USE_ARM_CPU, GBF_SCRFIGHT, 0,
	NULL, kovfbaob7RomInfo, kovfbaob7RomName, NULL, NULL, NULL, NULL, pgmInputInfo, kovassgDIPInfo,
	kovfbaob7Init, kovfbaob7Exit, pgmFrame, pgmDraw, kovfbaob7Scan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
