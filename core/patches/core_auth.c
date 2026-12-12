// [FbaPlayer] Khoa nhan dang loi: chen truoc retro_load_game trong libretro.cpp (tu dong, boi apply_patches.py).
// Loi (.so) chi chay game khi duoc nap boi frontend FbaPlayer (engine.cpp co cung thuat toan/bi mat).
// Nap vao RetroArch hoac app libretro khac: environ_cb khong biet lenh FBA_ENV_AUTH => tra loi sai => bi tu choi.
//
// FBA_AUTH_FAILOPEN=1 (mac dinh): che do THU NGHIEM, KHONG khoa - du bat tay sai/thieu game van nap binh thuong.
// Sau khi build va thu trong app that thay van chay ngon, doi thanh 0 de khoa that (bat tay sai se bi tu choi).
#define FBA_AUTH_FAILOPEN 1

#ifndef RETRO_ENVIRONMENT_PRIVATE
#define RETRO_ENVIRONMENT_PRIVATE 0x20000
#endif
#define FBA_ENV_AUTH   (RETRO_ENVIRONMENT_PRIVATE | 0x7A)
#define FBA_AUTH_MAGIC 0x46424131u   /* 'FBA1' */

typedef struct { uint32_t magic; uint8_t nonce[16]; uint8_t resp[32]; uint32_t ok; } FbaAuth;

static void fba_auth_resp(const uint8_t *n, uint8_t *out)
{
	static const uint8_t S[32] = { 0x92,0x8a,0xba,0x49,0xf3,0x9b,0xd4,0x16,0xb3,0xef,0x9e,0x3b,0x86,0xe6,0x0a,0x09,0x77,0x3c,0xec,0x67,0x13,0x5e,0x18,0x45,0xc2,0xdb,0xd5,0x1a,0x81,0xbf,0x75,0xf0 };
	uint8_t st[32];
	int i, r;
	for (i = 0; i < 32; i++) st[i] = S[i] ^ n[i & 15];
	for (r = 0; r < 6; r++) {
		uint8_t nx[32];
		for (i = 0; i < 32; i++) {
			uint8_t a = st[i], b = st[(i * 7 + r + 1) & 31];
			uint8_t x = (uint8_t)((a + b + r * 31 + i * 13) & 0xFF);
			x ^= (uint8_t)((a << 3) | (a >> 5));
			nx[i] = x;
		}
		for (i = 0; i < 32; i++) st[i] = nx[i];
	}
	for (i = 0; i < 32; i++) out[i] = st[i];
}

// Tra 1 = cho chay (FAILOPEN=1 luon tra 1; FAILOPEN=0 tra dung ket qua bat tay).
static int fba_core_authed(void)
{
	FbaAuth a;
	uint8_t want[32];
	uintptr_t seed;
	int i, ok = 0;
	a.magic = FBA_AUTH_MAGIC;
	a.ok = 0;
	seed = (uintptr_t)&a ^ 0x9E3779B9u;
	for (i = 0; i < 16; i++) { seed = seed * 1103515245u + 12345u; a.nonce[i] = (uint8_t)(seed >> 16); }
	fba_auth_resp(a.nonce, want);
	if (environ_cb && environ_cb(FBA_ENV_AUTH, &a) && a.ok == 1 && memcmp(a.resp, want, 32) == 0)
		ok = 1;
#if FBA_AUTH_FAILOPEN
	(void)ok;
	return 1;
#else
	return ok;
#endif
}
