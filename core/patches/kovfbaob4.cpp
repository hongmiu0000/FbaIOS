// Selector 655 candidate: program decode, protection and ROM/RAM mapping are assumptions; no gameplay validation.
static struct BurnRomInfo kovfbaob4RomDesc[] = {
 { "igw_program.bin", 0x700000, 0xae43550a, 1 | BRF_PRG | BRF_ESS },
 { "t0600.rom", 0x1000000, 0xd6d5bcda, 2 | BRF_GRA },
 { "a0600.rom", 0x4000000, 0x0d00d10c, 3 | BRF_GRA },
 { "b0600.rom", 0x2000000, 0x0cd3985f, 4 | BRF_GRA },
 { "m0600.rom", 0x100000d, 0x415573e8, 5 | BRF_SND },
 { "igw_dispatch.bin", 0x20000, 0xa8fe3ea8, BRF_PRG | BRF_ESS },
};
STDROMPICKEXT(kovfbaob4, kovfbaob4, pgm)
STD_ROM_FN(kovfbaob4)

#ifdef EMU_M68K
extern "C" void m68k_set_igw_dispatch(const unsigned short *table);
#endif
#include <stdio.h>
extern char g_system_dir[];
extern void install_protection_asic27_kov();
extern INT32 pgmZ80BusAlways;
static UINT16 kovfbaob4Dispatch[0x10000];
static UINT8 kovfbaob4ExtraRam[0xe0000];
static UINT8 kovfbaob4ProtectionRam[0x10000];
// Selector 655 runtime copies these word-swapped bytes to 0x090100.
static const UINT8 kovfbaob4ProtectionKey[32] = {
	0x70, 0x6a, 0x67, 0x11, 0x0c, 0xe7, 0xc3, 0x9d,
	0x08, 0xb3, 0x8e, 0x5b, 0x24, 0xde, 0x5a, 0x77,
	0x6d, 0x9b, 0x96, 0x41, 0x2c, 0xf6, 0xe1, 0xb0,
	0x58, 0xa3, 0x3e, 0x0b, 0xb8, 0xbf, 0x8e, 0xb1,
};
static UINT8 kovfbaob4Bios[0x80000];
static void (*kovfbaob4AsicReset)() = NULL;

static INT32 kovfbaob4LoadBios()
{
	char path[4096];
	INT32 length = snprintf(path, sizeof(path), "%s/kovfbaob4_bios.bin", g_system_dir);
	if (!g_system_dir[0] || length < 0 || length >= (INT32)sizeof(path)) {
		bprintf(PRINT_ERROR, _T("IGW: invalid system directory for kovfbaob4_bios.bin.\n"));
		return 1;
	}
	FILE *file = fopen(path, "rb");
	if (!file) {
		bprintf(PRINT_ERROR, _T("IGW: cannot open kovfbaob4_bios.bin in system directory.\n"));
		return 1;
	}
	size_t size = fread(kovfbaob4Bios, 1, sizeof(kovfbaob4Bios), file);
	INT32 extra = fgetc(file);
	INT32 failed = ferror(file);
	fclose(file);
	UINT32 crc = 0xffffffff;
	for (size_t i = 0; i < size; i++) {
		crc ^= kovfbaob4Bios[i];
		for (INT32 bit = 0; bit < 8; bit++)
			crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1)));
	}
	if (failed || size != sizeof(kovfbaob4Bios) || extra != EOF || (crc ^ 0xffffffffU) != 0x52327cc6U) {
		bprintf(PRINT_ERROR, _T("IGW: kovfbaob4_bios.bin must be 0x80000 bytes with CRC32 52327cc6.\n"));
		memset(kovfbaob4Bios, 0, sizeof(kovfbaob4Bios));
		return 1;
	}
	return 0;
}

static void kovfbaob4Reset()
{
	if (kovfbaob4AsicReset) kovfbaob4AsicReset();
	// The reconstructed file is already in FBNeo's word-swapped 68K memory layout.
	memcpy(PGM68KBIOS, kovfbaob4Bios, sizeof(kovfbaob4Bios));
	SekReset(0);
}

static void kovfbaob4InstallProtection()
{
	install_protection_asic27_kov();
	kovfbaob4AsicReset = pPgmResetCallback;
	pPgmResetCallback = kovfbaob4Reset;
}

static INT32 kovfbaob4Exit()
{
#ifdef EMU_M68K
	m68k_set_igw_dispatch(NULL);
#endif
	INT32 result = pgmExit();
	kovfbaob4AsicReset = NULL;
	memset(kovfbaob4Bios, 0, sizeof(kovfbaob4Bios));
	return result;
}

