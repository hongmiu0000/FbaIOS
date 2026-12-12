#!/usr/bin/env python3
"""Thêm các driver riêng của FbaPlayer vào mã nguồn FBNeo (chạy lại nhiều lần vẫn an toàn).
Cách dùng: python3 apply_patches.py <thư mục mã nguồn FBNeo>"""
import os, sys

src = sys.argv[1]
here = os.path.dirname(os.path.abspath(__file__))

# (tên driver, file driver tương đối trong src/burn/drv, driver đứng ngay trước trong danh sách, mô tả)
DRIVERS = [
    ("kov3sp", "pgm2/d_pgm2.cpp", "kov3", "Knights of Valour 3 Special (hack of V104, China)"),
    ("kovytzy3", "pgm/d_pgm.cpp", "kovytzywscw", "Knights of Valour Super Heroes / Yi Tong Zhong Yuan 3 (hack)"),
    ("kovpluststd78", "pgm/d_pgm.cpp", "kovytzy3", "Sanguo Zhan Ji - Tun Shi Tian Di 78 (Hack)"),
    ("kovshpdde", "pgm/d_pgm.cpp", "kovpluststd78", "Knights of Valour Super Heroes Plus / DDE (hack)"),
    ("kovplusdora", "pgm/d_pgm.cpp", "kovshpdde", "Knights of Valour Plus - Doraemon (Mod)"),
    ("kovytzyxcs32", "pgm/d_pgm.cpp", "kovplusdora", "Knights of Valour Super Heroes / Yi Tong Zhong Yuan - New Legend (hack)"),
    ("kovytzyxcs34", "pgm/d_pgm.cpp", "kovytzyxcs32", "Knights of Valour Super Heroes / Yi Tong Zhong Yuan - New Legend (34)"),
]

def insert_after(lines, marker_pred, new_line):
    for i, l in enumerate(lines):
        if marker_pred(l):
            lines.insert(i + 1, new_line)
            return True
    return False

dl_path = os.path.join(src, "src", "dep", "generated", "driverlist.h")
dl = open(dl_path, encoding="utf-8", errors="surrogateescape").read().split("\n")

for name, rel, after, desc in DRIVERS:
    drv_file = os.path.join(src, "src", "burn", "drv", rel)
    code = open(os.path.join(here, "patches", name + ".cpp"), encoding="utf-8").read()
    text = open(drv_file, encoding="utf-8", errors="surrogateescape").read()
    if ("BurnDrv" + name + " =") not in text:
        with open(drv_file, "a", encoding="utf-8", errors="surrogateescape") as f:
            f.write("\n" + code)
        print("+ driver", name, "->", rel)
    if not any(l.strip() == "DRV\t\tBurnDrv%s;" % name or l.split() == ["DRV", "BurnDrv%s;" % name] for l in dl):
        ok1 = insert_after(dl, lambda l: l.split() == ["DRV", "BurnDrv%s;" % after], "DRV\t\tBurnDrv%s;" % name)
        ok2 = insert_after(dl, lambda l: l.strip().startswith("&BurnDrv%s," % after), "\t&BurnDrv%s,\t\t\t\t// %s" % (name, desc))
        ok3 = insert_after(dl, lambda l: l.strip().startswith('{ "%s", ' % after), '\t{ "%s", "%s"},' % (name, rel))
        if not (ok1 and ok2):
            sys.exit("Không tìm thấy driver %s trong driverlist.h" % after)
        print("+ driverlist", name, "(bảng tên file: %s)" % ("có" if ok3 else "không có"))

open(dl_path, "w", encoding="utf-8", errors="surrogateescape").write("\n".join(dl))

