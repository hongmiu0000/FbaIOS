
// ---------------------------------------------------------------------------
// [FbaPlayer] kovytzy3 - hack cua kovshp (PGM + ARM7 IGS027A), du lieu lon:
//   p0600 7 MB, sprite mau 9 file (128 MB), mat na 5 file (64 MB), am thanh 16 MB, 2 file ARM.
// Danh sach/kich thuoc/loai khop bang ROM cua driver kovytzy3 trong FBA HD (libfba.so).
// Thu tu file QUAN TRONG: cac file cung loai duoc nap noi tiep nhau theo thu tu nay.
// Loai 7 (ROM trong ARM): pgmGetRoms nap tung file vao CUNG mot vung => file SAU ghi de file TRUOC
// (armxtx.asic roi toi ytzyws.asic => thuc te dung ytzyws.asic).
static struct BurnRomInfo kovytzy3RomDesc[] = {
	{ "p0600.rom",		0x0700000, 0x2b383b6c, 1 | BRF_PRG | BRF_ESS },	//  0 68K Code

	{ "t0600.rom",		0x0800000, 0x29e43d4f, 2 | BRF_GRA },			//  1 Tile data

	{ "a0600.rom",		0x0800000, 0xd8167834, 3 | BRF_GRA },			//  2 Sprite Color Data
	{ "a0601.rom",		0x0800000, 0xff7a4373, 3 | BRF_GRA },			//  3
	{ "a0602.rom",		0x0800000, 0xbccee042, 3 | BRF_GRA },			//  4
	{ "a0540.rom",		0x0800000, 0x8c650078, 3 | BRF_GRA },			//  5
	{ "a0541.rom",		0x0800000, 0xa406a2ef, 3 | BRF_GRA },			//  6
	{ "a0542.rom",		0x0800000, 0xdd3371f3, 3 | BRF_GRA },			//  7
	{ "a0700.rom",		0x0800000, 0xebe66392, 3 | BRF_GRA },			//  8
	{ "a0701.rom",		0x0800000, 0xdac3f15a, 3 | BRF_GRA },			//  9
	{ "a0702.rom",		0x4000000, 0xb2eb30ed, 3 | BRF_GRA },			// 10

	{ "b0600.rom",		0x0800000, 0x7d3cd059, 4 | BRF_GRA },			// 11 Sprite Masks & Color Indexes
	{ "b0540.rom",		0x0800000, 0xc76e83fd, 4 | BRF_GRA },			// 12
	{ "be001.rom",		0x0800000, 0xa26f2048, 4 | BRF_GRA },			// 13
	{ "be002.rom",		0x0800000, 0x9454c6d3, 4 | BRF_GRA },			// 14
	{ "be003.rom",		0x2000000, 0x59450445, 4 | BRF_GRA },			// 15

	{ "m0600.rom",		0x1000000, 0x95b277fe, 5 | BRF_SND },			// 16 Samples

	{ "armxtx.asic",	0x0004000, 0xe328607e, 7 | BRF_PRG | BRF_ESS },	// 17 Internal ARM7 Rom
	{ "ytzyws.asic",	0x0004000, 0x5f98f7fe, 7 | BRF_PRG | BRF_ESS },	// 18 Internal ARM7 Rom
};

STDROMPICKEXT(kovytzy3, kovytzy3, pgm)
STD_ROM_FN(kovytzy3)

// ---------------------------------------------------------------------------
// 3 phan rieng cua ham khoi dong kovytzy3 trong FbnHD (tai tao tu hanh vi, khong phai ma nguon):
//
//  (1) Bang doi ma lenh 68K: bo xao tron ma lenh cua ban hack. ROM p0600 KHONG ma hoa theo kieu kovshp
//      (khong chay pgm_decrypt_kovshp!). Vung ma 0x100000-0x6fffff chua cac "tu lenh" gia; khi CPU LAY LENH
//      (khong phai khi doc du lieu) tu vung nay, tu lenh duoc doi qua bang (kovytzy3OpTab). Cac tu khong co
//      trong bang giu nguyen. Can sua Musashi: xem m68k_set_opcode_translate_callback.
//  (2) install_protection_asic27a_kovytzy3 (= install_protection_asic27a_kovytzy5 cua FbnHD) -
//      ban bien the cua bao ve kovshp, xem pgm_asic27a_type1.cpp.
//  (3) Ban va ROM ARM luc khoi dong (pPgmInitCallback): ghi 9 gia tri 16 bit vao ARM ROM va
//      tru 0x9e0 o 44 muc cua bang 8 byte/muc tai 0x2cec..0x2e4b. File ytzyws.asic de trong cac cho nay.
#include "pgm_kovytzy3_optab.h"

