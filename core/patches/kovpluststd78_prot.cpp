

//-------------------------------
// [FbaPlayer] kovpluststd78 - reset callback + bao ve (tuong duong kovpluststd78_ResetCallback / install_protection_asic27a_kovpluststd cua FbnHD).
void kovpluststd78_Reset()
{
	// 0x80000 byte dau cua p0600.119 la BIOS 68K rieng cua ban hack => chep de len BIOS (FbnHD lam o day)
	if (PGM68KBIOS && PGM68KROM && nPGM68KROMLen >= 0x80000) {
		memcpy(PGM68KBIOS, PGM68KROM, 0x80000);
		SekReset(0);	// doc lai vector reset tu BIOS vua chep (PgmDoReset da SekReset tu truoc khi callback chay)
	}

	memset(PGMUSER0, 0, 0x400);

	asic27a_sim_reset();	// xoa trang thai mo phong (slot, khoa...)

	// vung chia se chi con chuoi "IGSPGM" + vung (khong co "CHINA" nhu asic27a_sim_reset)
	UINT8 *p = PGMUSER0;
	p[0] = 'I'; p[1] = 'G'; p[2] = 'S'; p[3] = 'P'; p[4] = 'G'; p[5] = 'M';
	p[8] = 0;
	p[9] = PgmInput[7];
	memset(p + 0xa, 0, 6);
	BurnByteswap(p, 0x10);
}

void install_protection_asic27a_kovpluststd()
{
	install_protection_asic27_kov();		// bang lenh giong het FBA HD (0x67, 0x8e, 0x99, 0xe5, 0xb4, 0xf8...)
	pPgmResetCallback = kovpluststd78_Reset;	// giu reset callback rieng (install_protection_asic27_kov dat asic27a_sim_reset)
}