# ---- sửa code lõi (không phải driver mới) ----
# PGM: bản hack có dữ liệu sprite lớn hơn 32 MB (vd kovphsqj2026: arom 112 MB, brom 64 MB). Máy thật / FBNeo chỉ
# trỏ tới 32 MB đầu của mask => nhân vật nằm ở nửa sau bị lỗi hình. Cách FbnHD làm: bit 15 của word 4 trong bảng
# sprite = +0x1000000 (chỉ khi ROM màu sprite > 0x4FFFFFF byte, game thường không bị ảnh hưởng).
SPR_ANCHOR = "boff += 0x800000; // Real hardware does not have this! Useful for some rom hacks."
SPR_CODE = ("\t\t{\t// FBAONLINE_SPR32M: sprite > 32 MB (kovphsqj2026, kov2pshjzv...), giong FbnHD\n"
            "\t\t\textern INT32 nPGMSPRColROMLen, nPGMSPRMaskROMLen;\n"
            "\t\t\tif ((BURN_ENDIAN_SWAP_INT16(source[4]) & 0x8000) && (nPGMSPRMaskROMLen > 0x1000000 || nPGMSPRColROMLen > 0x4ffffff)) boff += 0x1000000;\n"
            "\t\t}")
draw = os.path.join(src, "src", "burn", "drv", "pgm", "pgm_draw.cpp")
t = open(draw, encoding="utf-8", errors="surrogateescape").read()
if "FBAONLINE_SPR32M" not in t:
    ls = t.split("\n")
    for i, l in enumerate(ls):
        if SPR_ANCHOR in l:
            j = i + 1
            while j < len(ls) and ls[j].strip() != "}": j += 1
            ls.insert(j + 1, SPR_CODE)
            open(draw, "w", encoding="utf-8", errors="surrogateescape").write("\n".join(ls))
            print("+ pgm_draw.cpp: sprite > 32 MB")
            break
    else:
        sys.exit("Không tìm thấy chỗ sửa trong pgm_draw.cpp (FBNeo đổi code?)")

# ---- kovytzy3: 3 phan rieng cua FbnHD (bang doi ma lenh 68K, bao ve kovytzy5, ban va ARM luc khoi dong) ----
def edit(path, fn):
    """Doc file (giu kieu xuong dong CRLF/LF cua file goc), sua bang fn(text) -> text moi, ghi lai."""
    raw = open(path, encoding="utf-8", errors="surrogateescape", newline="").read()
    crlf = "\r\n" in raw
    new = fn(raw.replace("\r\n", "\n"))
    if new is None:
        return False
    if crlf:
        new = new.replace("\n", "\r\n")
    open(path, "w", encoding="utf-8", errors="surrogateescape", newline="").write(new)
    return True

def must_replace(text, old, new, what):
    if old not in text:
        sys.exit("Khong tim thay cho sua (%s) - FBNeo doi code?" % what)
    return text.replace(old, new, 1)

def rd(path):
    return open(path, encoding="utf-8", errors="surrogateescape").read()

pgmdir = os.path.join(src, "src", "burn", "drv", "pgm")
cpudir = os.path.join(src, "src", "cpu")

# 1) bang doi ma lenh (header duoc d_pgm.cpp include)
tab_dst = os.path.join(pgmdir, "pgm_kovytzy3_optab.h")
tab_src = os.path.join(here, "patches", "pgm_kovytzy3_optab.h")
if not os.path.exists(tab_dst) or rd(tab_dst) != rd(tab_src):
    open(tab_dst, "w", encoding="utf-8", newline="").write(rd(tab_src))
    print("+ pgm_kovytzy3_optab.h")

# 1b) bang doi ma lenh rieng cua kovpluststd78 (khac bang kovytzy3)
tab2_dst = os.path.join(pgmdir, "pgm_kovpluststd78_optab.h")
tab2_src = os.path.join(here, "patches", "pgm_kovpluststd78_optab.h")
if not os.path.exists(tab2_dst) or rd(tab2_dst) != rd(tab2_src):
    open(tab2_dst, "w", encoding="utf-8", newline="").write(rd(tab2_src))
    print("+ pgm_kovpluststd78_optab.h")

# 1c) bang doi ma lenh rieng cua kovshpdde (khac bang kovytzy3 / kovpluststd78)
tab3_dst = os.path.join(pgmdir, "pgm_kovshpdde_optab.h")
tab3_src = os.path.join(here, "patches", "pgm_kovshpdde_optab.h")
if not os.path.exists(tab3_dst) or rd(tab3_dst) != rd(tab3_src):
    open(tab3_dst, "w", encoding="utf-8", newline="").write(rd(tab3_src))
    print("+ pgm_kovshpdde_optab.h")

