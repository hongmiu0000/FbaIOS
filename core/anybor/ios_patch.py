#!/usr/bin/env python3
"""Vá mã AnyBOR-libretro (kho hongmiu0000/AnyBOR-libretro) để dựng được cho iPhone (ios-arm64).

Không sửa kho AnyBOR: script dựng tải về thư mục tạm rồi chạy file này lên bản tải về.
Mỗi chỗ vá là thay chuỗi CHÍNH XÁC; không khớp => dừng ngay (AnyBOR đổi mã thì phải sửa lại file này).

3 chỗ iOS khác macOS:
  1. Dựng: thêm đích "ios-arm64" (-target arm64-apple-ios14.0 + SDK iPhoneOS, -DOBOR_IOS=1,
     thư viện phụ dựng kiểu cross, libvpx generic, bỏ cờ -mmacosx-version-min trong Makefile engine).
  2. Vùng nhớ arena: macOS đặt cố định ở 16 TiB; iPhone mỗi app chỉ có ~9–13 GB địa chỉ
     => app giữ vùng 1536/1024/768/512/384 MB sớm, glue truyền địa chỉ và dung lượng thật cho engine.
     Hệ quả: save state chỉ nạp lại được trong cùng một lần mở app (giống bản macOS: ASLR).
  3. libco: clang luôn bật LIBCO_MPROTECT (đổi mảng dữ liệu thành mã chạy được) — iOS cấm
     => viết hàm chuyển luồng bằng hợp ngữ nằm sẵn trong __TEXT.
"""
import sys
from pathlib import Path

ROOT = Path(sys.argv[1]).resolve()
count = 0


def patch(rel, old, new, times=1):
    global count
    p = ROOT / rel
    s = p.read_text(encoding="utf-8")
    if new in s:
        print("  (đã vá) " + rel)
        return
    n = s.count(old)
    if n != times:
        sys.exit("Không vá được %s: tìm thấy %d chỗ (cần %d):\n%s" % (rel, n, times, old[:200]))
    p.write_text(s.replace(old, new), encoding="utf-8")
    count += 1
    print("  vá " + rel)


# ------------------------------------------------------------------ 1. tools/build.py
B = "tools/build.py"
patch(B, '''    "macos-arm64": {
        "cc": "clang",''', '''    # FBA Online: iPhone / iPad (arm64, iOS 14+). Dựng trên máy Mac (GitHub macos-15), SDK iPhoneOS
    # lấy từ biến IOS_SDK (xcrun --sdk iphoneos --show-sdk-path).
    "ios-arm64": {
        "cc": "clang",
        "cxx": "clang++",
        "strip": "strip",
        "plat": "darwin",
        "ios": True,
        "ext": ".dylib",
        "arch": "arm64",
        "min_version": "14.0",
        # iOS 13.4+ mặc định dùng "chained fixups": con trỏ trong dữ liệu phải thẳng hàng 8 byte, mà struct
        # đóng gói (pragma pack) của OpenBOR cũ có con trỏ lệch (ld: pointer not aligned in '_loadingbarstatus')
        # => dùng kiểu bảng sửa địa chỉ cũ (dyld vẫn hỗ trợ).
        "glue_link": ["-dynamiclib", "-Wl,-no_fixup_chains"],
        "static_pngz": True,
        "dep_builds": ["zlib", "libpng", "libogg", "libvorbis", "libvpx"],
        "configure_host": None,
    },
    "macos-arm64": {
        "cc": "clang",''')

patch(B, '''    if not uses_macho(spec):
        return []
    apple_target = os.environ.get('LIBRETRO_APPLE_PLATFORM')''', '''    if not uses_macho(spec):
        return []
    if spec.get('ios'):
        sdk = os.environ.get('IOS_SDK')
        if not sdk:
            sys.exit('IOS_SDK chưa đặt (xcrun --sdk iphoneos --show-sdk-path)')
        return ['-target', 'arm64-apple-ios' + spec.get('min_version', '14.0'), '-isysroot', sdk]
    apple_target = os.environ.get('LIBRETRO_APPLE_PLATFORM')''')

