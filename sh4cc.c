/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* C to SH4. One function at a time. */

#include "rt/host.h"
#include "rt/rsp.h"

#include "src/common.h"
#include "rt/softfp.c"

/* Front end */
#include "src/lexer.c"
#include "src/types.c"
#include "src/expr.c"
#include "src/int64.c"
#include "src/decl.c"

/* Code generator */
#include "asm/sh4enc.c"
#include "src/encode.c"
#include "src/irgen.c"
#include "src/regalloc.c"
#include "src/optimize.c"
#include "src/obfusc.c"
#include "src/select.c"

/* Object writer */
#include "asm/elf.c"
#include "src/output.c"

/* Map and listing */
void write_map(void)
{
	struct Sym *s;

	for (s = globals; s; s = s->next)
		if (s->kind == SFUNC && s->defined) {
			print_number(1, s->offset, 8, 16);
			print_to(1, " ");
			print_to(1, s->name);
			print_to(1, "\n");
		}
	print_to(2, "text ");
	print_number(2, code_pos, 0, 10);
	print_to(2, " rodata ");
	print_number(2, string_size, 0, 10);
	print_to(2, " data ");
	print_number(2, data_size, 0, 10);
	print_to(2, " bss ");
	print_number(2, bss_size, 0, 10);
	print_to(2, " bytes\n");
}

#include "src/list.c"

int number_text(char *out, int value)
{
	int n = value > 9 ? number_text(out, value / 10) : 0;

	out[n] = '0' + value % 10;
	return n + 1;
}

/* -P: the text after macros and #include, for sh4cpp */
void write_preprocessed(char *path)
{
	int fd = open(path, OUTPUT_FLAGS, 0644);
	int at = 0, out_line = 0, pack = 8;
	char *name = 0, *s;
	char *buffer = code; /* free as nothing is compiled */

	if (fd < 0)
		compile_error("cannot write the output");
	keep_spelling = 1;
	for (next_token(); token_kind != KEOF; next_token()) {
		if (at > CODE_MAX - TOKEN_MAX - 600) {
			write(fd, buffer, at);
			at = 0;
		}
		if (pack != pack_align || *pragma_text) {
			for (s = pack != pack_align ? "\n#p " : "\n"; *s; s++)
				buffer[at++] = *s;
			if (pack != pack_align)
				buffer[at++] = '0' + (pack = pack_align), buffer[at++] = '\n';
			for (s = pragma_text; *s; s++)
				buffer[at++] = *s;
			*pragma_text = 0;
			name = 0;
		}
		if (file_name != name || line != out_line) {
			buffer[at++] = '\n';
			if (file_name != name || line < out_line || line > out_line + 6) {
				s = "#line ";
				while (*s)
					buffer[at++] = *s++;
				at += number_text(buffer + at, line);
				buffer[at++] = ' ';
				buffer[at++] = '"';
				for (s = file_name; *s; s++)
					buffer[at++] = *s;
				buffer[at++] = '"';
				buffer[at++] = '\n';
			} else
				for (; out_line < line - 1; out_line++)
					buffer[at++] = '\n';
			name = file_name;
			out_line = line;
		} else
			buffer[at++] = ' ';
		if (token_kind == KSTR) /* __FILE__ or #x */
			buffer[at++] = '"';
		for (s = token_text; *s; s++) {
			if (token_kind == KSTR && *s == '\\')
				buffer[at++] = '\\';
			buffer[at++] = *s;
		}
		if (token_kind == KSTR)
			buffer[at++] = '"';
		if (token_kind == KNUM) /* __LINE__ */
			at += number_text(buffer + at, token_value);
	}
	buffer[at++] = '\n';
	write(fd, buffer, at);
	close(fd);
}

static int tool_main(int argc, char **argv)
{
	int i;
	char *input = 0;
	char *output = 0;
	char *arg;
	char *listing = 0;
	int map = 0, only_preprocess = 0;

	init_types();
	init_lexer();
#ifdef __SH4CC__
	include_dirs[include_dir_count++] = "\\TC\\INCLUDE";
#endif
	for (i = 1; i < argc; i++) {
		arg = argv[i];
		if (string_equal(arg, "-o") && i + 1 < argc)
			output = argv[++i];
		else if (string_equal(arg, "-map"))
			map = 1;
		else if (string_equal(arg, "-P"))
			only_preprocess = 1;
		else if (string_equal(arg, "-abi") && i + 1 < argc) {
			abi_now = abi_before = abi_of_name(argv[++i]);
			if (abi_now < 0)
				compile_error("-abi wants gcc, shc or ms");
		}
		else if (arg[0] == '-' && arg[1] == 'D') {
			/* -Dname or -Dname=value */
			char *spec = arg[2] ? arg + 2 : argv[++i];
			int n = 0;
			while (spec[n] && spec[n] != '=')
				n++;
			define_macro(
			    intern_string(spec, n),
			    spec[n] ? intern_string(spec + n + 1, string_length(spec + n + 1))
				        : "1");
		} else if (string_equal(arg, "-list") && i + 1 < argc)
			listing = argv[++i];
		else if (arg[0] == '-' && arg[1] == 'I') {
			if (include_dir_count >= 16)
				compile_error("too many -I options");
			include_dirs[include_dir_count++] = arg[2] ? arg + 2 : argv[++i];
#ifndef SH4CC_POCKET
		} else if (arg[0] == '-' && arg[1] == 'o' && arg[2] == 'b' && arg[3] == 'f') {
			int used;
			obf_option(arg, i + 1 < argc ? argv[i + 1] : 0, &used);
			i += used;
#endif
		} else if (arg[0] == '-' && arg[1] != 'c') {
			error_detail(arg);
			compile_error(": unknown option");
		} else if (arg[0] != '-')
			input = arg;
	}
	if (!input || !output) {
		print_text(
		    "usage: sh4cc [-I dir] [-D name] [-abi gcc|shc|ms] [-map] [-list file.lis] [-P] input.c -o output.obj\n");
#ifndef SH4CC_POCKET
		print_text(
		    "  protect: [-obf1..4 | -obf-{subst,opaque,sat,dsp,mba,shuffle,flatten}] [-obf-dsp-rate N] [-obf-dsp-level 1..3]\n"
		    "           [-obf-vm func] [-obf-gate] [-obf-smc func] [-obf-seed N]\n");
#endif
		return 2;
	}
	output_path = output;
	if (!open_source(input)) {
		print_text("cannot open ");
		print_text(input);
		print_text("\n");
		return 1;
	}

	if (only_preprocess) {
		write_preprocessed(output);
		return 0;
	}
	want_listing = listing != 0;
#ifndef SH4CC_POCKET
	obf_begin();
#endif
	compile_unit();
	write_object(output);

	if (listing)
		write_listing(listing);
	if (map)
		write_map();
	return 0;
}