# 2) ham bao ve: can cac ham static trong pgm_asic27a_type1.cpp nen phai them vao CUOI file nay
def add_prot(t):
    if "install_protection_asic27a_kovytzy3" in t:
        return None
    return t.rstrip("\n") + "\n" + rd(os.path.join(here, "patches", "kovytzy3_prot.cpp"))
if edit(os.path.join(pgmdir, "pgm_asic27a_type1.cpp"), add_prot):
    print("+ pgm_asic27a_type1.cpp: install_protection_asic27a_kovytzy3")

# 2b) kovpluststd78: reset callback (chep BIOS rieng) + bao ve (can asic27a_sim_reset la ham static => them vao cuoi cung file)
def add_prot2(t):
    if "install_protection_asic27a_kovpluststd" in t:
        return None
    return t.rstrip("\n") + "\n" + rd(os.path.join(here, "patches", "kovpluststd78_prot.cpp"))
if edit(os.path.join(pgmdir, "pgm_asic27a_type1.cpp"), add_prot2):
    print("+ pgm_asic27a_type1.cpp: install_protection_asic27a_kovpluststd")

# 3) Musashi: CPU doi tu lenh vua lay (REG_IR) qua ham callback truoc khi chay
def fix_m68k_h(t):
    if "m68k_set_opcode_translate_callback" in t:
        return None
    return must_replace(t,
        "void m68k_set_instr_hook_callback(void  (*callback)(unsigned int pc));",
        "void m68k_set_instr_hook_callback(void  (*callback)(unsigned int pc));\n\n"
        "/* [FbaPlayer] Opcode translation (giong FbnHD): callback(pc, ir) tra ve ma lenh se chay thay cho ir.\n"
        " * NULL = tat. Chi doi tu lenh dau (opcode word), khong doi cac tu mo rong. */\n"
        "void m68k_set_opcode_translate_callback(unsigned int (*callback)(unsigned int pc, unsigned int ir));",
        "m68k.h")
if edit(os.path.join(cpudir, "m68k", "m68k.h"), fix_m68k_h):
    print("+ m68k.h")

def fix_m68kcpu_c(t):
    if "m68ki_opcode_translate_cb" in t:
        return None
    t = must_replace(t,
        "void m68k_set_instr_hook_callback(void  (*callback)(unsigned int pc))\n{\n\tCALLBACK_INSTR_HOOK = callback ? callback : default_instr_hook_callback;\n}\n",
        "void m68k_set_instr_hook_callback(void  (*callback)(unsigned int pc))\n{\n\tCALLBACK_INSTR_HOOK = callback ? callback : default_instr_hook_callback;\n}\n\n"
        "/* [FbaPlayer] opcode translation (kovytzy3) */\n"
        "static unsigned int (*m68ki_opcode_translate_cb)(unsigned int pc, unsigned int ir) = 0;\n\n"
        "void m68k_set_opcode_translate_callback(unsigned int (*callback)(unsigned int pc, unsigned int ir))\n{\n\tm68ki_opcode_translate_cb = callback;\n}\n",
        "m68kcpu.c: setter")
    t = must_replace(t,
        "\tm68k_set_instr_hook_callback(NULL);\n\n\tm68k_set_insn_cb(NULL); // dink",
        "\tm68k_set_instr_hook_callback(NULL);\n\tm68k_set_opcode_translate_callback(NULL);\n\n\tm68k_set_insn_cb(NULL); // dink",
        "m68kcpu.c: m68k_init")
    # chi chen vao vong chinh cua m68k_execute (khong dung toi m68k_executeMD)
    i = t.index("int m68k_execute(int num_cycles)")
    anchor = "\t\t\tREG_IR = m68ki_read_imm_16();\n"
    j = t.index(anchor, i)
    if j > t.index("int m68k_executeMD(int num_cycles)"):
        sys.exit("Khong tim thay vong chay lenh trong m68k_execute")
    return t[:j] + anchor + "\t\t\tif (m68ki_opcode_translate_cb) REG_IR = m68ki_opcode_translate_cb(REG_PPC, REG_IR);\n" + t[j + len(anchor):]
