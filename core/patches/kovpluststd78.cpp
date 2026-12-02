
// ---------------------------------------------------------------------------
// [FbaPlayer] kovpluststd78 - Tun Shi Tian Di 78 (hack cua kovplus, PGM, khong dung ARM).
// Danh sach/kich thuoc/loai file khop bang ROM cua driver kovpluststd78 trong FBA HD (libfba.so);
// FBA HD khai CRC = 0 (chi nap theo ten) nen o day cung de 0 => zip nao co du 5 file + kov_igs027a.bin deu nap duoc.
//
// Khac voi kovInit (kovplus thuong):
//   - KHONG giai ma kieu pgm_decrypt_kov. FBA HD giai ma 68K ROM bang XOR voi bang 256 byte sinh tu cong thuc dong du
//     tuyen tinh (hat 0x77585210, x = x * 0x19660d + 0x3c6ef35f, lay byte x >> 16), bo qua 0x4f0000..0x4f003f, roi vá 13 cho bang NOP.
//     Zip da giai ma + va san thi bo qua buoc nay (tu nhan biet bang cac NOP da nam dung cho).
//   - 0x80000 byte dau cua p0600.119 la BIOS 68K rieng cua ban hack: moi lan reset chep de len BIOS (xem kovpluststd78_Reset).
//   - Bao ve = install_protection_asic27_kov (bang lenh 0x67/0x99/0xe5... y het FBA HD), nhung giu reset callback rieng.
extern void install_protection_asic27a_kovpluststd();

static struct BurnRomInfo kovpluststd78RomDesc[] = {
	{ "p0600.119",		0x0700000, 0xf61986f5, 1 | BRF_PRG | BRF_ESS },	//  0 68K Code (dau 0x80000 = BIOS rieng)

	{ "t0600.rom",		0x1000000, 0xd6d5bcda, 2 | BRF_GRA },			//  1 Tile data

	{ "a0600.rom",		0x4000000, 0xcf6a0a92, 3 | BRF_GRA },			//  2 Sprite Color Data

	{ "b0600.rom",		0x2000000, 0x5a6b32b5, 4 | BRF_GRA },			//  3 Sprite Masks & Color Indexes

	{ "m0600.rom",		0x0c00000, 0xeee1d33c, 5 | BRF_SND },			//  4 Samples

	{ "kov_igs027a.bin",	0x0004000, 0x00000000, 7 | BRF_PRG | BRF_ESS | BRF_NODUMP },	//  5 Internal ARM7 Rom (khong dung)
};

STDROMPICKEXT(kovpluststd78, kovpluststd78, pgm)
STD_ROM_FN(kovpluststd78)

static void kovpluststd78Callback()
{
	UINT8 *rom = PGM68KROM;
	INT32 len = (nPGM68KROMLen > 0x800000) ? 0x800000 : nPGM68KROMLen;
	if (len < 0x6e5480) return;

	// cac cho FBA HD ghi 0x4e71 (NOP) len ROM 68K sau khi giai ma
	static const UINT32 nop16[] = { 0x6e22fc, 0x6d2138, 0x6d32ea, 0x6e537c, 0x6e4780, 0x6e4c0e, 0x6e5446, 0x6e5482, 0x6e4c60,
	                                0x6e543c, 0x6e543e, 0x6e5440, 0x6e5478, 0x6e547a, 0x6e547c };

	// da giai ma + va san (ban zip nay) => khong lam gi them
	INT32 patched = 0;
	for (INT32 i = 0; i < 4; i++) {
		if (*(UINT16 *)(rom + nop16[i]) == 0x4e71) patched++;
	}
	if (patched == 4) return;

	// giai ma: XOR tung byte voi bang 256 byte
	UINT8 tab[256];
	UINT32 x = 0x77585210;
	for (INT32 i = 0; i < 256; i++) {
		x = x * 0x19660d + 0x3c6ef35f;
		tab[i] = (UINT8)(x >> 16);
	}
	for (INT32 i = 0; i < len; i++) {
		if ((i & 0x7fffffc0) == 0x4f0000) continue;
		rom[i] ^= tab[i & 0xff];
	}

	for (UINT32 i = 0; i < sizeof(nop16) / sizeof(nop16[0]); i++) {
		*(UINT16 *)(rom + nop16[i]) = 0x4e71;
	}
}

