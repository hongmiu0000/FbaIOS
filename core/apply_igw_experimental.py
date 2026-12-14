#!/usr/bin/env python3
"""Opt-in IGW experimental driver patch, after normal apply_patches.py.
Does not reset sources, change FBNEO_REF, or replace existing drivers.
python -I core/apply_igw_experimental.py <FBNeo source>
"""
import pathlib
import re
import shutil
import sys

src = pathlib.Path(sys.argv[1])
here = pathlib.Path(__file__).resolve().parent

def patch(path, transform):
    old = path.read_bytes()
    text = old.decode('utf-8', errors='surrogateescape')
    new = transform(text).encode('utf-8', errors='surrogateescape')
    if new == old:
        return
    backup = path.with_name(path.name + '.before-igw')
    if not backup.exists():
        backup.write_bytes(old)
    path.write_bytes(new)
    print('patched', path)

def cpu(text):
    if '#include "igw_m68k_dispatch.h"' in text:
        return text
    marker = 'void m68k_set_opcode_translate_callback('
    if marker not in text:
        raise ValueError('Normal opcode-translation patch must be installed first')
    # Place helper after the callback setter, before execution loop.
    start = text.index(marker)
    end = text.index('\n}', start) + 2
    text = text[:end] + '\n\n#include "igw_m68k_dispatch.h"\n' + text[end:]
    needle = ('\t\t\tif (m68ki_opcode_translate_cb) REG_IR = m68ki_opcode_translate_cb(REG_PPC, REG_IR);\n'
              '\t\t\tm68ki_instruction_jump_table[REG_IR]();\n'
              '\t\t\tUSE_CYCLES(CYC_INSTRUCTION[REG_IR]);')
    replacement = ('\t\t\tif (!m68ki_igw_execute()) {\n'
                   '\t\t\t\tif (m68ki_opcode_translate_cb) REG_IR = m68ki_opcode_translate_cb(REG_PPC, REG_IR);\n'
                   '\t\t\t\tm68ki_instruction_jump_table[REG_IR]();\n'
                   '\t\t\t\tUSE_CYCLES(CYC_INSTRUCTION[REG_IR]);\n'
                   '\t\t\t}')
    if text.count(needle) != 1:
        raise ValueError('Unexpected Musashi execution loop; no guessed patch applied')
    return text.replace(needle, replacement, 1)

cpu_path = src / 'src/cpu/m68k/m68kcpu.c'
# Handle CRLF without touching other formatting.
def normalize(transform):
    def run(text):
        crlf = '\r\n' in text
        result = transform(text.replace('\r\n', '\n'))
        return result.replace('\n', '\r\n') if crlf else result
    return run

patch(cpu_path, normalize(cpu))
shutil.copyfile(here / 'patches/igw_m68k_dispatch.h', cpu_path.parent / 'igw_m68k_dispatch.h')
def strip_arm32(template):
    # Template before the optional 32 KiB ARM ROM (2026-12-08): no ROM entry, plain ARM callback.
    out = re.sub(r'\n\t// Optional full 32 KiB ARM ROM.*?BRF_OPT \},', '', template, count=1, flags=re.S)
    out = re.sub(r'\t// 32 KiB ARM present.*?\tpPgmInitCallback = fullArm \? NULL : (\w+);', r'\tpPgmInitCallback = \1;', out, count=1, flags=re.S)
    return out

driver_path = src / 'src/burn/drv/pgm/d_pgm.cpp'
def driver(text):
    template = (here / 'patches/kovfbao26.cpp').read_text(encoding='utf-8')
    # The isolated test core must pass libretro's working-driver gate to try Init.
    test_driver = template.replace('BDF_GAME_NOT_WORKING | BDF_HACK', 'BDF_GAME_WORKING | BDF_HACK', 1)
    if test_driver in text:
        return text
    # Older installs had no hidden-character unlock block or had the 45-char block (added 2026-12-08).
    base = strip_arm32(template)
    unlock_start = base.index('\t// Unlock all hidden characters (2026-12-08)')
    unlock_end = base.index('\tmemset(kovfbao26ExtraRam', unlock_start)
    no_unlock = base[:unlock_start] + base[unlock_end:]
    no_unlock_test = no_unlock.replace('BDF_GAME_NOT_WORKING | BDF_HACK', 'BDF_GAME_WORKING | BDF_HACK', 1)
    before_audio = no_unlock.replace('\t// Release empty 0x76 samples instead of exhausting Z80 sound slots, as in ROM2.\n\tbIcsEmptyIrq = 1;\n', '', 1)
    previous = before_audio.replace('\t// Libretro requires the WORKING bit to attempt initialization; this is not a gameplay claim.\n', '').replace('BDF_GAME_WORKING | BDF_HACK', 'BDF_GAME_NOT_WORKING | BDF_HACK', 1)
    pre_arm32 = strip_arm32(template).replace('BDF_GAME_NOT_WORKING | BDF_HACK', 'BDF_GAME_WORKING | BDF_HACK', 1)
    old_45_unlock = (
        '\t// Unlock all hidden characters (2026-12-08). The roster builders (0x552eb2,\n'
        '\t// 0x6b81e0) copy the default pointer table at 0x4d1000 (4 groups x 51 slots)\n'
        '\t// to RAM 0x81e300 at boot and again before each stage; hidden characters are\n'
        '\t// only added later from progression flags / input codes (0x552eca, 0x6b80c0,\n'
        '\t// 0x6b8204). Poking the RAM table alone crashes on stage start because the\n'
        '\t// table is rebuilt, so put every hidden entry into the default table itself.\n'
        '\t// Group A/B 36 -> 41, group D 5 -> 40. Harness-verified: all 45 selectable\n'
        '\t// and playable. Slot must still be empty, otherwise nothing is changed.\n'
        '\t{\n'
        '\t\tstatic const UINT32 hidden[][2] = {\n'
        '\t\t\t{ 0x4d10b8, 0x5648d0 }, { 0x4d10bc, 0x563440 }, { 0x4d10c0, 0x562a80 },\n'
        '\t\t\t{ 0x4d10c4, 0x760640 }, { 0x4d10c8, 0x75c100 }, { 0x4d1184, 0x565620 },\n'
        '\t\t\t{ 0x4d1188, 0x566330 }, { 0x4d118c, 0x566e60 }, { 0x4d1190, 0x567810 },\n'
        '\t\t\t{ 0x4d1194, 0x568260 }, { 0x4d1264, 0x60e350 }, { 0x4d1270, 0x681010 },\n'
        '\t\t\t{ 0x4d1274, 0x71ac20 }, { 0x4d1278, 0x6feef0 }, { 0x4d127c, 0x709120 },\n'
        '\t\t\t{ 0x4d1280, 0x684c00 }, { 0x4d1284, 0x70a580 }, { 0x4d1288, 0x6fcf00 },\n'
        '\t\t\t{ 0x4d1290, 0x6f2230 }, { 0x4d1294, 0x6f49f0 }, { 0x4d1298, 0x715780 },\n'
        '\t\t\t{ 0x4d129c, 0x701ed0 }, { 0x4d12a0, 0x6cde20 }, { 0x4d12a4, 0x6e1a40 },\n'
        '\t\t\t{ 0x4d12a8, 0x685ff0 }, { 0x4d12ac, 0x6f5820 }, { 0x4d12b4, 0x686e80 },\n'
        '\t\t\t{ 0x4d12b8, 0x700980 }, { 0x4d12bc, 0x682470 }, { 0x4d12c0, 0x6eb300 },\n'
        '\t\t\t{ 0x4d12c4, 0x7111f0 }, { 0x4d12c8, 0x683040 }, { 0x4d12d0, 0x60b200 },\n'
        '\t\t\t{ 0x4d12d4, 0x6f3de0 }, { 0x4d12dc, 0x71bd30 }, { 0x4d12e0, 0x70fd20 },\n'
        '\t\t\t{ 0x4d12f4, 0x60a4e0 }, { 0x4d12fc, 0x60cf90 }, { 0x4d1300, 0x608bc0 },\n'
        '\t\t\t{ 0x4d130c, 0x733480 }, { 0x4d1310, 0x758a40 }, { 0x4d1314, 0x73e3b0 },\n'
        '\t\t\t{ 0x4d1318, 0x7459d0 }, { 0x4d1324, 0x7573e0 }, { 0x4d132c, 0x75ac10 },\n'
        '\t\t};\n'
        '\t\tconst INT32 n = sizeof(hidden) / sizeof(hidden[0]);\n'
        '\t\tbool clean = true;\n'
        '\t\tfor (INT32 i = 0; i < n && clean; i++)\n'
        '\t\t\tfor (INT32 j = 0; j < 4; j++)\n'
        '\t\t\t\tif (PGM68KROM[(hidden[i][0] - 0x100000 + j) ^ 1]) clean = false;\n'
        '\t\tif (clean) {\n'
        '\t\t\tfor (INT32 i = 0; i < n; i++)\n'
        '\t\t\t\tfor (INT32 j = 0; j < 4; j++)\n'
        '\t\t\t\t\tPGM68KROM[(hidden[i][0] - 0x100000 + j) ^ 1] = (hidden[i][1] >> (24 - j * 8)) & 0xff;\n'
        '\t\t}\n'
        '\t}\n'
    )
    old_45_driver = template[:template.index('\t// Unlock all hidden characters')] + old_45_unlock + template[template.index('\tmemset(kovfbao26ExtraRam'):]
    # 2026-12-10 version (180 chars, incl. 9 structs that black-screen in stage 1; removed 2026-12-14).
    old_180_driver = (here / 'patches/kovfbao26_prev_180.txt').read_text(encoding='utf-8')
    for old_driver in (old_180_driver, old_45_driver, pre_arm32, no_unlock_test, before_audio, previous):
        if old_driver in text:
            return text.replace(old_driver, test_driver, 1)
    if 'BurnDrvkovfbao26 =' in text:
        raise ValueError('Existing IGW driver does not match the template')
    if 'BurnDrvkovshpdde =' not in text:
        raise ValueError('Normal FbaPlayer patches must be installed first')
    return text + '\n' + test_driver