if edit(os.path.join(cpudir, "m68k", "m68kcpu.c"), fix_m68kcpu_c):
    print("+ m68kcpu.c: opcode translation")

# 4) giao dien Sek: SekSetOpcodeTranslationTable(bang, bat dau, ket thuc)
def fix_intf_h(t):
    if "SekSetOpcodeTranslationTable" in t:
        return None
    return must_replace(t,
        "INT32 SekSetIrqCallback(pSekIrqCallback pCallback);",
        "INT32 SekSetIrqCallback(pSekIrqCallback pCallback);\n"
        "// [FbaPlayer] kovytzy3: table[ma lenh doc tu ROM] != 0 thi CPU chay table[..] thay vao; chi khi PC trong [nStart, nEnd]. NULL = tat.\n"
        "void SekSetOpcodeTranslationTable(const UINT16 *table, INT32 nStart, INT32 nEnd);",
        "m68000_intf.h")
if edit(os.path.join(cpudir, "m68000_intf.h"), fix_intf_h):
    print("+ m68000_intf.h")

INTF_CODE = r"""

// ---------------------------------------------------------------------------
// [FbaPlayer] Opcode translation (tuong duong SekSetOpcodeTranslationTable cua FbnHD)
#ifdef EMU_M68K
static const UINT16 *pSekOpTable = NULL;
static UINT32 nSekOpStart = 0, nSekOpEnd = 0;

static unsigned int SekOpcodeTranslate(unsigned int pc, unsigned int ir)
{
	if (pc < nSekOpStart || pc > nSekOpEnd) return ir;
	UINT16 t = pSekOpTable[ir & 0xffff];
	return t ? t : ir;
}
#endif

void SekSetOpcodeTranslationTable(const UINT16 *table, INT32 nStart, INT32 nEnd)
{
#ifdef EMU_M68K
	pSekOpTable = table;
	nSekOpStart = (UINT32)nStart;
	nSekOpEnd   = (UINT32)nEnd;
	m68k_set_opcode_translate_callback(table ? SekOpcodeTranslate : NULL);
#else
	(void)table; (void)nStart; (void)nEnd;	// A68K: khong ho tro
#endif
}
"""
def add_intf_cpp(t):
    if "SekSetOpcodeTranslationTable" in t:
        return None
    return t.rstrip("\n") + "\n" + INTF_CODE
if edit(os.path.join(cpudir, "m68000_intf.cpp"), add_intf_cpp):
    print("+ m68000_intf.cpp")


# 5) armeabi-v7a build voi Cyclone (USE_CYCLONE): m68000_intf.cpp bi loai khoi build, c68000_intf.cpp thay the.
#    Cyclone la assembly, khong co cho chen hook doi ma lenh => ham rong de link duoc (kovytzy3 khong chay tren ban 32-bit nay,
#    cac game khac khong bi anh huong).
CYC_CODE = r"""

// ---------------------------------------------------------------------------
// [FbaPlayer] Cyclone (armeabi-v7a) khong ho tro doi ma lenh 68K: ham rong de link duoc.
// Game dung bang nay (kovytzy3) se khong chay dung tren ban 32-bit nay; dung ban arm64-v8a / x86_64.
void SekSetOpcodeTranslationTable(const UINT16 *table, INT32 nStart, INT32 nEnd)
{
	(void)nStart; (void)nEnd;
	if (table) bprintf(PRINT_ERROR, _T("SekSetOpcodeTranslationTable: ban Cyclone (armeabi-v7a) khong ho tro doi ma lenh 68K\n"));
}
"""
def add_cyc_cpp(t):
    if "SekSetOpcodeTranslationTable" in t:
        return None
    return t.rstrip("\n") + "\n" + CYC_CODE