patch(B, '''        return ["-D_DARWIN_C_SOURCE=1"]''',
      '''        return ["-D_DARWIN_C_SOURCE=1"] + (["-DOBOR_IOS=1"] if spec.get("ios") else [])''')

patch(B, '''        elif uses_macho(spec):
            # libvpx's unversioned''', '''        elif spec.get("ios"):
            # iOS: bản C thuần (không cần SDK riêng của libvpx); video .webm trong game OpenBOR rất ít
            vpx_target = "generic-gnu"
        elif uses_macho(spec):
            # libvpx's unversioned''')

patch(B, '''        "USER_CFLAGS=" + engine_flags,
    ]''', '''        "USER_CFLAGS=" + engine_flags,
    ] + (["DARWIN_CC_FLAGS="] if spec.get("ios") else [])''')

patch(B, '''    release.record_build(args.target, spec, outdir, source_snapshot)''',
      '''    if not spec.get("ios"):
        release.record_build(args.target, spec, outdir, source_snapshot)''')

# ------------------------------------------------------------------ 2. arena động trên iOS
ARENA_OLD = '''#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
/* macOS on Apple silicon'''
ARENA_NEW = '''#if defined(OBOR_IOS)
/* iOS (FBA Online): app chỉ có ~9-13 GB địa chỉ ảo => không có địa chỉ cố định chắc chắn trống.
 * App giữ vùng sớm, glue truyền địa chỉ và dung lượng thực qua obor_boot_info. */
#ifdef __cplusplus
extern "C" {
#endif
extern unsigned long long anybor_ios_arena_va;
extern unsigned long long anybor_ios_arena_size;
#ifdef __cplusplus
}
#endif
#define OBOR_ARENA_BASE_VA anybor_ios_arena_va
#elif defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
/* macOS on Apple silicon'''
BOOT_OLD = '''    void (*startup_progress)(int completed, int total);
} obor_boot_info;'''
BOOT_NEW = '''    void (*startup_progress)(int completed, int total);
#if defined(OBOR_IOS)
    uint64_t arena_base_ios; /* FBA Online iOS: địa chỉ arena glue đã giữ */
    uint64_t arena_size_ios; /* giới hạn thực, không vượt vùng đã giữ */
#endif
} obor_boot_info;'''
for h in ("src/glue/anybor_abi.h", "src/port/libretro/anybor_abi.h"):
    patch(h, ARENA_OLD, ARENA_NEW)
    patch(h, BOOT_OLD, BOOT_NEW)
    patch(h, '#define OBOR_ARENA_MAX_SZ (1536ULL * 1024 * 1024)', '''#define OBOR_ARENA_CAPACITY_SZ (1536ULL * 1024 * 1024)
#if defined(OBOR_IOS)
#define OBOR_ARENA_MAX_SZ anybor_ios_arena_size
#else
#define OBOR_ARENA_MAX_SZ OBOR_ARENA_CAPACITY_SZ
#endif''')

# Mảng tĩnh vẫn dùng trần biên dịch; mọi kiểm tra phạm vi dùng dung lượng runtime.
patch("src/port/libretro/anybor_state_blocks.inc",
      'coded_dirty_pages[(OBOR_ARENA_MAX_SZ / 4096 + 7) / 8]',
      'coded_dirty_pages[(OBOR_ARENA_CAPACITY_SZ / 4096 + 7) / 8]')
patch("src/engines/3741/openbor.c",
      '_Static_assert(OBOR_ARENA_MAX_SZ < INT32_MAX, "animation identity domain");',
      '_Static_assert(OBOR_ARENA_CAPACITY_SZ < INT32_MAX, "animation identity domain");')

