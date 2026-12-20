/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* ASMSH   Labels first. Reread source for each output section. */

#include "../rt/host.h"
#include "../rt/rsp.h"

#include "sh4enc.c"
#include "elf.c"

#define LINE_MAX_LENGTH 128
#define SYMBOL_LIMIT    256
#define NAME_POOL       3072
#define SECTION_LIMIT   4
enum { EXPORTED = 1, IMPORTED = 2 };

char name_pool[NAME_POOL];
int name_used;
short symbol_name[SYMBOL_LIMIT];
int symbol_value[SYMBOL_LIMIT];
int symbol_count;
char symbol_place[SYMBOL_LIMIT];
char symbol_kind[SYMBOL_LIMIT]; /* section (-1 undefined), flags */
short section_name[SECTION_LIMIT];
int section_pc[SECTION_LIMIT];
int section_align[SECTION_LIMIT];
int section_relocations[SECTION_LIMIT];
char section_code[SECTION_LIMIT];
char section_filled[SECTION_LIMIT];
int section_count, current_section, object_mode;
/* Section for this pass (-1 for all) */
int wanted_section, writing_relocations, output_open;
char line_buffer[LINE_MAX_LENGTH];
char input_buffer[256];
int input_fd, input_length, input_position, pass, pc;
int line_number, errors, listing, base_address;
char *source_name;

/* Save the original line before splitting off labels and operands. */
char list_text[LINE_MAX_LENGTH];
int list_pc, list_bytes, list_row;

void list_address(void)
{
	print_number(1, ++list_row, 5, 10);
	print_to(1, " ");
	print_number(1, list_pc, 8, 16);
	print_to(1, " ");
}

void list_line(void)
{
	if (!list_bytes)
		list_address();
	print_to(1, "                " + 2 * list_bytes);
	print_number(1, line_number, 5, 10);
	print_to(1, "     ");
	print_to(1, list_text);
	print_to(1, "\n");
	list_text[0] = 0;
	list_pc += list_bytes;
	list_bytes = 0;
}

void report(char *message)
{
	errors++;
	print_to(diag_fd, source_name);
	print_to(diag_fd, "(");
	print_number(2, line_number, 0, 10);
	print_to(diag_fd, ") : 300 (E) ");
	print_to(diag_fd, message);
	print_to(diag_fd, "\n");
}

int find_symbol(char *name)
{
	int i;

	for (i = 0; i < symbol_count; i++)
		if (string_equal(name_pool + symbol_name[i], name))
			return i;
	return -1;
}

int keep_name(char *name)
{
	int length = string_length(name);
	int start = name_used;
	int i;

	if (name_used + length + 1 > NAME_POOL) {
		report("too many names");
		return 0;
	}
	for (i = 0; i <= length; i++)
		name_pool[name_used++] = name[i];
	return start;
}

/* finds or creates an undefined symbol */
int add_symbol(char *name)
{
	int i = find_symbol(name);

	if (i >= 0)
		return i;
	if (symbol_count >= SYMBOL_LIMIT) {
		report("too many symbols");
		return 0;
	}
	symbol_name[symbol_count] = keep_name(name);
	symbol_value[symbol_count] = 0;
	symbol_place[symbol_count] = -1;
	symbol_kind[symbol_count] = 0;
	return symbol_count++;
}

void define_symbol(char *name)
{
	int i = add_symbol(name);

	if (symbol_place[i] >= 0 || (symbol_kind[i] & IMPORTED)) {
		report("symbol defined twice");
		return;
	}
	symbol_place[i] = current_section;
	symbol_value[i] = pc;
}

/* First pass, forward refs stand for the current PC */
int sh4_label(char *name)
{
	int i = find_symbol(name);
	int value;

	if (i >= 0 && symbol_place[i] >= 0)
		return symbol_place[i] == current_section ? symbol_value[i] : -1;
	if (pass == 1 && !sh4_number(name, &value))
		return pc + 4;
	return -1;
}

int writing(void)
{
	return pass == 2 && output_open && !writing_relocations &&
	       (wanted_section < 0 || wanted_section == current_section);
}

void output_byte(int b)
{
	if (pass == 2 && listing) {
		if (list_bytes == 4)
			list_line();
		if (!list_bytes)
			list_address();
		print_number(1, b & 255, 2, 16);
		list_bytes++;
	}
	if (pass == 1)
		section_filled[current_section] = 1;
	if (writing())
		elf_byte(b);
}

void emit_word(int word)
{
	output_byte((word >> 8) & 255);
	output_byte(word & 255);
	pc += 2;
}