patch(driver_path, normalize(driver))

asic_path = src / 'src/burn/drv/pgm/pgm_asic27a_type1.cpp'
def igw_asic(text):
    template = (here / 'patches/igw_asic27a.cpp').read_text(encoding='utf-8')
    if template in text:
        return text
    if 'install_protection_asic27a_igwb2' in text:
        raise ValueError('Existing IGW protection does not match the template')
    return text + '\n' + template
patch(asic_path, normalize(igw_asic))

def second_driver(text):
    template = (here / 'patches/kovfbaob2.cpp').read_text(encoding='utf-8')
    if template in text:
        return text
    base = strip_arm32(template)
    # Exact legacy templates only: before shared-window, ARM, audio and decoder fixes.
    before_window = base.replace('extern void install_protection_asic27a_igwb2();\n', '', 1).replace('pPgmProtCallback = install_protection_asic27a_igwb2;', 'pPgmProtCallback = install_protection_asic27a_kovytzy3;', 1)
    before_arm = before_window.replace("\t// Matches all 16 KiB of selector 525's live ARM execution pages; 68K decoding is offline.\n\tpPgmInitCallback = kovshp_asic_patch;", "\t// Matches IGW's ARM patch callback; program byte-decode was done offline.\n\tpPgmInitCallback = kovytzy3Callback;", 1)
    before_audio = before_arm.replace('\t// Empty 0x76 samples must release their Z80 sound slots instead of exhausting all voices.\n\tbIcsEmptyIrq = 1;\n', '', 1)
    for previous in (base, before_window, before_arm, before_audio, before_audio.replace('0x054975b7', '0xf8933c85', 1)):
        if previous in text:
            return text.replace(previous, template, 1)
    if 'BurnDrvkovfbaob2 =' in text:
        raise ValueError('Existing second IGW driver does not match the template')
    return text + '\n' + template
patch(driver_path, normalize(second_driver))

def second_driverlist(text):
    if 'DRV\t\tBurnDrvkovfbaob2;' in text:
        return text
    markers = [
        ('DRV\t\tBurnDrvkovfbao26;', 'DRV\t\tBurnDrvkovfbaob2;'),
        ('\t&BurnDrvkovfbao26,\t\t// IGW conversion (experimental)', '\t&BurnDrvkovfbaob2,\t\t// Second IGW conversion (experimental)'),
        ('\t{ "kovfbao26", "pgm/d_pgm.cpp"},', '\t{ "kovfbaob2", "pgm/d_pgm.cpp"},'),
    ]
    for marker, entry in markers:
        if text.count(marker) != 1:
            raise ValueError('Unexpected IGW driver list marker')
        text = text.replace(marker, marker + '\n' + entry, 1)
    return text

def driverlist(text):
    if 'DRV\t\tBurnDrvkovfbao26;' in text:
        return text
    lines = text.splitlines(keepends=True)
    output = []
    counts = [0, 0, 0]
    for line in lines:
        output.append(line)
        if line.split() == ['DRV', 'BurnDrvkovshpdde;']:
            output.append('DRV\t\tBurnDrvkovfbao26;\n'); counts[0] += 1
        elif line.strip().startswith('&BurnDrvkovshpdde,'):
            output.append('\t&BurnDrvkovfbao26,\t\t// IGW conversion (experimental)\n'); counts[1] += 1
        elif line.strip().startswith('{ "kovshpdde", '):
            output.append('\t{ "kovfbao26", "pgm/d_pgm.cpp"},\n'); counts[2] += 1
    if counts[:2] != [1, 1]:
        raise ValueError('Unexpected generated driver list')
    return ''.join(output)