#include "pgm_kovpluststd78_optab.h"
static UINT16 kovpluststd78XlatTable[0x10000];
// Hack dung RAM 68K 0x820000-0x8fffff (bang nhan vat 0x820050, bang cau truc 0x83ff60...) RIENG, khong lap voi 0x800000-0x81ffff.
// FBNeo mac dinh lap (mirror) RAM 128 KB => game xoa RAM 0x800000 la mat bang (khong chon duoc tuong) va 0x83ff60 de len stack (crash).
static UINT8 kovpluststd78Ram2[0xe0000];
extern INT32 pgmZ80BusAlways;   // pgm_run.cpp (them boi apply_patches.py)

static INT32 kovpluststd78Init()
{
	nPGMSpriteBufferHack = 1;
	pPgmInitCallback     = kovpluststd78Callback;
	pPgmProtCallback     = install_protection_asic27a_kovpluststd;

	INT32 nRet = pgmInit();
	if (nRet) return nRet;

	// (1) Anh ROM la anh bo nho day du (offset file == dia chi 68K): BIOS rieng o 0..0x7ffff, game o 0x100000+.
	//     pgmInit mac dinh dat ROM o 0x100000 => dat lai tu 0. Chua de len cac trang cua bao ve (trang SEK = 0x400 byte):
	//     0x4f0000..0x4f03ff (RAM chia se) va 0x500000..0x5003ff (cong ASIC27).
	{
		UINT32 nEnd = (nPGM68KROMLen > 0x800000 ? 0x800000 : nPGM68KROMLen) - 1;
		SekOpen(0);
		SekMapMemory(PGM68KROM,            0x000000, 0x4effff, MAP_ROM);
		memset(kovpluststd78Ram2, 0, sizeof(kovpluststd78Ram2));
		SekMapMemory(kovpluststd78Ram2,    0x820000, 0x8fffff, MAP_RAM);
		SekMapMemory(PGM68KROM + 0x4f0400, 0x4f0400, 0x4fffff, MAP_ROM);
		if (nEnd >= 0x500400) SekMapMemory(PGM68KROM + 0x500400, 0x500400, nEnd, MAP_ROM);
		SekClose();
	}

	// (2) Bang doi ma lenh 68K (vung 0x100000..0x6fffff) - bang cua kovpluststd78, KHAC bang cua kovytzy3
	memset(kovpluststd78XlatTable, 0, sizeof(kovpluststd78XlatTable));
	for (INT32 i = 0; i < KOVPLUSTSTD78_OPTAB_COUNT; i++) {
		kovpluststd78XlatTable[kovpluststd78OpTab[i][0]] = kovpluststd78OpTab[i][1];
	}
	SekSetOpcodeTranslationTable(kovpluststd78XlatTable, 0x100000, 0x6fffff);
	bprintf(PRINT_NORMAL, _T("[FbaPlayer] kovpluststd78: doi ma lenh 68K da bat (can Musashi: arm64-v8a / x86_64)\n"));

	// (3) Hack ghi code Z80 vao 0xc136ec sau khi nha reset Z80: cho phep ghi/doc RAM Z80 bat ke trang thai bus (nhu FBA HD)
	pgmZ80BusAlways = 1;

	// reset lai de 68K doc vector reset tu anh moi
	SekReset(0);
	return 0;
}

struct BurnDriver BurnDrvkovpluststd78 = {
	"kovpluststd78", NULL, "pgm", NULL, "2026",
	"Sanguo Zhan Ji - Tun Shi Tian Di 78 (Hack)\0", NULL, "hack", "PolyGame Master",
	NULL, NULL, NULL, NULL,
	BDF_GAME_WORKING | BDF_HACK, 4, HARDWARE_IGS_PGM, GBF_SCRFIGHT, 0,
	NULL, kovpluststd78RomInfo, kovpluststd78RomName, NULL, NULL, NULL, NULL, pgmInputInfo, kov115DIPInfo,
	kovpluststd78Init, pgmExit, pgmFrame, pgmDraw, pgmScan, &nPgmPalRecalc, 0x900,
	448, 224, 4, 3
};