/* ELF index of an imported or exported symbol; section symbols come first */
int elf_index(int symbol)
{
	int i;
	int index = 1 + section_count;

	for (i = 0; i < symbol; i++)
		if (symbol_kind[i])
			index++;
	return index;
}

/* a number, label or import, optionally followed by +N or -N */
int data_value(char *field, int size)
{
	int value;
	int addend = 0;
	int i;
	int sign = 0;
	char saved;

	if (sh4_number(field, &value) && find_symbol(field) < 0)
		return value;
	for (i = 1; field[i] && field[i] != '+' && field[i] != '-'; i++)
		;
	if (field[i]) {
		sign = field[i];
		if (!sh4_number(field + i + 1, &addend)) {
			if (pass == 2)
				report("bad value");
			return 0;
		}
		if (sign == '-')
			addend = -addend;
		field[i] = 0;
	}
	i = find_symbol(field);
	if (i < 0 || (symbol_place[i] < 0 && !(symbol_kind[i] & IMPORTED))) {
		if (pass == 2 || (object_mode && size != 4))
			report("undefined symbol");
		/* a forward reference still needs its relocation counted */
		if (pass == 1 && object_mode && size == 4)
			section_relocations[current_section]++;
		return 0;
	}
	if (!object_mode) {
		if (symbol_kind[i] & IMPORTED) {
			report("imports need -object");
			return 0;
		}
		return symbol_value[i] + base_address + addend;
	}
	if (size != 4) {
		report("an address needs .DATA.L");
		return 0;
	}
	if (pc & 3)
		report("relocated .DATA.L must be 4-byte aligned");
	if (pass == 1)
		section_relocations[current_section]++;
	if (pass == 2 && writing_relocations && wanted_section == current_section)
		elf_rela(pc, symbol_place[i] < 0 ? elf_index(i) : 1 + symbol_place[i],
		         R_SH_DIR32, 0);
	return (symbol_place[i] < 0 ? 0 : symbol_value[i]) + addend;
}

/* .DATA.B/.W/.L and friends: comma separated values */
void data_directive(char *s, int size)
{
	char field[64];
	int value, i;

	while (*s) {
		while (*s == ' ' || *s == '\t' || *s == ',' || *s == '\r')
			s++;
		if (!*s)
			break;
		for (i = 0;
		     *s && *s != ',' && *s != ' ' && *s != '\t' && *s != '\r' && i < 63; s++)
			field[i++] = *s;
		field[i] = 0;
		value = data_value(field, size);
		if (size == 4) {
			emit_word((value >> 16) & 65535);
			emit_word(value & 65535);
		} else if (size == 2)
			emit_word(value & 65535);
		else {
			output_byte(value & 255);
			pc++;
		}
	}
	/* bytes are padded to a whole word */
	if (pc & 1) {
		output_byte(0);
		pc++;
	}
}

/* .SECTION name[,CODE|DATA][,ALIGN=n] */
void select_section(char *s)
{
	char name[32];
	char word[32];
	int i, n, value;
	int code = 0;
	int align = 4;
	int kind_given = 0;

	if (!object_mode)
		return;
	for (n = 0; *s && *s != ',' && *s != ' ' && *s != '\t' && *s != '\r' && n < 31;
	     s++)
		name[n++] = *s;
	name[n] = 0;
	while (*s) {
		while (*s == ' ' || *s == '\t' || *s == ',' || *s == '\r')
			s++;
		for (n = 0;
		     *s && *s != ',' && *s != ' ' && *s != '\t' && *s != '\r' && n < 31; s++)
			word[n++] = sh4_upper(*s);
		word[n] = 0;
		if (!n)
			break;
		if (string_equal(word, "CODE")) {
			code = 1;
			kind_given = 1;
		} else if (string_equal(word, "DATA") || string_equal(word, "STACK") ||
		           string_equal(word, "COMMON"))
			kind_given = 1;
		else if (word[0] == 'A' && word[5] == '=' && sh4_number(word + 6, &value))
			align = value;
	}
	section_pc[current_section] = pc;
	for (i = 0; i < section_count; i++)
		if (string_equal(name_pool + section_name[i], name))
			break;
	if (i == section_count) {
		/* the implicit section is taken over while nothing was put in it */
		if (section_count == 1 && !pc && !section_filled[0] && section_name[0] == 0 &&
		    pass == 1)
			i = 0;
		else if (section_count < SECTION_LIMIT)
			section_count++;
		else {
			report("too many sections");
			return;
		}
		section_name[i] = keep_name(name);
		section_pc[i] = 0;
		section_align[i] = 4;
		section_code[i] = kind_given ? code : string_equal(name, "P");
		section_relocations[i] = 0;
		section_filled[i] = 0;
	}
	if (align > section_align[i])
		section_align[i] = align;
	current_section = i;
	pc = section_pc[i];
}