static INT32 kovfbaob4Scan(INT32 action, INT32 *minimum)
{
	INT32 result = pgmScan(action, minimum);
	if (action & ACB_VOLATILE) {
		struct BurnArea area;
		memset(&area, 0, sizeof(area));
		area.Data = kovfbaob4ExtraRam;
		area.nLen = sizeof(kovfbaob4ExtraRam);
		area.szName = "IGW extended RAM";
		BurnAcb(&area);
		area.Data = kovfbaob4ProtectionRam;
		area.nLen = sizeof(kovfbaob4ProtectionRam);
		area.szName = "IGW protection RAM";
		BurnAcb(&area);
	}
	return result;
}

static INT32 kovfbaob4Init()
{
#ifndef EMU_M68K
	// Cyclone lacks these instruction hooks: fail explicitly, never run wrong code.
	bprintf(PRINT_ERROR, _T("IGW driver requires the Musashi core (arm64/x86_64).\n"));
	return 1;
#else
	m68k_set_igw_dispatch(NULL);
	if (BurnLoadRom((UINT8*)kovfbaob4Dispatch, 5, 1)) return 1;
	for (INT32 i = 0; i < 0x10000; i++) {
		UINT8 *p = (UINT8*)kovfbaob4Dispatch + i * 2;
		UINT16 value = p[0] | (p[1] << 8);
		if (value && (value < 405 || value > 434)) return 1;
		kovfbaob4Dispatch[i] = value;
	}
	if (kovfbaob4LoadBios()) return 1;
	nPGMSpriteBufferHack = 1;
	pPgmProtCallback = kovfbaob4InstallProtection;
	INT32 result = pgmInit();
	if (result) {
		pPgmProtCallback = NULL;
		pPgmResetCallback = NULL;
		nPGMSpriteBufferHack = 0;
		kovfbaob4AsicReset = NULL;
		memset(kovfbaob4Bios, 0, sizeof(kovfbaob4Bios));
		return result;
	}
	// Read a nonzero ROM byte at both character eligibility checks. The
	// program buffer is word-swapped; the original ROM zip remains unchanged.
	const INT32 characterChecks[] = { 0x12c466 - 0x100000, 0x6e5382 - 0x100000 };
	for (INT32 i = 0; i < 2; i++) {
		INT32 offset = characterChecks[i];
		PGM68KROM[offset + 0] = 0x3f;
		PGM68KROM[offset + 1] = 0x00;
		PGM68KROM[offset + 2] = 0x01;
		PGM68KROM[offset + 3] = 0xf7;
	}
	// Five roster entries have their second eligibility byte clear.
	const INT32 characterFlags[] = { 50, 56, 67, 69, 71 };
	for (INT32 i = 0; i < 5; i++) {
		INT32 address = 0x6d2c02 - 0x100000 + characterFlags[i] * 2 + 1;
		PGM68KROM[address ^ 1] = 1;
	}
	// This game writes Z80 sound code while the bus is disconnected.
	pgmZ80BusAlways = 1;
	// Empty 0x76 samples must release their Z80 sound slots instead of exhausting all voices.
	bIcsEmptyIrq = 1;
	memset(kovfbaob4ExtraRam, 0, sizeof(kovfbaob4ExtraRam));
	memset(kovfbaob4ProtectionRam, 0, sizeof(kovfbaob4ProtectionRam));
	memcpy(kovfbaob4ProtectionRam + 0x100, kovfbaob4ProtectionKey, sizeof(kovfbaob4ProtectionKey));
	SekOpen(0);
	SekMapMemory(kovfbaob4ProtectionRam, 0x090000, 0x09ffff, MAP_RAM);
	SekMapMemory(kovfbaob4ExtraRam, 0x820000, 0x8fffff, MAP_RAM);
	SekClose();
	m68k_set_igw_dispatch(kovfbaob4Dispatch);
	return 0;
#endif
}

struct BurnDriver BurnDrvkovfbaob4 = {
	"kovfbaob4", NULL, "pgm", NULL, "2026",
	"IGW selector 655 conversion (experimental)\0", "Experimental: protection and startup not gameplay-validated", "Hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	// Libretro requires the WORKING bit to attempt initialization; this is not a gameplay claim.
	BDF_GAME_WORKING | BDF_HACK, 4, HARDWARE_IGS_PGM, GBF_SCRFIGHT, 0,
	NULL, kovfbaob4RomInfo, kovfbaob4RomName, NULL, NULL, NULL, NULL, pgmInputInfo, kov115DIPInfo,
	kovfbaob4Init, kovfbaob4Exit, pgmFrame, pgmDraw, kovfbaob4Scan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