patch(src / 'src/dep/generated/driverlist.h', normalize(driverlist))
patch(src / 'src/dep/generated/driverlist.h', normalize(second_driverlist))
def third_driver(text):
    template = (here / 'patches/kovfbaob3.cpp').read_text(encoding='utf-8')
    if template in text:
        return text
    # Find the unlock block in the new template to build a stripped version.
    new_unlock_marker = '\t// Unlock all characters. The charlist'
    memset_marker = '\tmemset(kovfbaob3ExtraRam, 0, sizeof(kovfbaob3ExtraRam));'
    if new_unlock_marker in template:
        new_start = template.index(new_unlock_marker)
        new_end = template.index(memset_marker, new_start)
        new_unlock_block = template[new_start:new_end]
    else:
        new_unlock_block = None
    # Old v2 unlock block (clear 18 longwords — missed char 18).
    old_v2_block = ('\t// Unlock all 18 characters. The eligibility table at 0x7a2bfc has 18\n'
                    '\t// 16-byte entries; TST.L (A0,D0.L) at 0x7a25ac reads offset-0 of each.\n'
                    '\t// Zero = selectable; nonzero = locked. Entries 0-1 are already zero in ROM;\n'
                    '\t// entries 2-17 have longword = 1 (locked). Clear all 18 offset-0 longwords.\n'
                    '\t// The buffer is word-swapped; the original ROM zip remains unchanged.\n'
                    '\tfor (INT32 i = 0; i < 18; i++) {\n'
                    '\t\tINT32 base = (0x7a2bfc + i * 16) - 0x100000;\n'
                    '\t\tPGM68KROM[base ^ 1] = 0;\n'
                    '\t\tPGM68KROM[(base + 1) ^ 1] = 0;\n'
                    '\t\tPGM68KROM[(base + 2) ^ 1] = 0;\n'
                    '\t\tPGM68KROM[(base + 3) ^ 1] = 0;\n'
                    '\t}\n')
    # Old v1 wrong patch (inverted logic — locked entries 0 and 1).
    old_v1_block = ('\t// Unlock the two characters locked by zero longword at table offset 0.\n'
                    '\t// Table at 0x7a2bfc: 16-byte entries for char_id 1..18; entries 0 and 1\n'
                    '\t// have offset-0 longword = 0, which the selector reads via TST.L (A0,D0.L).\n'
                    '\t// Setting the last byte of each longword to 1 makes the check pass.\n'
                    '\t// The buffer is word-swapped; the original ROM zip remains unchanged.\n'
                    '\tPGM68KROM[(0x7a2bff - 0x100000) ^ 1] = 1;\n'
                    '\tPGM68KROM[(0x7a2c0f - 0x100000) ^ 1] = 1;\n')
    # Old v3 unlock block (branch-patch eligibility only — no color NOP).
    old_v3_block = ('\t// Unlock all characters. The charlist at 0x7a4d2c uses descriptor offset-4\n'
                    '\t// as a 1-based index into the eligibility table at 0x7a2bfc (subq #1, lsl #4,\n'
                    '\t// tst.l (a0,d0.l) at 0x7a25ac). Zero longword = selectable; nonzero = locked.\n'
                    '\t// Indices run 1..18, but table entry 18 (0x7a2d1c) overlaps code, so\n'
                    '\t// clearing the table cannot unlock char 18. Instead branch-patch both\n'
                    '\t// eligibility checks to always take the selectable path, and set the RAM\n'
                    '\t// bypass flag at 0x8227d3 (tst.b at 0x7a2596) that skips the check outright.\n'
                    '\t// The buffer is word-swapped; the original ROM zip remains unchanged.\n'
                    '\tstatic const struct { INT32 offset; UINT8 bytes[8]; } branches[] = {\n'
                    '\t\t// 0x7a25ac: tst.l (a0,d0.l); beq +2; moveq #0,d1 -> bra.b 0x7a25b4 + nops\n'
                    '\t\t{ 0x7a25ac - 0x100000, { 0x60, 0x06, 0x4e, 0x71, 0x4e, 0x71, 0x4e, 0x71 } },\n'
                    '\t\t// 0x7a0dda: tst.l (a0,d0.l); beq +6 -> bra.b 0x7a0de6 + nops\n'
                    '\t\t{ 0x7a0dda - 0x100000, { 0x60, 0x0a, 0x4e, 0x71, 0x4e, 0x71 } },\n'
                    '\t};\n'
                    '\tfor (INT32 i = 0; i < 2; i++) {\n'
                    '\t\tfor (INT32 j = 0; j < 8; j++) {\n'
                    '\t\t\tPGM68KROM[(branches[i].offset + j) ^ 1] = branches[i].bytes[j];\n'
                    '\t\t}\n'
                    '\t}\n')
    # Old v4 unlock block (eligibility branches + 2-entry colorBranches — partial color NOP).
    old_v4_block = (old_v3_block +
                    '\t// NOP the color-render gate: 0x7a2a0a bne.b+0x70 (gray if 0x824d03 nonzero)\n'
                    '\t// and 0x7a2a14 bne.b+0x66 (gray if 0x824d0c nonzero). Both branch to the gray\n'
                    '\t// render path based on runtime RAM flags the ARM sets. Replacing each bne with\n'
                    '\t// nop forces the colored render path for all chars including runtime-added ones.\n'
                    '\tstatic const INT32 colorBranches[] = {\n'
                    '\t\t0x7a2a0a - 0x100000,  // bne.b -> gray path when 0x824d03 nonzero\n'
                    '\t\t0x7a2a14 - 0x100000,  // bne.b -> gray path when 0x824d0c nonzero\n'
                    '\t};\n'
                    '\tfor (INT32 i = 0; i < 2; i++) {\n'
                    '\t\tPGM68KROM[(colorBranches[i] + 0) ^ 1] = 0x4e;\n'
                    '\t\tPGM68KROM[(colorBranches[i] + 1) ^ 1] = 0x71;\n'
                    '\t}\n')
    # Old v5 unlock block (eligibility + 12-entry ramBranches, conflicting variable name).
    old_v5_block = (old_v3_block +
                    '\t// NOP all runtime-RAM unlock gates. The ARM sets flags at 0x824d03/0c/0f/11\n'
                    '\t// to mark which chars are unlocked; the 68K render/select code branches on\n'
                    '\t// these flags. Each site: tst.b (RAM).l (6 bytes) + beq.b/bne.b (2 bytes).\n'
                    '\t// Replacing the branch with nop forces every char through the unlocked path.\n'
                    '\t// Offsets are (ROM_address - 0x100000); buffer is word-swapped.\n'
                    '\tstatic const INT32 ramBranches[] = {\n'
                    '\t\t// --- render color vs gray ---\n'
                    '\t\t0x7a2a0a - 0x100000,  // bne.b +0x70 (gray if 0x824d03 nonzero)\n'
                    '\t\t0x7a2a14 - 0x100000,  // bne.b +0x66 (gray if 0x824d0c nonzero)\n'
                    '\t\t// --- 0x824d0f gates (skip char if flag==0) ---\n'
                    '\t\t0x7a0dfc - 0x100000,  // beq.b +0x12 -> JMP bailout\n'
                    '\t\t0x7a0e24 - 0x100000,  // beq.b +0x10 -> JMP bailout\n'
                    '\t\t0x7a2faa - 0x100000,  // beq.b +0x12 -> JMP bailout\n'
                    '\t\t0x7a2fd2 - 0x100000,  // beq.b +0x02 -> rts (skip)\n'
                    '\t\t0x7a32a6 - 0x100000,  // beq.b +0x26 -> skip render\n'
                    '\t\t0x7a32f0 - 0x100000,  // beq.b +0x12 -> JMP bailout\n'
                    '\t\t0x7a4030 - 0x100000,  // beq.b +0x10 -> JMP bailout\n'
                    '\t\t0x7a40f0 - 0x100000,  // beq.b +0x10 -> JMP bailout\n'
                    '\t\t0x7a4bf8 - 0x100000,  // beq.b +0x06 -> JMP bailout\n'
                    '\t\t0x7a4f56 - 0x100000,  // beq.b +0x06 -> JMP bailout\n'
                    '\t};\n'
                    '\tfor (INT32 i = 0; i < 12; i++) {\n'
                    '\t\tPGM68KROM[(ramBranches[i] + 0) ^ 1] = 0x4e;\n'
                    '\t\tPGM68KROM[(ramBranches[i] + 1) ^ 1] = 0x71;\n'
                    '\t}\n')
    # Old v6 unlock block (eligibility + 13-entry ramBranches, with 0x7a07fc added).
    old_v6_block = old_v5_block.replace(
        '\t\t// --- 0x824d0f gates (skip char if flag==0) ---\n'
        '\t\t0x7a0dfc - 0x100000,  // beq.b +0x12 -> JMP bailout\n',
        '\t\t// --- 0x824d0f gates (skip char if flag==0) ---\n'
        '\t\t0x7a07fc - 0x100000,  // beq.b +0x02 -> skip (site 0x7a07f6)\n'
        '\t\t0x7a0dfc - 0x100000,  // beq.b +0x12 -> JMP bailout\n', 1
    ).replace('\tfor (INT32 i = 0; i < 12; i++) {\n', '\tfor (INT32 i = 0; i < 13; i++) {\n', 1)
    # Old v7 unlock block (eligibility + 29 RAM-flag NOPs; characters stayed gray).
    old_v7_block = (here / 'patches/kovfbaob3_old_v7_unlock.txt').read_text(encoding='utf-8')
    if new_unlock_block:
        for old_block in (old_v7_block, old_v6_block, old_v5_block, old_v4_block, old_v3_block, old_v2_block, old_v1_block):
            if old_block in text:
                return text.replace(old_block, new_unlock_block, 1)
        # Migrate a template that has no unlock block at all.
        before_characters = template[:new_start] + template[new_end:]
        if before_characters in text:
            return text.replace(before_characters, template, 1)
    if 'BurnDrvkovfbaob3 =' in text:
        raise ValueError('Existing third IGW driver does not match the template')
    return text + '\n' + template
patch(driver_path, normalize(third_driver))

def third_driverlist(text):
    markers = [
        ('DRV\t\tBurnDrvkovfbaob2;', 'DRV\t\tBurnDrvkovfbaob3;'),
        ('\t&BurnDrvkovfbaob2,\t\t// Second IGW conversion (experimental)', '\t&BurnDrvkovfbaob3,\t\t// Third IGW conversion (experimental)'),
        ('\t{ "kovfbaob2", "pgm/d_pgm.cpp"},', '\t{ "kovfbaob3", "pgm/d_pgm.cpp"},'),
    ]
    for marker, entry in markers:
        if text.count(entry) == 1:
            continue
        if text.count(marker) != 1 or entry in text:
            raise ValueError('Unexpected third IGW driver list marker')
        text = text.replace(marker, marker + '\n' + entry, 1)
    return text