void declare(char *s, int kind)
{
	char name[64];
	int n, i;

	while (*s) {
		while (*s == ' ' || *s == '\t' || *s == ',' || *s == '\r')
			s++;
		for (n = 0;
		     *s && *s != ',' && *s != ' ' && *s != '\t' && *s != '\r' && n < 63; s++)
			name[n++] = *s;
		name[n] = 0;
		if (!n)
			break;
		if (pass == 1) {
			i = add_symbol(name);
			if (kind == IMPORTED && symbol_place[i] >= 0)
				report("imported symbol is also defined");
			symbol_kind[i] = symbol_kind[i] | kind;
		}
	}
}

int directive(char *s)
{
	char name[16];
	int i, value, size;

	for (i = 0; s[i] && s[i] != ' ' && s[i] != '\t' && s[i] != '\r' && i < 15; i++)
		name[i] = sh4_upper(s[i]);
	name[i] = 0;
	s += i;
	while (*s == ' ' || *s == '\t')
		s++;
	for (i = string_length(s);
	     i && (s[i - 1] == ' ' || s[i - 1] == '\t' || s[i - 1] == '\r'); i--)
		s[i - 1] = 0;
	if (string_equal(name, ".DATA.W") || string_equal(name, ".WORD"))
		data_directive(s, 2);
	else if (string_equal(name, ".DATA.L") || string_equal(name, ".LONG"))
		data_directive(s, 4);
	else if (string_equal(name, ".DATA.B") || string_equal(name, ".BYTE"))
		data_directive(s, 1);
	else if (string_equal(name, ".RES.B") || string_equal(name, ".RES.W") ||
	         string_equal(name, ".RES.L")) {
		size = name[5] == 'B' ? 1 : name[5] == 'W' ? 2 : 4;
		if (!sh4_number(s, &value) || value < 0)
			report("bad count");
		else {
			value *= size;
			/* reserved space is zero; it only fills a section that also has data */
			for (i = 0; i < value; i++) {
				if (writing())
					elf_byte(0);
				pc++;
			}
			if (pc & 1) {
				if (writing())
					elf_byte(0);
				pc++;
			}
		}
	} else if (string_equal(name, ".ALIGN")) {
		if (!sh4_number(s, &value) || value < 2 || (value & (value - 1)))
			report("bad alignment");
		else {
			if (object_mode && value > section_align[current_section])
				section_align[current_section] = value;
			while (pc & (value - 1)) {
				if (section_code[current_section] || !object_mode)
					emit_word(0x0009);
				else {
					if (writing())
						elf_half(0);
					pc += 2;
				}
			}
		}
	} else if (string_equal(name, ".SECTION"))
		select_section(s);
	else if (string_equal(name, ".EXPORT") || string_equal(name, ".GLOBAL"))
		declare(s, EXPORTED);
	else if (string_equal(name, ".IMPORT") || string_equal(name, ".EXTERN"))
		declare(s, IMPORTED);
	else if (string_equal(name, ".END"))
		return 1;
	/* .CPU and friends do not change the output */
	return 0;
}

/* Stop at .END */
int assemble_line(void)
{
	char *s = line_buffer;
	char *p;
	int words[2];
	int n, i;

	for (p = s; *p; p++)
		if (*p == ';' || *p == '!') {
			*p = 0;
			break;
		}
	while (*s == ' ' || *s == '\t')
		s++;
	if (*s == '#' || *s == '/')
		return 0;
	for (p = s; *p && *p != ':' && *p != ' ' && *p != '\t'; p++)
		;
	if (*p == ':') {
		*p = 0;
		if (pass == 1)
			define_symbol(s);
		s = p + 1;
		while (*s == ' ' || *s == '\t')
			s++;
	}
	while (*s == '\r')
		s++;
	if (!*s)
		return 0;
	if (*s == '.')
		return directive(s);
	n = sh4_encode(s, pc, words);
	if (n < 0) {
		if (pass == 2)
			report(sh4_error_number == 1   ? "branch out of range"
			       : sh4_error_number == 2 ? "literal out of range"
			                               : "unsupported instruction");
		n = 1;
		words[0] = 0x0009;
	}
	for (i = 0; i < n; i++)
		emit_word(words[i]);
	return 0;
}