cyc = os.path.join(cpudir, "c68000_intf.cpp")
if os.path.exists(cyc) and edit(cyc, add_cyc_cpp):
    print("+ c68000_intf.cpp (Cyclone: ham rong)")

# 6) kovpluststd78: hack va them code Z80 (0xc136ec) SAU KHI nha reset Z80 (bus Z80 da "ngat ket noi" boi 0xc0000a=0x0a0a).
#    FBNeo goc bo qua ghi/doc RAM Z80 luc do => Z80 nhay vao vung HALT => khong co tieng. FBA HD cho ghi.
#    Co pgmZ80BusAlways chi bat boi driver kovpluststd78 (pgmExit tu tat) => cac game khac khong doi.
def fix_pgm_run(t):
    if "pgmZ80BusAlways" in t:
        return None
    t = must_replace(t, "INT32 OldCodeMode = 0;",
        "INT32 OldCodeMode = 0;\nINT32 pgmZ80BusAlways = 0;	// [FbaPlayer] kovpluststd78", "pgm_run.cpp: OldCodeMode")
    t = must_replace(t, "	if (!OldCodeMode)\n		if (pgm_z80_connect_bus == 0) return 0;",
        "	if (!OldCodeMode && !pgmZ80BusAlways)\n		if (pgm_z80_connect_bus == 0) return 0;", "pgm_run.cpp: z80 read")
    t = must_replace(t, "	if (!OldCodeMode)\n		if (pgm_z80_connect_bus == 0) return;",
        "	if (!OldCodeMode && !pgmZ80BusAlways)\n		if (pgm_z80_connect_bus == 0) return;", "pgm_run.cpp: z80 write")
    t = must_replace(t, "INT32 pgmExit()\n{", "INT32 pgmExit()\n{\n	pgmZ80BusAlways = 0;", "pgm_run.cpp: pgmExit")
    t = must_replace(t,
        "			if ((PGMSPRMaskROMLoad - PGMSPRMaskROM) == 0x1000000 && ri.nLen == 0x200000) { // pgm3in1",
        "			bool is_pgm3in1 = (strncmp(BurnDrvGetTextA(DRV_NAME), \"pgm3in1\", 7) == 0);\n"
        "			if (is_pgm3in1 && (PGMSPRMaskROMLoad - PGMSPRMaskROM) == 0x1000000 && ri.nLen == 0x200000) { // pgm3in1",
        "pgm_run.cpp: pgm3in1 pre-load")
    t = must_replace(t,
        "			if ((PGMSPRMaskROMLoad - PGMSPRMaskROM) == 0x1000000 && ri.nLen == 0x200000) { // pgm3in1",
        "			if (is_pgm3in1 && (PGMSPRMaskROMLoad - PGMSPRMaskROM) == 0x1000000 && ri.nLen == 0x200000) { // pgm3in1",
        "pgm_run.cpp: pgm3in1 post-load")
    return t
if edit(os.path.join(pgmdir, "pgm_run.cpp"), fix_pgm_run):
    print("+ pgm_run.cpp: pgmZ80BusAlways")

# 7) kovshpdde: am thanh mat dan trong 1 canh dai. Nhac/hieu ung bat voice ICS bang muc mau "rong" (record 0x76, start==end);
#    FBA HD khi key-on (reg 0x10 = 0) voice nhu vay se bao ngay "xong" (irq_pending + done) de Z80 giai phong slot.
#    Ban FBNeo goc khong bao => slot ket vinh vien, het slot thi khong con tieng (chi reset Z80 luc chuyen canh moi lai).
#    Co bIcsEmptyIrq chi bat boi driver kovshpdde (ics2115_exit tu tat) => cac game khac khong doi.
def fix_ics(t):
    if "bIcsEmptyIrq" in t:
        return None
    t = must_replace(t, "static void (*m_irq_cb)(INT32) = NULL;// cpu irq callback",
        "static void (*m_irq_cb)(INT32) = NULL;// cpu irq callback\nINT32 bIcsEmptyIrq = 0;	// [FbaPlayer] kovshpdde", "ics2115.cpp: m_irq_cb")
    t = must_replace(t, "					voice.prev_addr = ~0;\n",
        "					voice.prev_addr = ~0;\n\n"
        "					if (bIcsEmptyIrq && voice.osc.saddr == 0x76 && voice.osc.start == voice.osc.end)\n"
        "					{\n"
        "						voice.osc_conf.bitflags.irq_pending = true;\n"
        "						voice.vol_ctrl.bitflags.done = true;\n"
        "						ics2115_recalc_irq();\n"
        "					}\n", "ics2115.cpp: key-on")
    t = must_replace(t, "void ics2115_exit()\n{", "void ics2115_exit()\n{\n	bIcsEmptyIrq = 0;", "ics2115.cpp: exit")
    return t