# biến trong từng engine (bị macho_rewrite đổi thành ký hiệu cục bộ của engine đó)
patch("src/port/libretro/anybor_alloc.c", '''#define OBOR_ARENA_MAX OBOR_ARENA_MAX_SZ
''', '''#define OBOR_ARENA_MAX OBOR_ARENA_MAX_SZ
#if defined(OBOR_IOS)
unsigned long long anybor_ios_arena_va = 0;
unsigned long long anybor_ios_arena_size = OBOR_ARENA_CAPACITY_SZ;
#endif
''')

patch("src/port/libretro/libretroport.c", '''    obor_arena_authorize(info->arena_reserved);''', '''#if defined(OBOR_IOS)
    if (!info->arena_base_ios || info->arena_size_ios < (384ULL << 20) ||
        info->arena_size_ios > OBOR_ARENA_CAPACITY_SZ ||
        (info->arena_size_ios & ((1ULL << 20) - 1))) return 0;
    anybor_ios_arena_va = info->arena_base_ios;
    anybor_ios_arena_size = info->arena_size_ios;
#endif
    obor_arena_authorize(info->arena_reserved);''')

patch("src/engines/3741/openbor.c",
      '''    _Static_assert((OBOR_ARENA_BASE_VA & UINT32_MAX) == 0, "animation arena base alignment");''',
      '''#if !defined(OBOR_IOS) /* iOS: glue căn arena 4 GiB lúc chạy */
    _Static_assert((OBOR_ARENA_BASE_VA & UINT32_MAX) == 0, "animation arena base alignment");
#endif''')

G = "src/glue/libretro.cpp"
patch(G, '''static bool g_arena_owned;
''', '''static bool g_arena_owned;
#if defined(OBOR_IOS)
extern "C" {
unsigned long long anybor_ios_arena_va = 0;
unsigned long long anybor_ios_arena_size = OBOR_ARENA_CAPACITY_SZ;
}
static int anybor_ios_arena_err = 0;
#endif
''')
patch(G, '''    if (!g_arena_owned) {
        error_reason("The snapshot address is unavailable. Restart the frontend.");''', '''    if (!g_arena_owned) {
#if defined(OBOR_IOS)
        {
            char why[160];
            snprintf(why, sizeof(why), "iOS: cannot reserve OpenBOR address space (384-1536 MB, errno %d). Restart the app.",
                     anybor_ios_arena_err);
            error_reason(why);
        }
#else
        error_reason("The snapshot address is unavailable. Restart the frontend.");
#endif''')
patch(G, '''    boot.arena_reserved = g_arena_owned ? 1 : 0;''', '''    boot.arena_reserved = g_arena_owned ? 1 : 0;
#if defined(OBOR_IOS)
    boot.arena_base_ios = anybor_ios_arena_va;
    boot.arena_size_ios = anybor_ios_arena_size;
#endif''')
patch(G, '''#if defined(__APPLE__)
#include <mach/mach.h>
#include <mach/mach_vm.h>''', '''#if defined(__APPLE__) && !defined(OBOR_IOS)
#include <mach/mach.h>
#include <mach/mach_vm.h>''')
patch(G, '''#if defined(__APPLE__)
static int obor_arena_range_is_free(''', '''#if defined(__APPLE__) && !defined(OBOR_IOS)
static int obor_arena_range_is_free(''')
patch(G, '''#elif defined(__APPLE__)
    {
        static const unsigned long long candidates[] = {''', '''#elif defined(OBOR_IOS)
    {
        /* Nhận nguyên vùng PROT_NONE app đã giữ, không MAP_FIXED lên địa chỉ tuỳ ý.
         * Dùng một lần rồi xoá biến; lần khởi tạo lõi sau tự xin vùng mới. */
        void *p = NULL;
        const char *env = getenv("ANYBOR_IOS_ARENA");
        if (env && *env) {
            char *end = NULL, *tail = NULL;
            unsigned long long a = strtoull(env, &end, 16);
            unsigned long long n = (end && *end == ':') ? strtoull(end + 1, &tail, 10) : 0;
            if (a && tail && !*tail && n >= (384ULL << 20) &&
                n <= OBOR_ARENA_CAPACITY_SZ && !(n & ((1ULL << 20) - 1))) {
                p = (void *)(uintptr_t)a;
                anybor_ios_arena_size = n;
            }
            unsetenv("ANYBOR_IOS_ARENA");
        }
        if (!p) {
            static const unsigned sizes_mb[] = {1536, 1024, 768, 512, 384};
            for (unsigned mb : sizes_mb) {
                size_t bytes = (size_t)mb << 20;
                void *q = mmap(NULL, bytes, PROT_NONE,
                               MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
                if (q != MAP_FAILED) {
                    p = q;
                    anybor_ios_arena_size = bytes;
                    break;
                }
                anybor_ios_arena_err = errno;
            }
        }
        if (p) anybor_ios_arena_err = 0;
        anybor_ios_arena_va = (unsigned long long)(uintptr_t)p;
        g_arena_owned = p != NULL;
        fprintf(stderr, "[OpenBOR] iOS arena %p size %llu MB errno %d\\n", p,
                anybor_ios_arena_size >> 20, anybor_ios_arena_err);
    }
#elif defined(__APPLE__)
    {
        static const unsigned long long candidates[] = {''')

