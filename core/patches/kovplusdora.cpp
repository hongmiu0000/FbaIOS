
// ---------------------------------------------------------------------------
// [FbaPlayer] kovplusdora - Knights of Valour Plus - Doraemon (Mod)
// Clone of kovplus (ver. 119) adding Doraemon as the 11th playable character (ID 0x3F)
// with custom 5bpp PGM sprites (a0603/b0601) and 16 custom ICS2115 sounds (m0600 bank 0x48).
static struct BurnRomInfo kovplusdoraRomDesc[] = {
	{ "dora_p0603_v119.u1",	0x0500000, 0xe5374d30, 1 | BRF_PRG | BRF_ESS },	//  0 68K Code (expanded 5 MB)

	{ "pgm_t0600.u11",		0x0800000, 0x4acc1ad6, 2 | BRF_GRA },			//  1 Tile data

	{ "pgm_a0600.u2",		0x0800000, 0xd8167834, 3 | BRF_GRA },			//  2 Sprite Color Data
	{ "pgm_a0601.u4",		0x0800000, 0xff7a4373, 3 | BRF_GRA },			//  3
	{ "pgm_a0602.u6",		0x0800000, 0xe7a32959, 3 | BRF_GRA },			//  4
	{ "dora_a0603.u9",		0x0400000, 0x18f1575f, 3 | BRF_GRA },			//  5 (+ Doraemon color data)

	{ "pgm_b0600.u5",		0x0800000, 0x7d3cd059, 4 | BRF_GRA },			//  6 Sprite Masks & Color Indexes
	{ "dora_b0601.u7",		0x0800000, 0xf55acae3, 4 | BRF_GRA },			//  7 (expanded 8 MB + Doraemon masks)

	{ "dora_m0600.u3",		0x0800000, 0xbda7f548, 5 | BRF_SND },			//  8 Samples (expanded 8 MB + 16 Doraemon WAVs)

	{ "kov_igs027a.bin",	0x0004000, 0x00000000, 7 | BRF_PRG | BRF_ESS | BRF_NODUMP }, // 9 Internal ARM7 Rom
};

STDROMPICKEXT(kovplusdora, kovplusdora, pgm)
STD_ROM_FN(kovplusdora)

struct BurnDriver BurnDrvkovplusdora = {
	"kovplusdora", "kovplus", "pgm", NULL, "2026",
	"Knights of Valour Plus - Doraemon (Mod)\0", NULL, "hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING | BDF_CLONE | BDF_HACK, 4, HARDWARE_IGS_PGM, GBF_SCRFIGHT, 0,
	NULL, kovplusdoraRomInfo, kovplusdoraRomName, NULL, NULL, NULL, NULL, pgmInputInfo, kov115DIPInfo,
	kovInit, pgmExit, pgmFrame, pgmDraw, pgmScan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
