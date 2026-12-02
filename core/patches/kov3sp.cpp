
// ---------------------------------------------------------------------------
// [FbaPlayer] Knights of Valour 3 Special/Plus (hack của kov3 V104)
// Bản hack chỉ thay chương trình, ROM trong IGS036, nền (bgl/bgh);
// các ROM còn lại lấy từ kov3.zip (romset cha).
static struct BurnRomInfo kov3spRomDesc[] = {
	{ "kov3p_igs036_china.rom",    0x0004000, 0x58a90d1f, BRF_PRG | BRF_ESS },
	{ "kov3p_v104cn_raw.bin",      0x0800000, 0xaf89e976, BRF_PRG | BRF_ESS },
	{ "kov3_text.u1",              0x0200000, 0x198b52d6, BRF_GRA },
	{ "kov3p_bgl.u6",              0x1000000, 0xfb51ce9f, BRF_GRA },
	{ "kov3p_bgh.u7",              0x1000000, 0xa5b7d383, BRF_GRA },
	{ "kov3_mapl0.u15",            0x2000000, 0x9e569bf7, BRF_GRA },
	{ "kov3_maph0.u16",            0x2000000, 0x6f200ad8, BRF_GRA },
	{ "kov3_spa0.u17",             0x4000000, 0x3a1e58a9, BRF_GRA },
	{ "kov3_spb0.u10",             0x4000000, 0x90396065, BRF_GRA },
	{ "kov3_wave0.u13",            0x4000000, 0xaa639152, BRF_SND },
	{ "blank_kov3_china_card.pg2", 0x0000108, 0xbd5a968f, BRF_OPT },
	{ "kov3_sram",                 0x0010000, 0xd9608102, BRF_OPT },
};
STD_ROM_PICK(kov3sp)
STD_ROM_FN(kov3sp)

struct BurnDriver BurnDrvkov3sp = {
	"kov3sp", "kov3", NULL, NULL, "2024",
	"Knights of Valour 3 Special (hack of V104, China)\0", NULL,
	"hack", "PolyGame Master 2",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING | BDF_CLONE | BDF_HACK, 4, HARDWARE_IGS_PGM2, GBF_SCRFIGHT, 0,
	NULL, kov3spRomInfo, kov3spRomName, NULL, NULL, NULL, NULL,
	pgm2cInputInfo, pgm2cDIPInfo,
	kov3Init, pgm2Exit, pgm2Frame, pgm2DoDraw, pgm2Scan,
	NULL, 0x4000, 512, 240, 4, 3
};
