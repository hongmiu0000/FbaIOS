// Experimental IGW conversion driver for Tam Quoc Chien Ky 2 - Suong Han Cuu Chau (Noi trac V).
// 2026-12-14: zip re-cut from the IGW stream (old cut was shifted: a1200 +24, a1201 +16, a1202 +8,
// a1204 -8 incl. 8-byte entry header, a1205 = header + 1.8 MB + sound junk) => a1200..a1202 = kov2p originals,
// a1204 = kov2pshjz release CRC, a1205 trimmed to 2 MB.

static struct BurnRomInfo kov2pshjzvBiosRomDesc[] = {
	{ "shjz_t01s_b.rom",			0x200000, 0x715dfb69, BRF_GRA | BRF_BIOS },	// 0x80 - 8x8 Text Layer Tiles
	{ "pgm_m01s.rom",				0x200000, 0x45ae7159, BRF_SND | BRF_BIOS },	// 0x81 - Samples

	{ "pgm_p01s.u20",				0x020000, 0xe42b166e, BRF_PRG | BRF_BIOS },	// 0x82 - 68K BIOS (V0001, older)
	{ "pgm_p02s.u20",				0x020000, 0x78c15fa2, BRF_PRG | BRF_BIOS },	// 0x83 - 68K BIOS (V0001, newer)
};

static struct BurnRomInfo kov2pshjzvRomDesc[] = {
	{ "shjz_32m.u8",				0x600000, 0x948158f5, 1 | BRF_PRG | BRF_ESS },

	{ "shjz_t1200.u21",				0x800000, 0xe2455a70, 2 | BRF_GRA },

	{ "pgm_a1200.u1",				0x800000, 0xceeb81d8, 3 | BRF_GRA },
	{ "pgm_a1201.u4",				0x800000, 0x21063ca7, 3 | BRF_GRA },
	{ "pgm_a1202.u6",				0x800000, 0x4bb92fae, 3 | BRF_GRA },
	{ "pgm_a1203.u8",				0x800000, 0xe73cb627, 3 | BRF_GRA },
	{ "shjz_a1204.u10",				0x200000, 0xb767c89e, 3 | BRF_GRA },
	{ "shjz_a1205.u11",				0x200000, 0x6931b40f, 3 | BRF_GRA },

	{ "pgm_b1200.u5",				0x800000, 0xbed7d994, 4 | BRF_GRA },
	{ "shjz_b1201.u7",				0x800000, 0xbb88684a, 4 | BRF_GRA },
	{ "shjz_b1202.u8",				0x200000, 0x9b7bbdc2, 4 | BRF_GRA },

	{ "shjz_m1201.u4",				0x400000, 0x5d5bce72, 5 | BRF_SND },
	{ "shjz_m1200.u3",				0x800000, 0xd8bee5b6, 5 | BRF_SND },

	{ "shjz_igs027a_china.bin",		0x004000, 0x686e0910, 7 | BRF_PRG | BRF_ESS },

	{ "shjz_16m.u23",				0x400000, 0x2575ebfa, 8 | BRF_PRG | BRF_ESS },
};

STDROMPICKEXT(kov2pshjzv, kov2pshjzv, kov2pshjzvBios)
STD_ROM_FN(kov2pshjzv)

static INT32 kov2pshjzvInit()
{
	nPGMSpriteBufferHack = 1;

	INT32 nRet = kov2pInit();

	if (nRet == 0)
	{
		memmove(ICSSNDROM + 0x200000, ICSSNDROM + 0x800000, 0x400000);
		memmove(ICSSNDROM + 0x800000, ICSSNDROM + 0xc00000, 0x800000);
		memset( ICSSNDROM + 0x1000000, 0,                   0x400000);

		if (PGMARMROM[0x26f] == 0x0a)
			PGMARMROM[0x26f] = 0xea;

		// Unlock all characters in all modes (bypass $8053a8/$8053ac/$8053b0 lock masks & anti-cheat reset)
		static const UINT32 u32[][2] = {
			{ 0x5c2970, 0x07ffffff },
			{ 0x5c297a, 0x07ffffff },
			{ 0x5c2984, 0xffffffff },
			{ 0x5c4b26, 0x07ffffff },
			{ 0x5c4b40, 0x07ffffff },
		};
		for (INT32 i = 0; i < 5; i++) {
			UINT32 o = u32[i][0] - 0x100000;
			UINT32 v = u32[i][1];
			for (INT32 j = 0; j < 4; j++)
				PGM68KROM[(o + j) ^ 1] = (v >> (24 - j * 8)) & 0xff;
		}
		static const UINT32 u16[][2] = {
			{ 0x5c4b58, 0x72ff }, // moveq #-1, d1
			{ 0x5c2f70, 0x4e71 }, // nop (always unlocked in char select)
		};
		for (INT32 i = 0; i < 2; i++) {
			UINT32 o = u16[i][0] - 0x100000;
			UINT32 v = u16[i][1];
			PGM68KROM[(o + 0) ^ 1] = (v >> 8) & 0xff;
			PGM68KROM[(o + 1) ^ 1] =  v       & 0xff;
		}
	}

	return nRet;
}

struct BurnDriver BurnDrvkov2pshjzv = {
	"kov2pshjzv", "kov2p", "pgm", NULL, "2026",
	"Knights of Valour 2 Plus - Shuang Han Jiu Zhou (V-Zone Beta)\0", NULL, "hack", "PolyGame Master",
	L"Knights of Valour 2 Plus - Shuang Han Jiu Zhou (V-Zone Beta)\0\u4e09\u56fd\u6218\u7eaa 2 Plus - \u971c\u5bd2\u4e5d\u5dde (\u5185\u6d4b\u7248V\u533a)\0", NULL, L"IGW", NULL,
	BDF_GAME_WORKING | BDF_CLONE | BDF_HACK, 4, HARDWARE_IGS_PGM | HARDWARE_IGS_USE_ARM_CPU, GBF_SCRFIGHT, 0,
	NULL, kov2pshjzvRomInfo, kov2pshjzvRomName, NULL, NULL, NULL, NULL, pgmInputInfo, kovassgDIPInfo,
	kov2pshjzvInit, pgmExit, pgmFrame, pgmDraw, pgmScan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