int read_line(void)
{
	int n = 0;
	int c;
	int seen = 0;

	for (;;) {
		if (input_position == input_length) {
			input_length = read(input_fd, input_buffer, 256);
			input_position = 0;
			if (input_length <= 0) {
				input_length = 0;
				break;
			}
		}
		c = input_buffer[input_position++];
		seen = 1;
		if (c == '\n')
			break;
		if (n < LINE_MAX_LENGTH - 1)
			line_buffer[n++] = c;
		else if (c != ' ' && c != '\r' && pass == 2 && n == LINE_MAX_LENGTH - 1) {
			n++;
			report("line too long");
		}
	}
	if (n > LINE_MAX_LENGTH - 1)
		n = LINE_MAX_LENGTH - 1;
	line_buffer[n] = 0;
	return seen;
}

void run_pass(int number)
{
	int i, done, section;

	pass = number;
	line_number = 0;
	input_length = 0;
	input_position = 0;
	current_section = 0;
	pc = 0;
	for (i = 0; i < section_count; i++)
		section_pc[i] = 0;
	input_fd = open(source_name, 0, 0);
	if (input_fd < 0) {
		report("cannot open source");
		return;
	}
	while (read_line()) {
		line_number++;
		section = current_section;
		if (listing && pass == 2) {
			list_pc = pc;
			for (i = 0; line_buffer[i] && line_buffer[i] != '\r'; i++)
				list_text[i] = line_buffer[i];
			list_text[i] = 0;
		}
		done = assemble_line();
		if (listing && pass == 2) {
			if (section != current_section)
				list_pc = pc;
			list_line();
		}
		if (done)
			break;
	}
	/* Later section and relocation passes repeat the same source. */
	if (pass == 2)
		listing = 0;
	close(input_fd);
	section_pc[current_section] = pc;
}

int round_up(int v, int a)
{
	return (v + a - 1) & ~(a - 1);
}

int name_length(int i)
{
	return string_length(name_pool + section_name[i]);
}

