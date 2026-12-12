/* IGW-specific instruction semantics. Inert unless the dedicated driver enables it.
 * Included by m68kcpu.c after its normal declarations. Never changes shared tables.
 */
static const unsigned short *igw_dispatch = NULL;

void m68k_set_igw_dispatch(const unsigned short *table)
{
	igw_dispatch = table;
}

static int igw_condition(unsigned int cc)
{
	switch (cc) {
		case 0: case 1: return 1;
		case 2: return COND_HI(); case 3: return COND_LS();
		case 4: return COND_CC(); case 5: return COND_CS();
		case 6: return COND_NE(); case 7: return COND_EQ();
		case 8: return COND_VC(); case 9: return COND_VS();
		case 10: return COND_PL(); case 11: return COND_MI();
		case 12: return COND_GE(); case 13: return COND_LT();
		case 14: return COND_GT(); default: return COND_LE();
	}
}

static int m68ki_igw_execute(void)
{
	unsigned int kind, op, target;
	static const unsigned short canonical[] = {
		0x4e71, 0x13fc, 0, 0x4eb9, 0x4878, 0x4879, 0x4e75, 0x6700,
		0, 0, 0x4eb9, 0x4a39, 0x4ab9, 0x4239
	};
	if (!igw_dispatch || REG_PPC < 0x100000 || REG_PPC > 0x7fffff) return 0;
	kind = igw_dispatch[REG_IR & 0xffff];
	if (!kind) return 0;
	if (kind >= 419 && kind <= 434) {
		unsigned int cc = kind - 419;
		int displacement = (signed char)(REG_IR & 0xfe);
		REG_IR &= 0xfffe;
		USE_CYCLES(CYC_INSTRUCTION[0x6011 + (cc << 8)]);
		if (igw_condition(cc)) {
			if (cc == 1) m68ki_push_32(REG_PC);
			m68ki_branch_8(displacement);
		} else {
			USE_CYCLES(CYC_BCC_NOTAKE_B);
		}
		return 1;
	}
	if (kind == 407) {
		target = m68ki_read_imm_32() ^ 0x83838383;
		m68ki_jump(target);
		USE_CYCLES(CYC_INSTRUCTION[0x4ef9]);
		return 1;
	}
	if (kind == 413) {
		/* Dedicated driver is a 68000, not a later CPU with long branches. */
		USE_CYCLES(CYC_INSTRUCTION[0x67ff]);
		if (COND_EQ()) m68ki_branch_8((signed char)REG_IR);
		else USE_CYCLES(CYC_BCC_NOTAKE_B);
		return 1;
	}
	if (kind == 414) {
		(void)m68ki_read_imm_32();
		REG_D[0] = 1;
		USE_CYCLES(CYC_INSTRUCTION[0xe2c0]);
		return 1;
	}
	if (kind < 405 || kind > 418) return 0;
	op = canonical[kind - 405];
	if (!op) return 0;
	REG_IR = op;
	m68ki_instruction_jump_table[op]();
	USE_CYCLES(CYC_INSTRUCTION[op]);
	return 1;
}