patch(src / 'src/dep/generated/driverlist.h', normalize(third_driverlist))
def fourth_driver(text):
    template = (here / 'patches/kovfbaob4.cpp').read_text(encoding='utf-8')
    if template in text:
        return text
    # Migrate the exact template before the character selection changes.
    start = template.index('\t// Read a nonzero ROM byte at both character eligibility checks.')
    end = template.index('\t// This game writes Z80 sound code while the bus is disconnected.', start)
    before_characters = template[:start] + template[end:]
    if before_characters in text:
        return text.replace(before_characters, template, 1)
    # Migrate the exact previous template, before the protection RAM mapping.
    start = before_characters.index('static UINT8 kovfbaob4ProtectionRam[')
    end = before_characters.index('static UINT8 kovfbaob4Bios[', start)
    before_ram = before_characters[:start] + before_characters[end:]
    before_ram = before_ram.replace('\t\tarea.Data = kovfbaob4ProtectionRam;\n\t\tarea.nLen = sizeof(kovfbaob4ProtectionRam);\n\t\tarea.szName = "IGW protection RAM";\n\t\tBurnAcb(&area);\n', '', 1)
    before_ram = before_ram.replace('\tmemset(kovfbaob4ProtectionRam, 0, sizeof(kovfbaob4ProtectionRam));\n\tmemcpy(kovfbaob4ProtectionRam + 0x100, kovfbaob4ProtectionKey, sizeof(kovfbaob4ProtectionKey));\n', '', 1)
    before_ram = before_ram.replace('\tSekMapMemory(kovfbaob4ProtectionRam, 0x090000, 0x09ffff, MAP_RAM);\n', '', 1)
    if before_ram in text:
        return text.replace(before_ram, template, 1)
    # Migrate the exact BIOS-enabled template before the Z80 bus fix.
    before_bus = before_ram.replace('extern INT32 pgmZ80BusAlways;\n', '', 1).replace('\t// This game writes Z80 sound code while the bus is disconnected.\n\tpgmZ80BusAlways = 1;\n', '', 1)
    if before_bus in text:
        return text.replace(before_bus, template, 1)
    # Migrate only the exact pre-BIOS template, leaving all other drivers untouched.
    start = before_ram.index('#include <stdio.h>\n')
    end = before_ram.index('\nstatic INT32 kovfbaob4Exit()', start)
    legacy = (before_ram[:start] + 'extern void install_protection_asic27a_kovpluststd();\n'
              'static UINT16 kovfbaob4Dispatch[0x10000];\n'
              'static UINT8 kovfbaob4ExtraRam[0xe0000];\n' + before_ram[end:])
    legacy = legacy.replace('\tINT32 result = pgmExit();\n\tkovfbaob4AsicReset = NULL;\n'
                            '\tmemset(kovfbaob4Bios, 0, sizeof(kovfbaob4Bios));\n'
                            '\treturn result;', '\treturn pgmExit();', 1)
    legacy = legacy.replace('\tpPgmProtCallback = kovfbaob4InstallProtection;\n'
                            '\tINT32 result = pgmInit();\n'
                            '\tif (result) {\n\t\tpPgmProtCallback = NULL;\n'
                            '\t\tpPgmResetCallback = NULL;\n\t\tnPGMSpriteBufferHack = 0;\n'
                            '\t\tkovfbaob4AsicReset = NULL;\n'
                            '\t\tmemset(kovfbaob4Bios, 0, sizeof(kovfbaob4Bios));\n'
                            '\t\treturn result;\n\t}',
                            '\tpPgmProtCallback = install_protection_asic27a_kovpluststd;\n'
                            '\tINT32 result = pgmInit();\n\tif (result) return result;', 1)
    legacy = legacy.replace('\tif (kovfbaob4LoadBios()) return 1;\n\tnPGMSpriteBufferHack = 1;',
                            '\tnPGMSpriteBufferHack = 1;\n\t', 1)
    if legacy in text:
        return text.replace(legacy, template, 1)
    if 'BurnDrvkovfbaob4 =' in text:
        raise ValueError('Existing fourth IGW driver does not match the template')
    return text + '\n' + template
patch(driver_path, normalize(fourth_driver))

def fourth_driverlist(text):
    markers = [
        ('DRV\t\tBurnDrvkovfbaob3;', 'DRV\t\tBurnDrvkovfbaob4;'),
        ('\t&BurnDrvkovfbaob3,\t\t// Third IGW conversion (experimental)', '\t&BurnDrvkovfbaob4,\t\t// Fourth IGW conversion (experimental)'),
        ('\t{ "kovfbaob3", "pgm/d_pgm.cpp"},', '\t{ "kovfbaob4", "pgm/d_pgm.cpp"},'),
    ]
    for marker, entry in markers:
        if text.count(entry) == 1:
            continue
        if text.count(marker) != 1 or entry in text:
            raise ValueError('Unexpected fourth IGW driver list marker')
        text = text.replace(marker, marker + '\n' + entry, 1)
    return text
patch(src / 'src/dep/generated/driverlist.h', normalize(fourth_driverlist))
def fifth_driver(text):
    template = (here / 'patches/kovfbaob5.cpp').read_text(encoding='utf-8')
    if template in text:
        return text
    unlock_marker = '\t// Unlock Stage 9 & Loop 2 without score grind'
    arm_marker = '\tArm7SetIdleLoopAddress(0x260);'
    if unlock_marker in template and arm_marker in template:
        u_start = template.index(unlock_marker)
        u_end = template.index(arm_marker, u_start)
        no_unlock = template[:u_start] + template[u_end:]
        if no_unlock in text:
            return text.replace(no_unlock, template, 1)
    if 'BurnDrvkovfbaob5 =' in text:
        raise ValueError('Existing fifth IGW driver does not match the template')
    return text + '\n' + template
patch(driver_path, normalize(fifth_driver))

def fifth_driverlist(text):
    markers = [
        ('DRV\t\tBurnDrvkovfbaob4;', 'DRV\t\tBurnDrvkovfbaob5;'),
        ('\t&BurnDrvkovfbaob4,\t\t// Fourth IGW conversion (experimental)', '\t&BurnDrvkovfbaob5,\t\t// Fifth IGW conversion (experimental)'),
        ('\t{ "kovfbaob4", "pgm/d_pgm.cpp"},', '\t{ "kovfbaob5", "pgm/d_pgm.cpp"},'),
    ]
    for marker, entry in markers:
        if text.count(entry) == 1:
            continue
        if text.count(marker) != 1 or entry in text:
            raise ValueError('Unexpected fifth IGW driver list marker')
        text = text.replace(marker, marker + '\n' + entry, 1)
    return text
patch(src / 'src/dep/generated/driverlist.h', normalize(fifth_driverlist))

def sixth_driver(text):
    template = (here / 'patches/kovfbaob6.cpp').read_text(encoding='utf-8')
    if template in text:
        return text
    marker = '// Experimental IGW conversion driver for ytzy5 (gsjj_49f63679.cyc).'
    idx = text.find(marker)
    if idx != -1:
        end = text.find('\n};\n', idx)
        if end != -1:
            return text[:idx] + template.rstrip('\n') + text[end + 3:]
        if text[idx:].rstrip().endswith('};'):
            return text[:idx] + template
    if 'BurnDrvkovfbaob6 =' in text:
        raise ValueError('Existing sixth IGW driver does not match the template')
    return text + '\n' + template
patch(driver_path, normalize(sixth_driver))

def sixth_driverlist(text):
    markers = [
        ('DRV\t\tBurnDrvkovfbaob5;', 'DRV\t\tBurnDrvkovfbaob6;'),
        ('\t&BurnDrvkovfbaob5,\t\t// Fifth IGW conversion (experimental)', '\t&BurnDrvkovfbaob6,\t\t// Sixth IGW conversion (experimental)'),
        ('\t{ "kovfbaob5", "pgm/d_pgm.cpp"},', '\t{ "kovfbaob6", "pgm/d_pgm.cpp"},'),
    ]
    for marker, entry in markers:
        if text.count(entry) == 1:
            continue
        if text.count(marker) != 1 or entry in text:
            raise ValueError('Unexpected sixth IGW driver list marker')
        text = text.replace(marker, marker + '\n' + entry, 1)
    return text
patch(src / 'src/dep/generated/driverlist.h', normalize(sixth_driverlist))