# ------------------------------------------------------------------ 3. libco: hàm chuyển luồng nằm trong __TEXT
L = "src/port/libretro/libco/aarch64.c"
patch(L, '''static void co_init(void) {
  #ifdef LIBCO_MPROTECT''', '''#if defined(OBOR_IOS)
/* iOS không cho đổi trang dữ liệu thành mã chạy (mprotect EXEC) => cùng các lệnh của
 * co_swap_function ở trên nhưng viết thẳng bằng hợp ngữ trong __TEXT,__text. */
__asm__(
  ".text\\n"
  ".p2align 2\\n"
  "_anybor_co_swap_ios:\\n"
  "  mov x16, sp\\n"
  "  stp x16, x30, [x1]\\n"
  "  ldp x16, x30, [x0]\\n"
  "  mov sp, x16\\n"
  "  stp x19, x20, [x1, #16]\\n"
  "  ldp x19, x20, [x0, #16]\\n"
  "  stp x21, x22, [x1, #32]\\n"
  "  ldp x21, x22, [x0, #32]\\n"
  "  stp x23, x24, [x1, #48]\\n"
  "  ldp x23, x24, [x0, #48]\\n"
  "  stp x25, x26, [x1, #64]\\n"
  "  ldp x25, x26, [x0, #64]\\n"
  "  stp x27, x28, [x1, #80]\\n"
  "  ldp x27, x28, [x0, #80]\\n"
  "  str x29, [x1, #96]\\n"
  "  ldr x29, [x0, #96]\\n"
  "  stp d8, d9, [x1, #112]\\n"
  "  ldp d8, d9, [x0, #112]\\n"
  "  stp d10, d11, [x1, #128]\\n"
  "  ldp d10, d11, [x0, #128]\\n"
  "  stp d12, d13, [x1, #144]\\n"
  "  ldp d12, d13, [x0, #144]\\n"
  "  stp d14, d15, [x1, #160]\\n"
  "  ldp d14, d15, [x0, #160]\\n"
  "  br x30\\n");
extern void anybor_co_swap_ios(cothread_t, cothread_t) __asm__("_anybor_co_swap_ios");
#endif

static void co_init(void) {
  #if defined(LIBCO_MPROTECT) && !defined(OBOR_IOS)''')
patch(L, '''    co_swap = (void (*)(cothread_t, cothread_t))co_swap_function;''', '''#if defined(OBOR_IOS)
    co_swap = anybor_co_swap_ios;
#else
    co_swap = (void (*)(cothread_t, cothread_t))co_swap_function;
#endif''')

print("Xong: %d chỗ vá cho iOS" % count)