void write_object(char *path)
{
	int size[SECTION_LIMIT];
	int offset[SECTION_LIMIT];
	int rela[SECTION_LIMIT];
	int names[SECTION_LIMIT];
	int i, at, symbols, globals, symtab;
	int strtab, strings, shstr, shnames, shoff;
	int count, name, symbol_section_number;
	int relocation_sections = 0;

	globals = 0;
	strings = 1;
	for (i = 0; i < symbol_count; i++)
		if (symbol_kind[i]) {
			if ((symbol_kind[i] & EXPORTED) && !(symbol_kind[i] & IMPORTED) &&
			    symbol_place[i] < 0) {
				print_to(diag_fd, name_pool + symbol_name[i]);
				print_to(diag_fd, ": exported but not defined\n");
				errors++;
			}
			globals++;
			strings += string_length(name_pool + symbol_name[i]) + 1;
		}
	if (errors)
		return;
	symbols = 1 + section_count + globals;
	for (i = 0; i < section_count; i++)
		size[i] = section_pc[i];
	at = 52;
	for (i = 0; i < section_count; i++) {
		at = round_up(at, 4);
		offset[i] = at;
		if (section_filled[i])
			at += size[i];
	}
	at = round_up(at, 4);
	for (i = 0; i < section_count; i++)
		if (section_relocations[i]) {
			rela[i] = at;
			at += 12 * section_relocations[i];
			relocation_sections++;
		}
	symtab = at;
	strtab = symtab + 16 * symbols;
	shstr = strtab + strings;
	/* names: each section, ".rela" + name where needed, then the three tables */
	shnames = 1;
	for (i = 0; i < section_count; i++) {
		names[i] = shnames;
		shnames +=
		    name_length(i) + 1 + (section_relocations[i] ? name_length(i) + 6 : 0);
	}
	shoff = round_up(shstr + shnames + 26, 4);
	count = 1 + section_count + relocation_sections + 3;
	if (!elf_open(path)) {
		print_to(diag_fd, "cannot write output\n");
		errors++;
		return;
	}
	output_open = 1;
	elf_header(ELF_REL, 0, 0, 0, shoff, count, count - 1);
	for (i = 0; i < section_count; i++)
		if (section_filled[i]) {
			elf_pad(offset[i]);
			wanted_section = i;
			writing_relocations = 0;
			run_pass(2);
		}
	elf_pad(round_up(elf_position, 4));
	for (i = 0; i < section_count; i++)
		if (section_relocations[i]) {
			wanted_section = i;
			writing_relocations = 1;
			run_pass(2);
		}
	elf_pad(symtab);
	elf_symbol(0, 0, 0, 0, 0);
	for (i = 0; i < section_count; i++)
		elf_symbol(0, 0, 0, 3, 1 + i);
	name = 1;
	for (i = 0; i < symbol_count; i++)
		if (symbol_kind[i]) {
			symbol_section_number = symbol_place[i] < 0 ? 0 : 1 + symbol_place[i];
			elf_symbol(name, symbol_section_number ? symbol_value[i] : 0, 0, 16,
			           symbol_section_number);
			name += string_length(name_pool + symbol_name[i]) + 1;
		}
	elf_byte(0);
	for (i = 0; i < symbol_count; i++)
		if (symbol_kind[i])
			elf_bytes(name_pool + symbol_name[i],
			          string_length(name_pool + symbol_name[i]) + 1);
	elf_byte(0);
	for (i = 0; i < section_count; i++) {
		elf_bytes(name_pool + section_name[i], name_length(i) + 1);
		if (section_relocations[i]) {
			elf_bytes(".rela", 5);
			elf_bytes(name_pool + section_name[i], name_length(i) + 1);
		}
	}
	elf_bytes(".symtab\0.strtab\0.shstrtab", 26);
	elf_pad(shoff);
	elf_section(0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
	for (i = 0; i < section_count; i++)
		elf_section(names[i], section_filled[i] ? SHT_PROGBITS : SHT_NOBITS,
		            section_code[i] ? SHF_ALLOC | SHF_EXECINSTR
		                            : SHF_ALLOC | SHF_WRITE,
		            0, offset[i], size[i], 0, 0, section_align[i], 0);
	for (i = 0; i < section_count; i++)
		if (section_relocations[i])
			elf_section(names[i] + name_length(i) + 1, SHT_RELA, SHF_INFO_LINK, 0,
			            rela[i], 12 * section_relocations[i], count - 3, 1 + i, 4,
			            12);
	elf_section(shnames, SHT_SYMTAB, 0, 0, symtab, 16 * symbols, count - 2,
	            1 + section_count, 4, 16);
	elf_section(shnames + 8, SHT_STRTAB, 0, 0, strtab, strings, 0, 0, 1, 0);
	elf_section(shnames + 16, SHT_STRTAB, 0, 0, shstr, shnames + 26, 0, 0, 1, 0);
	if (!elf_close()) {
		print_to(diag_fd, "write failed\n");
		errors++;
	}
}

void reset_tables(void)
{
	name_used = 1;
	name_pool[0] = 0;
	symbol_count = 0;
	section_count = 1;
	section_name[0] = 0;
	section_align[0] = 4;
	section_code[0] = 1;
	section_relocations[0] = 0;
	section_filled[0] = 0;
	section_pc[0] = 0;
}

static int write_flat(char *output)
{
	if (output) {
		if (!elf_open(output)) {
			print_to(diag_fd, "cannot write output\n");
			return 1;
		}
		output_open = 1;
	}
	wanted_section = -1;
	run_pass(2);
	if (output_open && !elf_close())
		report("write failed");
	return errors ? 1 : 0;
}

static int tool_main(int argc, char **argv)
{
	int i;
	char *output = 0;
	char *object = 0;
	int value;

	for (i = 1; i < argc; i++) {
		if (string_equal(argv[i], "-o") && i + 1 < argc)
			output = argv[++i];
		else if (string_equal(argv[i], "-object") && i + 1 < argc)
			object = argv[++i];
		else if (string_equal(argv[i], "-list"))
			listing = 1;
		else if (string_equal(argv[i], "-base") && i + 1 < argc) {
			if (sh4_number(argv[++i], &value))
				base_address = value;
		} else
			source_name = argv[i];
	}
	if (!source_name || (output && object)) {
		print_to(
		    diag_fd,
		    "usage: asmsh_lite [-list] [-base address] input.src [-o flat.bin | -object "
		    "out.obj]\n");
		return 2;
	}

	object_mode = object != 0;
	reset_tables();
	run_pass(1);
	if (errors)
		return 1;

	if (object_mode && section_name[0] == 0)
		section_name[0] = keep_name("P");
	if (listing) {
		print_to(1,
		         "*** ASMSH Lite   SuperH Assembly Listing ***\n\nPROGRAM NAME = ");
		print_to(1, source_name);
		print_to(1, "\n\n");
	}
	if (object_mode)
		write_object(object);
	else
		return write_flat(output);
	return errors ? 1 : 0;
}