extern void install_protection_asic27a_kovytzy3();

static UINT16 kovytzy3XlatTable[0x10000];
static UINT8  kovytzy3Ram2[0x10000];   // RAM rieng tai 68K 0x820000-0x82ffff

static void kovytzy3Callback()
{
	UINT8 *rom = PGMARMROM;

#define KOVYTZY3_W16(off, val) do { rom[(off)] = (UINT8)((val) & 0xff); rom[(off) + 1] = (UINT8)(((val) >> 8) & 0xff); } while (0)
	KOVYTZY3_W16(0x2892, 0x0101);
	KOVYTZY3_W16(0x28a8, 0x0101);
	KOVYTZY3_W16(0x289e, 0x0107);
	KOVYTZY3_W16(0x28a4, 0x0108);
	KOVYTZY3_W16(0x2bf2, 0x1010);
	KOVYTZY3_W16(0x2bf4, 0x8010);
	KOVYTZY3_W16(0x2c92, 0x400f);
	KOVYTZY3_W16(0x2ce0, 0x6c1e);
	KOVYTZY3_W16(0x2ce2, 0x0048);
#undef KOVYTZY3_W16

	// 44 muc, moi muc 8 byte; gia tri 16 bit = (byte[0] << 8) | byte[3]; tru 0x9e0 roi ghi nguoc lai
	for (INT32 i = 0x2cec; i != 0x2e4c; i += 8) {
		UINT16 v = (UINT16)(((rom[i] << 8) | rom[i + 3]) - 0x9e0);
		rom[i]     = (UINT8)(v >> 8);
		rom[i + 3] = (UINT8)(v & 0xff);
	}
}

static INT32 kovytzy3Init()
{
	nPGMSpriteBufferHack      = 1;
	nPgmAsicRegionHackAddress = 0x3f0d;
	pPgmInitCallback          = kovytzy3Callback;
	pPgmProtCallback          = install_protection_asic27a_kovytzy3;

	INT32 nRet = pgmInit();
	if (nRet) return nRet;

	// (1) bang doi ma lenh 68K, ap dung khi PC nam trong 0x100000..0x6fffff
	memset(kovytzy3XlatTable, 0, sizeof(kovytzy3XlatTable));
	for (INT32 i = 0; i < KOVYTZY3_OPTAB_COUNT; i++) {
		kovytzy3XlatTable[kovytzy3OpTab[i][0]] = kovytzy3OpTab[i][1];
	}
	SekSetOpcodeTranslationTable(kovytzy3XlatTable, 0x100000, 0x6fffff);
	bprintf(PRINT_NORMAL, _T("[FbaPlayer] kovytzy3: doi ma lenh 68K da bat (can Musashi: arm64-v8a / x86_64)\n"));

	Arm7SetIdleLoopAddress(0x00000260);

	// FbnHD con chep 0x3fc byte tu ROM 68K (offset 0x3ff800) vao vung RAM tai 68K 0x828014.
	// Tro choi doc bang con tro 255 muc nay o 0x828014 + (chi so << 2) khi vao tran danh (neu khong co:
	// gia tri 0xdddddddd => nhay vao dia chi 0 => "ILLEGAL INSTRUCTION PC 00000006").
	// Trong FBNeo goc 0x820000-0x82ffff chi la ban sao (mirror) cua RAM 0x800000 (=> 0x808014, bang rong),
	// nen o day gan mot khoi RAM RIENG 64 KB vao 0x820000-0x82ffff va chep bang vao do.
	memset(kovytzy3Ram2, 0, sizeof(kovytzy3Ram2));
	memcpy(kovytzy3Ram2 + 0x8014, PGM68KROM + 0x3ff800, 0x3fc);
	SekOpen(0);
	SekMapMemory(kovytzy3Ram2, 0x820000, 0x82ffff, MAP_RAM);
	SekClose();

	return 0;
}

struct BurnDriver BurnDrvkovytzy3 = {
	"kovytzy3", "kovshp", "pgm", NULL, "2024",
	"Knights of Valour Super Heroes / Yi Tong Zhong Yuan 3 (hack)\0", "Imperfect Protection Emulation", "Hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING | BDF_CLONE | BDF_HACK, 4, HARDWARE_IGS_PGM | HARDWARE_IGS_USE_ARM_CPU, GBF_SCRFIGHT, 0,
	NULL, kovytzy3RomInfo, kovytzy3RomName, NULL, NULL, NULL, NULL, pgmInputInfo, kov115DIPInfo,
	kovytzy3Init, pgmExit, pgmFrame, pgmDraw, pgmScan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
