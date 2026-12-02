// ---------------------------------------------------------------------------
// [FbaPlayer] kovshpdde - hack cua kovshp (PGM + ARM7 IGS027A), cung ho voi kovytzy3.
// Danh sach/kich thuoc/loai file khop bang ROM cua driver Kovshpdde trong FBA HD (libfba.so).
// Khac kovytzy3: bang doi ma lenh 68K rieng (pgm_kovshpdde_optab.h, vung 0x100000-0x7fffff),
// bang con tro chep tu ROM 68K offset 0x5b3fe5 (0x3fa byte), co them extram.rom (loai 8 => PGMUSER0, FbnHD cung nap).
// p0600hdde.rom trong zip dai 0x70000c byte (12 byte cuoi la phan thua; FbnHD chi dung 0x700000 dau, o day nap tron file
// de khop CRC/kich thuoc cua file => phan thua nam o 68K 0x800000.. bi RAM de len).
// armxtx.asic trong zip khong dung (FbnHD cung khong nap).
static struct BurnRomInfo kovshpddeRomDesc[] = {
	{ "extram.rom",			0x0200000, 0x8d89877e, 8 | BRF_PRG | BRF_ESS },	//  0 Ext RAM data (loai 8)

	{ "p0600hdde.rom",		0x070000c, 0xf796bd47, 1 | BRF_PRG | BRF_ESS },	//  1 68K Code

	{ "t0600.rom",			0x0800000, 0xb1526a98, 2 | BRF_GRA },			//  2 Tile data

	{ "a0600.rom",			0x0800000, 0x72643288, 3 | BRF_GRA },			//  3 Sprite Color Data
	{ "a0601.rom",			0x0800000, 0xf616385b, 3 | BRF_GRA },			//  4
	{ "a0602.rom",			0x0800000, 0xe12440bb, 3 | BRF_GRA },			//  5
	{ "a0540.rom",			0x0800000, 0x69b92d31, 3 | BRF_GRA },			//  6
	{ "a0541.rom",			0x0800000, 0xadfe9a7f, 3 | BRF_GRA },			//  7
	{ "a0542.rom",			0x0800000, 0x727af552, 3 | BRF_GRA },			//  8
	{ "a0543.rom",			0x0800000, 0x2d917e89, 3 | BRF_GRA },			//  9
	{ "a0544.rom",			0x0800000, 0xebd397b8, 3 | BRF_GRA },			// 10
	{ "a0545.rom",			0x0800000, 0x80f48438, 3 | BRF_GRA },			// 11

	{ "b0600.rom",			0x0800000, 0x0646c5ef, 4 | BRF_GRA },			// 12 Sprite Masks & Color Indexes
	{ "b0540.rom",			0x0800000, 0xc9f4f31c, 4 | BRF_GRA },			// 13
	{ "b0601.rom",			0x0800000, 0xc80668a3, 4 | BRF_GRA },			// 14
	{ "b0602.rom",			0x0800000, 0xca4ec4cd, 4 | BRF_GRA },			// 15

	{ "m0600.rom",			0x0800000, 0x41ec3314, 5 | BRF_SND },			// 16 Samples

	{ "kovshp_igs027a.bin",	0x0008000, 0x4fdc4c51, 7 | BRF_PRG | BRF_ESS },	// 17 Internal ARM7 Rom
};

STDROMPICKEXT(kovshpdde, kovshpdde, pgm)
STD_ROM_FN(kovshpdde)

// Khoi dong giong kovytzy3 (cung ban va ARM luc khoi dong kovytzy3Callback va cung bao ve kovytzy5), chi khac:
//  - bang doi ma lenh rieng, ap dung khi PC trong 0x100000..0x7fffff
//  - chep 0x3fa byte tu ROM 68K offset 0x5b3fe5 vao 68K 0x828014 (FbnHD: PGM68KRAM + 0x28014)
// FbnHD cho nhom driver nay RAM 68K 1 MB phang tai 0x800000-0x8fffff (FBNeo goc: 128 KB lap lai moi 0x20000),
// nen o day gan RAM rieng cho 0x820000-0x8fffff.
// Phu thuoc: kovytzy3Callback, install_protection_asic27a_kovytzy3 (khai bao truoc trong d_pgm.cpp / prot).
#include "pgm_kovshpdde_optab.h"

extern INT32 bIcsEmptyIrq;	// ics2115.cpp (them boi apply_patches.py)
static UINT16 kovshpddeXlatTable[0x10000];
static UINT8  kovshpddeRam2[0xe0000];   // RAM rieng tai 68K 0x820000-0x8fffff

static INT32 kovshpddeInit()
{
	nPGMSpriteBufferHack      = 1;
	nPgmAsicRegionHackAddress = 0x3f0d;
	pPgmInitCallback          = kovytzy3Callback;
	pPgmProtCallback          = install_protection_asic27a_kovytzy3;

	INT32 nRet = pgmInit();
	if (nRet) return nRet;

	memset(kovshpddeXlatTable, 0, sizeof(kovshpddeXlatTable));
	for (INT32 i = 0; i < KOVSHPDDE_OPTAB_COUNT; i++) {
		kovshpddeXlatTable[kovshpddeOpTab[i][0]] = kovshpddeOpTab[i][1];
	}
	SekSetOpcodeTranslationTable(kovshpddeXlatTable, 0x100000, 0x7fffff);
	bprintf(PRINT_NORMAL, _T("[FbaPlayer] kovshpdde: doi ma lenh 68K da bat (can Musashi: arm64-v8a / x86_64)\n"));

	Arm7SetIdleLoopAddress(0x00000260);

	// FBA HD: key-on voice ICS voi muc mau rong (0x76) => bao xong ngay, tranh ket slot Z80 (mat tieng dan)
	bIcsEmptyIrq = 1;

	memset(kovshpddeRam2, 0, sizeof(kovshpddeRam2));
	memcpy(kovshpddeRam2 + 0x8014, PGM68KROM + 0x5b3fe5, 0x3fa);
	SekOpen(0);
	SekMapMemory(kovshpddeRam2, 0x820000, 0x8fffff, MAP_RAM);
	SekClose();

	return 0;
}

struct BurnDriver BurnDrvkovshpdde = {
	"kovshpdde", NULL, "pgm", NULL, "2026",
	"Knights of Valour Super Heroes Plus / DDE (hack)\0", "Imperfect Protection Emulation", "Hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING | BDF_HACK, 4, HARDWARE_IGS_PGM | HARDWARE_IGS_USE_ARM_CPU, GBF_SCRFIGHT, 0,
	NULL, kovshpddeRomInfo, kovshpddeRomName, NULL, NULL, NULL, NULL, pgmInputInfo, kov115DIPInfo,
	kovshpddeInit, pgmExit, pgmFrame, pgmDraw, pgmScan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
