/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Read the ASMSH patterns backwards. Lower case fields vary. */
unsigned short fixed_bits[SH4_ENTRY_LIMIT], op_bits[SH4_ENTRY_LIMIT];
int lis, row;
unsigned char *targets;

char *pattern_at(int i)
{
	int index = sh4_index[i];
	return sh4_table(index >> 12) + (index & 4095);
}

void index_patterns(void)
{
	int i, mask, op;
	char *p;

	if (!sh4_entries)
		sh4_build_index();
	for (i = 0; i < sh4_entries; i++) {
		p = pattern_at(i);
		while (*p++ != ' ')
			;
		mask = 0;
		while (*p != ' ') {
			switch (*p++) {
			case 'n':
				mask |= 0xf00;
				break;
			case 'm':
				mask |= 0xf0;
				break;
			case 'd':
				mask |= 15;
				break;
			case 't':
				mask |= 4095;
				break;
			case 'i':
			case 'g':
			case 'p':
			case 's':
				mask |= 255;
				break;
			}
		}
		op = 0;
		while (*++p != '|')
			op = op * 16 + sh4_digit(*p);
		op_bits[i] = op;
		fixed_bits[i] = ~mask;
	}
}

void hex_word(int pc)
{
	print_number(lis, get16(pc), 4, 16);
}

void column(int pc, int width)
{
	print_to(lis, "\n");
	print_number(lis, ++row, 5, 10);
	print_to(lis, " ");
	print_number(lis, pc, 8, 16);
	print_to(lis, " ");
	if (width)
		hex_word(pc);
	if (width == 4)
		hex_word(pc + 2);
	print_to(lis, "                " + width * 2);
	print_number(lis, row, 5, 10);
	print_to(lis, "     ");
}

void local_name(int pc)
{
	print_to(lis, "L");
	print_number(lis, pc, 4, 16);
}

void reference(int pc)
{
	if (pc >= 0 && pc < code_pos) {
		targets[pc >> 1] |= 1;
		if (lis >= 0)
			local_name(pc);
	} else if (lis >= 0) {
		print_to(lis, "H'");
		print_number(lis, pc, 8, 16);
	}
}

void decode(int pc)
{
	int i, size, c, v, half;
	int w = get16(pc);
	char *name, *p;

	for (i = 0; i < sh4_entries; i++)
		if ((w & fixed_bits[i]) == op_bits[i])
			break;
	if (i == sh4_entries) {
		if (lis >= 0) {
			print_to(lis, ".DATA.W H'");
			hex_word(pc);
		}
		return;
	}
	p = name = pattern_at(i);
	while (*p != ' ')
		p++;
	size = p[-2] != '.' ? 4 : p[-1] == 'W' ? 2 : p[-1] == 'B' ? 1 : 4;
	if (lis >= 0) {
		/* MOV p,n is the short spelling of MOV.L p,n */
		if (op_bits[i] == 0xd000)
			print_to(lis, "MOV.L");
		else
			write(lis, name, p - name);
	}
	p++;
	if (*p == '*')
		return;
	if (lis >= 0)
		print_to(lis, " ");
	while (*p != ' ') {
		c = *p++;
		if (c == 's' || c == 't') {
			half = c == 's' ? 128 : 2048;
			v = (w & (2 * half - 1)) ^ half;
			reference(pc + 4 + 2 * (v - half));
		} else if (c == 'p') {
			if (lis >= 0)
				print_to(lis, "@(");
			reference(((pc + 4) & -size) + size * (w & 255));
			if (lis >= 0)
				print_to(lis, ",PC)");
		} else if (lis >= 0) {
			if (c == 'm' || c == 'n') {
				print_to(lis, "R");
				print_number(lis, (w >> (c == 'n' ? 8 : 4)) & 15, 0, 10);
			} else if (c == 'i') {
				v = w & 255;
				if (v >= 128 && (w >> 12 == 14 || w >> 12 == 7 || w >> 8 == 0x88)) {
					print_to(lis, "-");
					v = 256 - v;
				}
				print_number(lis, v, 0, 10);
			} else if (c == 'd' || c == 'g')
				print_number(lis, size * (w & (c == 'd' ? 15 : 255)), 0, 10);
			else
				write(lis, p - 1, 1);
		}
	}
}

void list_data(int pc, int width)
{
	int i;

	print_to(lis, width == 4 ? ".DATA.L " : ".DATA.W ");
	for (i = 0; i < fixup_count; i++)
		if (fixup_pos[i] == pc) {
			if (fixup_kind[i] == REL_TEXT) {
				reference(fixup_value[i]);
				return;
			}
			if (fixup_kind[i] != REL_SYMBOL)
				break;
			print_to(lis, "_");
			print_to(lis, fixup_symbol[i]->name);
			if (!fixup_value[i])
				return;
			print_to(lis, "+");
			break;
		}
	print_to(lis, "H'");
	hex_word(pc);
	if (width == 4)
		hex_word(pc + 2);
}

void write_listing(char *path)
{
	struct Sym *s;
	int pc, kind, width;

	index_patterns();
	/* Tree space free after compile_unit. One byte per halfword. */
	targets = (unsigned char *)nodes;
	for (pc = 0; pc < code_pos; pc += 2)
		targets[pc >> 1] = 0;
	lis = -1;
	for (pc = 0; pc < fixup_count; pc++)
		if (fixup_kind[pc] == REL_TEXT)
			reference(fixup_value[pc]);
	for (pc = 0; pc < code_pos; pc += width) {
		kind = (kinds[pc >> 3] >> (pc & 6)) & 3;
		width = kind >= DATA_L ? 4 : 2;
		if (kind == INS)
			decode(pc);
	}
	lis = open(path, OUTPUT_FLAGS, 420);
	if (lis < 0)
		compile_error("cannot write listing");
	print_to(lis, "*** SH4CC   SuperH Assembly Listing ***\n\nPROGRAM NAME = ");
	print_to(lis, output_path);
	print_to(lis, "\n");
	column(0, 0);
	print_to(lis, "        .CPU SH4ALDSP");
	column(0, 0);
	print_to(lis, "        .SECTION P,CODE");
	for (s = globals; s; s = s->next)
		if (s->kind == SFUNC && s->defined) {
			targets[s->offset >> 1] |= 2;
			if (!s->is_static) {
				column(0, 0);
				print_to(lis, "        .EXPORT _");
				print_to(lis, s->name);
			}
		}
	for (pc = 0; pc < code_pos; pc += width) {
		if (targets[pc >> 1] & 2)
			for (s = globals; s; s = s->next)
				if (s->kind == SFUNC && s->defined && s->offset == pc) {
					column(pc, 0);
					print_to(lis, "_");
					print_to(lis, s->name);
					print_to(lis, ":");
				}
		if (targets[pc >> 1] & 1) {
			column(pc, 0);
			local_name(pc);
			print_to(lis, ":");
		}
		kind = (kinds[pc >> 3] >> (pc & 6)) & 3;
		width = kind >= DATA_L ? 4 : 2;
		column(pc, width);
		print_to(lis, "        ");
		if (kind == INS)
			decode(pc);
		else
			list_data(pc, width);
	}
	print_to(lis, "\n");
	close(lis);
}