if edit(os.path.join(src, "src", "burn", "snd", "ics2115.cpp"), fix_ics):
    print("+ ics2115.cpp: bIcsEmptyIrq")

# 7b) cap nhat driver kovshpdde da duoc them tu lan chay truoc (khong co dong bIcsEmptyIrq)
def fix_kovshpdde_drv(t):
    if "kovshpddeInit" not in t or "bIcsEmptyIrq" in t:
        return None
    t = must_replace(t, "static UINT16 kovshpddeXlatTable[0x10000];",
        "extern INT32 bIcsEmptyIrq;	// ics2115.cpp (them boi apply_patches.py)\nstatic UINT16 kovshpddeXlatTable[0x10000];", "d_pgm.cpp: kovshpdde extern")
    t = must_replace(t, "	Arm7SetIdleLoopAddress(0x00000260);\n\n	memset(kovshpddeRam2",
        "	Arm7SetIdleLoopAddress(0x00000260);\n\n	// FBA HD: key-on voice ICS voi muc mau rong (0x76) => bao xong ngay, tranh ket slot Z80 (mat tieng dan)\n	bIcsEmptyIrq = 1;\n\n	memset(kovshpddeRam2", "d_pgm.cpp: kovshpdde init")
    return t
if edit(os.path.join(pgmdir, "d_pgm.cpp"), fix_kovshpdde_drv):
    print("+ d_pgm.cpp: kovshpdde bIcsEmptyIrq")

# 8) [FbaPlayer] Khoa nhan dang loi: chi frontend cua FbaPlayer (engine.cpp) moi bat tay dung voi lõi.
#    Loi bi copy sang app/frontend khac se bi retro_load_game tu choi (sau khi tat FBA_AUTH_FAILOPEN).
#    An toan: neu khong tim thay cho sua thi DUNG build (sys.exit) thay vi am tham tao loi hong.
APPLY_CORE_AUTH = True
if APPLY_CORE_AUTH:
    def add_core_auth(t):
        if "fba_core_authed" in t:
            return None
        sig = "bool retro_load_game(const struct retro_game_info *info)"
        i = t.find(sig)
        if i < 0:
            sys.exit("Khong tim thay 'retro_load_game' trong libretro.cpp (FBNeo doi code? bao lai de sua)")
        helper = "#include <stdint.h>\n#include <string.h>\n\n" + rd(os.path.join(here, "patches", "core_auth.c")) + "\n"
        t2 = t[:i] + helper + t[i:]
        sig_i = t2.find(sig)
        brace_i = t2.find("{", sig_i)
        if brace_i < 0:
            sys.exit("Khong tim thay dau '{' cua retro_load_game (bao lai de sua)")
        return t2[:brace_i + 1] + "\n\tif (!fba_core_authed()) return false; // [FbaPlayer] khoa nhan dang loi\n" + t2[brace_i + 1:]

    libretro_cpp = os.path.join(src, "src", "burner", "libretro", "libretro.cpp")
    if not os.path.exists(libretro_cpp):
        sys.exit("Khong thay src/burner/libretro/libretro.cpp (duong dan FBNeo doi? bao lai de sua)")
    if edit(libretro_cpp, add_core_auth):
        print("+ libretro.cpp: khoa nhan dang loi (core_auth, dang FAILOPEN=1 - che do thu nghiem, chua khoa that)")

print("Xong.")