def seventh_driver(text):
    template = (here / 'patches/kovfbaob6_vi.cpp').read_text(encoding='utf-8').replace('\r\n', '\n')
    if template.rstrip('\n') in text:
        return text
    marker = '// Vietnamese localized variant of ytzy5 (kovfbaob6 -> kovfbaob6_vi).'
    idx = text.find(marker)
    if idx != -1:
        drv = text.find('struct BurnDriver BurnDrvkovfbaob6_vi', idx)
        if drv != -1:
            end = text.find('\n};', drv)
            if end != -1:
                return text[:idx] + template.rstrip('\n') + text[end + 3:]
    if 'BurnDrvkovfbaob6_vi =' in text:
        raise ValueError('Existing seventh IGW driver does not match the template')
    return text.rstrip('\n') + '\n\n' + template.rstrip('\n') + '\n'
patch(driver_path, normalize(seventh_driver))

def seventh_driverlist(text):
    markers = [
        ('DRV\t\tBurnDrvkovfbaob6;', 'DRV\t\tBurnDrvkovfbaob6_vi;'),
        ('\t&BurnDrvkovfbaob6,\t\t// Sixth IGW conversion (experimental)', '\t&BurnDrvkovfbaob6_vi,\t\t// Vietnamese localized ytzy5 conversion'),
        ('\t{ "kovfbaob6", "pgm/d_pgm.cpp"},', '\t{ "kovfbaob6_vi", "pgm/d_pgm.cpp"},'),
    ]
    for marker, entry in markers:
        if text.count(entry) == 1:
            continue
        if text.count(marker) != 1 or entry in text:
            raise ValueError('Unexpected seventh IGW driver list marker')
        text = text.replace(marker, marker + '\n' + entry, 1)
    return text
patch(src / 'src/dep/generated/driverlist.h', normalize(seventh_driverlist))

def eighth_driver(text):
    template = (here / 'patches/kovfbaob7.cpp').read_text(encoding='utf-8').replace('\r\n', '\n')
    if template.rstrip('\n') in text:
        return text
    marker = '// Experimental IGW conversion driver for kov2pws4 / Yitong Zhongyuan 4 (gsjj_509dce36.cyc).'
    idx = text.find(marker)
    if idx != -1:
        drv = text.find('struct BurnDriver BurnDrvkovfbaob7', idx)
        if drv != -1:
            end = text.find('\n};', drv)
            if end != -1:
                return text[:idx] + template.rstrip('\n') + text[end + 3:]
    if 'BurnDrvkovfbaob7 =' in text:
        raise ValueError('Existing eighth IGW driver does not match the template')
    return text.rstrip('\n') + '\n\n' + template.rstrip('\n') + '\n'
patch(driver_path, normalize(eighth_driver))

def eighth_driverlist(text):
    markers = [
        ('DRV\t\tBurnDrvkovfbaob6_vi;', 'DRV\t\tBurnDrvkovfbaob7;'),
        ('\t&BurnDrvkovfbaob6_vi,\t\t// Vietnamese localized ytzy5 conversion', '\t&BurnDrvkovfbaob7,\t\t// Eighth IGW conversion (experimental)'),
        ('\t{ "kovfbaob6_vi", "pgm/d_pgm.cpp"},', '\t{ "kovfbaob7", "pgm/d_pgm.cpp"},'),
    ]
    for marker, entry in markers:
        if text.count(entry) == 1:
            continue
        if text.count(marker) != 1 or entry in text:
            raise ValueError('Unexpected eighth IGW driver list marker')
        text = text.replace(marker, marker + '\n' + entry, 1)
    return text
patch(src / 'src/dep/generated/driverlist.h', normalize(eighth_driverlist))

def ninth_driver(text):
    template = (here / 'patches/kovfbaob8.cpp').read_text(encoding='utf-8').replace('\r\n', '\n')
    if template.rstrip('\n') in text:
        return text
    marker = '// Experimental IGW conversion driver for gsjj_7038dd84.cyc (HERO v100 / kovshp hack).'
    idx = text.find(marker)
    if idx != -1:
        drv = text.find('struct BurnDriver BurnDrvkovfbaob8', idx)
        if drv != -1:
            end = text.find('\n};', drv)
            if end != -1:
                return text[:idx] + template.rstrip('\n') + text[end + 3:]
    if 'BurnDrvkovfbaob8 =' in text:
        raise ValueError('Existing ninth IGW driver does not match the template')
    return text.rstrip('\n') + '\n\n' + template.rstrip('\n') + '\n'
patch(driver_path, normalize(ninth_driver))

def ninth_driverlist(text):
    markers = [
        ('DRV\t\tBurnDrvkovfbaob7;', 'DRV\t\tBurnDrvkovfbaob8;'),
        ('\t&BurnDrvkovfbaob7,\t\t// Eighth IGW conversion (experimental)', '\t&BurnDrvkovfbaob8,\t\t// Ninth IGW conversion (experimental)'),
        ('\t{ "kovfbaob7", "pgm/d_pgm.cpp"},', '\t{ "kovfbaob8", "pgm/d_pgm.cpp"},'),
    ]
    for marker, entry in markers:
        if text.count(entry) == 1:
            continue
        if text.count(marker) != 1 or entry in text:
            raise ValueError('Unexpected ninth IGW driver list marker')
        text = text.replace(marker, marker + '\n' + entry, 1)
    return text
patch(src / 'src/dep/generated/driverlist.h', normalize(ninth_driverlist))

def tenth_driver(text):
    template = (here / 'patches/kov2pshjzv.cpp').read_text(encoding='utf-8').replace('\r\n', '\n')
    if template.rstrip('\n') in text:
        return text
    marker = '// Experimental IGW conversion driver for Tam Quoc Chien Ky 2 - Suong Han Cuu Chau (Noi trac V).'
    idx = text.find(marker)
    if idx != -1:
        drv = text.find('struct BurnDriver BurnDrvkov2pshjzv', idx)
        if drv != -1:
            end = text.find('\n};', drv)
            if end != -1:
                return text[:idx] + template.rstrip('\n') + text[end + 3:]
    if 'BurnDrvkov2pshjzv =' in text:
        raise ValueError('Existing tenth IGW driver does not match the template')
    return text.rstrip('\n') + '\n\n' + template.rstrip('\n') + '\n'
patch(driver_path, normalize(tenth_driver))

def tenth_driverlist(text):
    markers = [
        ('DRV\t\tBurnDrvkovfbaob8;', 'DRV\t\tBurnDrvkov2pshjzv;'),
        ('\t&BurnDrvkovfbaob8,\t\t// Ninth IGW conversion (experimental)', '\t&BurnDrvkov2pshjzv,\t\t// Tenth IGW conversion (experimental)'),
        ('\t{ "kovfbaob8", "pgm/d_pgm.cpp"},', '\t{ "kov2pshjzv", "pgm/d_pgm.cpp"},'),
    ]
    for marker, entry in markers:
        if text.count(entry) == 1:
            continue
        if text.count(marker) != 1 or entry in text:
            raise ValueError('Unexpected tenth IGW driver list marker')
        text = text.replace(marker, marker + '\n' + entry, 1)
    return text
patch(src / 'src/dep/generated/driverlist.h', normalize(tenth_driverlist))

def eleventh_driver(text):
    template = (here / 'patches/kovfbaob9.cpp').read_text(encoding='utf-8').replace('\r\n', '\n')
    if template.rstrip('\n') in text:
        return text
    marker = '// Experimental IGW conversion driver for 6df267f8.cyca (kovytzyws_xydb / Yitong Zhongyuan 3 Classic).'
    idx = text.find(marker)
    if idx != -1:
        drv = text.find('struct BurnDriver BurnDrvkovfbaob9', idx)
        if drv != -1:
            end = text.find('\n};', drv)
            if end != -1:
                return text[:idx] + template.rstrip('\n') + text[end + 3:]
    if 'BurnDrvkovfbaob9 =' in text:
        raise ValueError('Existing eleventh IGW driver does not match the template')
    return text.rstrip('\n') + '\n\n' + template.rstrip('\n') + '\n'
patch(driver_path, normalize(eleventh_driver))

def eleventh_driverlist(text):
    markers = [
        ('DRV\t\tBurnDrvkov2pshjzv;', 'DRV\t\tBurnDrvkovfbaob9;'),
        ('\t&BurnDrvkov2pshjzv,\t\t// Tenth IGW conversion (experimental)', '\t&BurnDrvkovfbaob9,\t\t// Eleventh IGW conversion (experimental)'),
        ('\t{ "kov2pshjzv", "pgm/d_pgm.cpp"},', '\t{ "kovfbaob9", "pgm/d_pgm.cpp"},'),
    ]
    for marker, entry in markers:
        if text.count(entry) == 1:
            continue
        if text.count(marker) != 1 or entry in text:
            raise ValueError('Unexpected eleventh IGW driver list marker')
        text = text.replace(marker, marker + '\n' + entry, 1)
    return text
patch(src / 'src/dep/generated/driverlist.h', normalize(eleventh_driverlist))

def igw_lock_core(text):
    if 'igw_host_bound_ok' in text:
        return text
    text = text.replace('#define FBA_AUTH_FAILOPEN 1', '#define FBA_AUTH_FAILOPEN 0', 1)

    ecert_dbg_hex = 'E63CFA6BF28844DCE3FAD1457FD85CB16077E97C1C81797F8E6EDEB0EBE9D92E'
    ecert_rel_hex = '3C7860E14B237809D44C436706C3098C53828E8CAAFE0E84882BBB9A9C5E84E7'
    ecert_dbg_c = ','.join(f'0x{b ^ 0xA7:02x}' for b in bytes.fromhex(ecert_dbg_hex))
    ecert_rel_c = ','.join(f'0x{b ^ 0x5D:02x}' for b in bytes.fromhex(ecert_rel_hex))

    helper = """static uint32_t igw_rd32le(const uint8_t *p)
{
\treturn (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t igw_rd64le(const uint8_t *p)
{
\treturn (uint64_t)igw_rd32le(p) | ((uint64_t)igw_rd32le(p + 4) << 32);
}

static void igw_sha256(const uint8_t *data, size_t len, uint8_t out[32])
{
\tstatic const uint32_t K[64] = {
\t\t0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
\t\t0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
\t\t0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
\t\t0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
\t\t0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
\t\t0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
\t\t0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
\t\t0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
\t};
\tuint32_t h[8] = {
\t\t0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u
\t};
\tuint8_t blk[64];
\tsize_t pos = 0, rem;
\tuint64_t bits;
\tint i;
#define IGW_ROTR(x,n) (((x) >> (n)) | ((x) << (32 - (n))))
\twhile (pos + 64 <= len) {
\t\tconst uint8_t *p = data + pos;
\t\tuint32_t w[64], a, b, c, d, e, f, g, hh;
\t\tfor (i = 0; i < 16; i++)
\t\t\tw[i] = ((uint32_t)p[i*4] << 24) | ((uint32_t)p[i*4+1] << 16) | ((uint32_t)p[i*4+2] << 8) | p[i*4+3];
\t\tfor (i = 16; i < 64; i++) {
\t\t\tuint32_t s0 = IGW_ROTR(w[i-15], 7) ^ IGW_ROTR(w[i-15], 18) ^ (w[i-15] >> 3);
\t\t\tuint32_t s1 = IGW_ROTR(w[i-2], 17) ^ IGW_ROTR(w[i-2], 19) ^ (w[i-2] >> 10);
\t\t\tw[i] = w[i-16] + s0 + w[i-7] + s1;
\t\t}
\t\ta=h[0]; b=h[1]; c=h[2]; d=h[3]; e=h[4]; f=h[5]; g=h[6]; hh=h[7];
\t\tfor (i = 0; i < 64; i++) {
\t\t\tuint32_t S1 = IGW_ROTR(e, 6) ^ IGW_ROTR(e, 11) ^ IGW_ROTR(e, 25);
\t\t\tuint32_t ch = (e & f) ^ ((~e) & g);
\t\t\tuint32_t t1 = hh + S1 + ch + K[i] + w[i];
\t\t\tuint32_t S0 = IGW_ROTR(a, 2) ^ IGW_ROTR(a, 13) ^ IGW_ROTR(a, 22);
\t\t\tuint32_t maj = (a & b) ^ (a & c) ^ (b & c);
\t\t\tuint32_t t2 = S0 + maj;
\t\t\thh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
\t\t}
\t\th[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
\t\tpos += 64;
\t}
\trem = len - pos;
\tmemset(blk, 0, sizeof(blk));
\tif (rem) memcpy(blk, data + pos, rem);
\tblk[rem] = 0x80;
\tfor (int pass = 0; pass < (rem >= 56 ? 2 : 1); pass++) {
\t\tuint32_t w[64], a, b, c, d, e, f, g, hh;
\t\tif (pass == 0 && rem >= 56) {
\t\t\t/* compress current blk then zero for length block */
\t\t} else if (pass == 1) {
\t\t\tmemset(blk, 0, sizeof(blk));
\t\t\tbits = (uint64_t)len * 8ULL;
\t\t\tfor (i = 0; i < 8; i++) blk[56 + i] = (uint8_t)(bits >> (56 - i * 8));
\t\t} else {
\t\t\tbits = (uint64_t)len * 8ULL;
\t\t\tfor (i = 0; i < 8; i++) blk[56 + i] = (uint8_t)(bits >> (56 - i * 8));
\t\t}
\t\tfor (i = 0; i < 16; i++)
\t\t\tw[i] = ((uint32_t)blk[i*4] << 24) | ((uint32_t)blk[i*4+1] << 16) | ((uint32_t)blk[i*4+2] << 8) | blk[i*4+3];
\t\tfor (i = 16; i < 64; i++) {
\t\t\tuint32_t s0 = IGW_ROTR(w[i-15], 7) ^ IGW_ROTR(w[i-15], 18) ^ (w[i-15] >> 3);
\t\t\tuint32_t s1 = IGW_ROTR(w[i-2], 17) ^ IGW_ROTR(w[i-2], 19) ^ (w[i-2] >> 10);
\t\t\tw[i] = w[i-16] + s0 + w[i-7] + s1;
\t\t}
\t\ta=h[0]; b=h[1]; c=h[2]; d=h[3]; e=h[4]; f=h[5]; g=h[6]; hh=h[7];
\t\tfor (i = 0; i < 64; i++) {
\t\t\tuint32_t S1 = IGW_ROTR(e, 6) ^ IGW_ROTR(e, 11) ^ IGW_ROTR(e, 25);
\t\t\tuint32_t ch = (e & f) ^ ((~e) & g);
\t\t\tuint32_t t1 = hh + S1 + ch + K[i] + w[i];
\t\t\tuint32_t S0 = IGW_ROTR(a, 2) ^ IGW_ROTR(a, 13) ^ IGW_ROTR(a, 22);
\t\t\tuint32_t maj = (a & b) ^ (a & c) ^ (b & c);
\t\t\tuint32_t t2 = S0 + maj;
\t\t\thh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
\t\t}
\t\th[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
\t}
#undef IGW_ROTR
\tfor (i = 0; i < 8; i++) {
\t\tout[i*4] = (uint8_t)(h[i] >> 24); out[i*4+1] = (uint8_t)(h[i] >> 16);
\t\tout[i*4+2] = (uint8_t)(h[i] >> 8); out[i*4+3] = (uint8_t)h[i];
\t}
}

/* [PC] cert bi mat chung giua loi va frontend (giau, dung lai luc chay) + chong debug Windows. */
#if !defined(__ANDROID__)
#if defined(_WIN32)
extern "C" __declspec(dllimport) int __stdcall IsDebuggerPresent(void);
static int igw_pc_dbg(void) { return IsDebuggerPresent() ? 1 : 0; }
#else
static int igw_pc_dbg(void) { return 0; }
#endif
static void igw_pc_secret(uint8_t out[32]) {
\tstatic const uint8_t T[32] = { 0xd5,0xbe,0xbf,0x4c,0x06,0x9c,0x13,0x89,0xa3,0x98,0x8a,0x37,0x77,0xad,0xf0,0xe3,0x56,0x0b,0x26,0xcd,0xe5,0x65,0x05,0xb0,0x58,0x4f,0xca,0x39,0xab,0x92,0xf5,0x95 };
\tstatic const uint8_t M[8] = { 0xef,0xa0,0x1c,0xc2,0x38,0xde,0x7f,0xab };
\tint i; for (i = 0; i < 32; i++) out[i] = (uint8_t)(T[i] ^ M[i & 7] ^ (uint8_t)(i * 0x2D + 0x11));
}
#endif
static int igw_read_apk_cert(uint8_t out[32])
{
\tstatic int s_cached = 0;
\tstatic int s_ok = 0;
\tstatic uint8_t s_hash[32];
\tif (s_cached) {
\t\tif (s_ok) memcpy(out, s_hash, 32);
\t\treturn s_ok;
\t}
\ts_cached = 1;
#ifdef __ANDROID__
\tchar apkPath[512];
\tFILE *fm, *fa;
\tlong fsz, tailLen, i;
\tuint8_t *tail = NULL, *blk = NULL;
\tuint32_t cdOff = 0;
\tint foundEocd = 0;
\tuint8_t foot[24];
\tuint64_t blkSz;
\tsize_t pos = 8;
\tapkPath[0] = '\\0';
\tfm = fopen("/proc/self/maps", "r");
\tif (fm) {
\t\tchar line[768];
\t\twhile (fgets(line, sizeof(line), fm)) {
\t\t\tchar *p = strchr(line, '/');
\t\t\tsize_t l;
\t\t\tif (!p) continue;
\t\t\tl = strlen(p);
\t\t\twhile (l > 0 && (p[l-1] == '\\n' || p[l-1] == '\\r')) p[--l] = '\\0';
\t\t\tif (l > 9 && strcmp(p + l - 9, "/base.apk") == 0) {
\t\t\t\tstrncpy(apkPath, p, sizeof(apkPath) - 1);
\t\t\t\tapkPath[sizeof(apkPath) - 1] = '\\0';
\t\t\t\tbreak;
\t\t\t}
\t\t}
\t\tfclose(fm);
\t}
\tif (!apkPath[0]) return 0;
\tfa = fopen(apkPath, "rb");
\tif (!fa) return 0;
\tfseek(fa, 0, SEEK_END);
\tfsz = ftell(fa);
\tif (fsz < 64) { fclose(fa); return 0; }
\ttailLen = fsz > 65560 ? 65560 : fsz;
\ttail = (uint8_t *)malloc((size_t)tailLen);
\tif (!tail) { fclose(fa); return 0; }
\tfseek(fa, fsz - tailLen, SEEK_SET);
\tif (fread(tail, 1, (size_t)tailLen, fa) != (size_t)tailLen) { free(tail); fclose(fa); return 0; }
\tfor (i = tailLen - 22; i >= 0; --i) {
\t\tif (tail[i] == 0x50 && tail[i+1] == 0x4b && tail[i+2] == 0x05 && tail[i+3] == 0x06) {
\t\t\tcdOff = igw_rd32le(tail + i + 16);
\t\t\tfoundEocd = 1;
\t\t\tbreak;
\t\t}
\t}
\tfree(tail);
\tif (!foundEocd || cdOff < 32 || (long)cdOff > fsz) { fclose(fa); return 0; }
\tfseek(fa, (long)cdOff - 24, SEEK_SET);
\tif (fread(foot, 1, 24, fa) != 24 || memcmp(foot + 8, "APK Sig Block 42", 16) != 0) { fclose(fa); return 0; }
\tblkSz = igw_rd64le(foot);
\tif (blkSz < 24 || blkSz > (uint64_t)cdOff - 8 || blkSz > (4u << 20)) { fclose(fa); return 0; }
\tblk = (uint8_t *)malloc((size_t)blkSz);
\tif (!blk) { fclose(fa); return 0; }
\tfseek(fa, (long)(cdOff - 8 - blkSz), SEEK_SET);
\tif (fread(blk, 1, (size_t)blkSz, fa) != (size_t)blkSz) { free(blk); fclose(fa); return 0; }
\tfclose(fa);
\twhile (pos + 12 <= (size_t)blkSz - 24) {
\t\tuint64_t plen = igw_rd64le(blk + pos);
\t\tuint32_t pid = igw_rd32le(blk + pos + 8);
\t\tif (plen < 4 || pos + 8 + plen > (size_t)blkSz - 24) break;
\t\tif (pid == 0x7109871au || pid == 0xf05368c0u) {
\t\t\tsize_t v = pos + 12, end = pos + 8 + (size_t)plen;
\t\t\tuint32_t digLen, c0Len;
\t\t\tif (v + 20 > end) break;
\t\t\tv += 12;
\t\t\tdigLen = igw_rd32le(blk + v); v += 4;
\t\t\tif (v + digLen + 8 > end) break;
\t\t\tv += digLen + 4;
\t\t\tc0Len = igw_rd32le(blk + v); v += 4;
\t\t\tif (c0Len == 0 || v + c0Len > end) break;
\t\t\tigw_sha256(blk + v, c0Len, s_hash);
\t\t\tmemcpy(out, s_hash, 32);
\t\t\ts_ok = 1;
\t\t\tfree(blk);
\t\t\treturn 1;
\t\t}
\t\tpos += 8 + (size_t)plen;
\t}
\tfree(blk);
\treturn 0;
#else
\tigw_pc_secret(s_hash);
\tmemcpy(out, s_hash, 32);
\ts_ok = 1;
\treturn 1;
#endif
}

static int igw_anti_tamper_maps(int check_lib)
{
#ifdef __ANDROID__
\tstatic const uint8_t elib[] = { 'l'^0x3C,'i'^0x3C,'b'^0x3C,'f'^0x3C,'b'^0x3C,'a'^0x3C,'p'^0x3C,'l'^0x3C,'a'^0x3C,'y'^0x3C,'e'^0x3C,'r'^0x3C,'.'^0x3C,'s'^0x3C,'o'^0x3C };
\tstatic const uint8_t ef1[]  = { 'f'^0x41,'r'^0x41,'i'^0x41,'d'^0x41,'a'^0x41,'-'^0x41 };
\tstatic const uint8_t ef2[]  = { 'g'^0x42,'u'^0x42,'m'^0x42,'-'^0x42,'j'^0x42,'s'^0x42 };
\tchar libn[16], f1[7], f2[7], line[512];
\tFILE *f;
\tint i, ok_lib = check_lib ? 0 : 1, bad = 0;
\tfor (i = 0; i < 15; i++) libn[i] = (char)(elib[i] ^ 0x3C);
\tlibn[15] = '\\0';
\tfor (i = 0; i < 6; i++) { f1[i] = (char)(ef1[i] ^ 0x41); f2[i] = (char)(ef2[i] ^ 0x42); }
\tf1[6] = f2[6] = '\\0';
\tf = fopen("/proc/self/status", "r");
\tif (f) {
\t\twhile (fgets(line, sizeof(line), f)) {
\t\t\tif (strncmp(line, "TracerPid:", 10) == 0) {
\t\t\t\tif (atoi(line + 10) != 0) { bad = 1; break; }
\t\t\t\tbreak;
\t\t\t}
\t\t}
\t\tfclose(f);
\t}
\tif (bad) return 0;
\tf = fopen("/proc/self/maps", "r");
\tif (f) {
\t\twhile (fgets(line, sizeof(line), f)) {
\t\t\tif (strstr(line, f1) || strstr(line, f2)) { bad = 1; break; }
\t\t\tif (check_lib && strstr(line, libn) != NULL) ok_lib = 1;
\t\t}
\t\tfclose(f);
\t}
\treturn !bad && ok_lib;
#else
\t(void)check_lib;
\tif (igw_pc_dbg()) return 0;
\treturn 1;
#endif
}

static int igw_host_bound_ok(void)
{
#ifdef __ANDROID__
\tstatic const uint8_t epkg[] = { 'c'^0x5A,'o'^0x5A,'m'^0x5A,'.'^0x5A,'f'^0x5A,'b'^0x5A,'a'^0x5A,'.'^0x5A,'p'^0x5A,'l'^0x5A,'a'^0x5A,'y'^0x5A,'e'^0x5A,'r'^0x5A };
\tstatic const uint8_t ecert_dbg[32] = { """ + ecert_dbg_c + """ };
\tstatic const uint8_t ecert_rel[32] = { """ + ecert_rel_c + """ };
\tchar pkg[15], cmd[128];
\tuint8_t cert[32];
\tFILE *f;
\tint i, ok_cmd = 0, m_dbg = 1, m_rel = 1;
\tfor (i = 0; i < 14; i++) pkg[i] = (char)(epkg[i] ^ 0x5A);
\tpkg[14] = '\\0';
\tf = fopen("/proc/self/cmdline", "rb");
\tif (f) {
\t\tsize_t n = fread(cmd, 1, sizeof(cmd) - 1, f);
\t\tfclose(f);
\t\tcmd[n] = '\\0';
\t\tif (n >= 14 && strncmp(cmd, pkg, 14) == 0 && (cmd[14] == '\\0' || cmd[14] == ':'))
\t\t\tok_cmd = 1;
\t}
\tif (!ok_cmd || !igw_anti_tamper_maps(1) || !igw_read_apk_cert(cert)) return 0;
\tfor (i = 0; i < 32; i++) {
\t\tif (cert[i] != (uint8_t)(ecert_dbg[i] ^ 0xA7)) m_dbg = 0;
\t\tif (cert[i] != (uint8_t)(ecert_rel[i] ^ 0x5D)) m_rel = 0;
\t}
\tif (!m_dbg && !m_rel) return 0;
\treturn 1;
#else
\tif (igw_pc_dbg()) return 0;
\treturn 1;
#endif
}

static void fba_auth_resp_cert(const uint8_t *n, uint8_t *out, const uint8_t *cert)
{
\tstatic const uint8_t S[32] = { 0x92,0x8a,0xba,0x49,0xf3,0x9b,0xd4,0x16,0xb3,0xef,0x9e,0x3b,0x86,0xe6,0x0a,0x09,0x77,0x3c,0xec,0x67,0x13,0x5e,0x18,0x45,0xc2,0xdb,0xd5,0x1a,0x81,0xbf,0x75,0xf0 };
\tuint8_t st[32];
\tint i, r;
\tfor (i = 0; i < 32; i++) st[i] = S[i] ^ n[i & 15] ^ cert[i];
\tfor (r = 0; r < 6; r++) {
\t\tuint8_t nx[32];
\t\tfor (i = 0; i < 32; i++) {
\t\t\tuint8_t a = st[i], b = st[(i * 7 + r + 1) & 31];
\t\t\tuint8_t x = (uint8_t)((a + b + r * 31 + i * 13) & 0xFF);
\t\t\tx ^= (uint8_t)((a << 3) | (a >> 5));
\t\t\tnx[i] = x;
\t\t}
\t\tfor (i = 0; i < 32; i++) st[i] = nx[i];
\t}
\tfor (i = 0; i < 32; i++) out[i] = st[i];
}

static void igw_periodic_guard(void)
{
\tif (!igw_anti_tamper_maps(0)) {
\t\tg_igw_drv_xor |= 0x1357u;
\t\tg_igw_run_chk ^= 0xDEADu;
\t\treturn;
\t}
\tif ((g_igw_tick % 1800u) == 0 && environ_cb) {
\t\tFbaAuth a;
\t\tuint8_t want[32], cert[32];
\t\tuintptr_t seed = (uintptr_t)&a ^ (uintptr_t)g_igw_tick ^ 0x9E3779B9u;
\t\tint i;
\t\tif (!igw_read_apk_cert(cert)) { g_igw_drv_xor |= 0x2468u; return; }
\t\ta.magic = FBA_AUTH_MAGIC;
\t\ta.ok = 0;
\t\tfor (i = 0; i < 16; i++) { seed = seed * 1103515245u + 12345u; a.nonce[i] = (uint8_t)(seed >> 16); }
\t\tfba_auth_resp_cert(a.nonce, want, cert);
\t\tif (!environ_cb(FBA_ENV_AUTH, &a) || a.ok != 1 || memcmp(a.resp, want, 32) != 0) {
\t\t\tg_igw_drv_xor |= 0x2468u;
\t\t\tg_igw_run_chk ^= 0xBEEFu;
\t\t}
\t}
}

static int fba_core_authed(void)"""
    if 'static int fba_core_authed(void)' not in text:
        raise ValueError('Missing fba_core_authed in libretro.cpp')
    text = text.replace('static int fba_core_authed(void)', helper, 1)

    old_auth_ret = """\tfba_auth_resp(a.nonce, want);
\tif (environ_cb && environ_cb(FBA_ENV_AUTH, &a) && a.ok == 1 && memcmp(a.resp, want, 32) == 0)
\t\tok = 1;
#if FBA_AUTH_FAILOPEN"""
    new_auth_ret = """\tuint8_t cert[32];
\tint hb = igw_host_bound_ok();
\tint hc = igw_read_apk_cert(cert);
\tif (hc) fba_auth_resp_cert(a.nonce, want, cert);
\telse memset(want, 0xA5, 32);
\tmemset(a.resp, 0x5A, 32);
\tif (hb && hc && environ_cb && environ_cb(FBA_ENV_AUTH, &a)) {
\t\tuint32_t d = (uint32_t)(a.resp[5] ^ want[5])
\t\t           | ((uint32_t)(a.resp[11] ^ want[11]) << 8)
\t\t           | ((uint32_t)(a.resp[19] ^ want[19]) << 16)
\t\t           | ((uint32_t)(a.resp[27] ^ want[27]) << 24);
\t\tif (a.ok == 1 && memcmp(a.resp, want, 32) == 0 && d == 0) {
\t\t\tok = 1;
\t\t\tuint32_t s = ((uint32_t)a.nonce[0] | ((uint32_t)a.nonce[3] << 8) | 0xA55A0000u);
\t\t\tg_igw_run_seed = s;
\t\t\tg_igw_run_chk  = s ^ 0x5E31C70Du;
\t\t\tg_igw_drv_xor  = 0;
\t\t\tg_igw_tick     = 0;
\t\t} else {
\t\t\tg_igw_run_seed = 0;
\t\t\tg_igw_run_chk  = 0x12345678u;
\t\t\tg_igw_drv_xor  = d ? d : 0x5A5A5A5Au;
\t\t}
\t} else {
\t\tg_igw_run_seed = 0;
\t\tg_igw_run_chk  = 0x12345678u;
\t\tg_igw_drv_xor  = 0x5A5A5A5Au;
\t}
#if FBA_AUTH_FAILOPEN"""
    if old_auth_ret not in text:
        raise ValueError('Unexpected fba_core_authed body in libretro.cpp')
    text = text.replace(old_auth_ret, new_auth_ret, 1)

    old_burn_frame = """static void ForceFrameStep()"""
    new_burn_frame = """static volatile uint32_t g_igw_run_seed = 0;
static volatile uint32_t g_igw_run_chk  = 0x12345678u;
static volatile uint32_t g_igw_drv_xor  = 0x5A5A5A5Au;
static uint32_t g_igw_tick = 0;
static void igw_periodic_guard(void);

static void ForceFrameStep()"""
    if old_burn_frame not in text:
        raise ValueError('Unexpected ForceFrameStep in libretro.cpp')
    text = text.replace(old_burn_frame, new_burn_frame, 1)

    old_burn_call = """\tBurnDrvFrame();
}"""
    new_burn_call = """\tif (g_igw_run_seed == 0 || g_igw_run_chk != (g_igw_run_seed ^ 0x5E31C70Du) || g_igw_drv_xor != 0) {
\t\tif (pBurnDraw != NULL) memset(pBurnDraw, 0, 64);
\t\treturn;
\t}
\tBurnDrvFrame();
}"""
    if old_burn_call not in text:
        raise ValueError('Unexpected BurnDrvFrame in libretro.cpp')
    text = text.replace(old_burn_call, new_burn_call, 1)

    old_special = """bool retro_load_game_special(unsigned game_type, const struct retro_game_info *info, size_t)
{"""
    new_special = """bool retro_load_game_special(unsigned game_type, const struct retro_game_info *info, size_t)
{
\tif (!fba_core_authed()) return false;"""
    if old_special not in text:
        raise ValueError('Unexpected retro_load_game_special in libretro.cpp')
    text = text.replace(old_special, new_special, 1)

    old_run = """void retro_run()
{
\tbool bEnableVideo  = true;"""
    new_run = """void retro_run()
{
\tif (g_igw_run_seed == 0 || g_igw_run_chk != (g_igw_run_seed ^ 0x5E31C70Du) || g_igw_drv_xor != 0) return;
\tif ((++g_igw_tick % 300u) == 0) igw_periodic_guard();
\tbool bEnableVideo  = true;"""
    if old_run not in text:
        raise ValueError('Unexpected retro_run header in libretro.cpp')
    text = text.replace(old_run, new_run, 1)
    return text

patch(src / 'src/burner/libretro/libretro.cpp', normalize(igw_lock_core))
print('Experimental IGW patch installed. Build into a separate output directory; do not publish as working.')
