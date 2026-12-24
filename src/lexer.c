/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Input stack, macro expansion and tokens */

char *cursor, *file_name;
int line;
struct Input inputs[INPUT_MAX];
int input_depth, macro_depth, token_kind, token_value, token_unsigned;
int token_float; /* IEEE bits in token_value */
int token_long, token_high; /* a 64-bit number and its high word */
int token_wide; /* L"text" */
char token_text[TOKEN_MAX];
int token_length;
char *macro_name[MACRO_MAX];
char *macro_body[MACRO_MAX];
char *macro_params[MACRO_MAX]; /* Comma list or null for plain macro */
char expand_arena[EXPAND_MAX];
int expand_used;
int next_mark = -1;
int macro_count;
char *include_dirs[16];
int include_dir_count;
short macro_next[MACRO_MAX]; /* macros with the same hash, plus 1 */
short macro_bucket[HASH_MAX];
int token_key;     /* which keyword an identifier is, or 0 */
char *refill_at;   /* no need to look at the file before the cursor gets here */
char is_word[256]; /* letters, digits, _ */

/* Keywords in the order that skip_qualifiers() and starts_type() want */
enum {
	KEY_NONE,
	KEY_IGNORED = 21,
	KEY_STATIC,
	KEY_EXTERN,
	KEY_VOLATILE,
	KEY_ATTRIBUTE,
	KEY_DECLSPEC,
	KEY_TYPE = 40
};
char *keywords[] = {
    "const",    "signed",    "inline",   "register",      "far",
    "near",     "huge",      "cdecl",    "pascal",        "_far",
    "_near",    "_cdecl",    "_pascal",  "__far",         "__near",
    "__cdecl",  "_export",   "_huge",    "_stdcall",      "__stdcall",
    "__inline", "static",    "extern",   "volatile",      "__attribute__",
    "__declspec", "__int64", "int",     "char",     "void",          "short",
    "long",     "unsigned",  "struct",   "union",         "enum",
    "typedef",  "float",     "double",   "__auto_type", "if",            "else",
    "while",    "for",       "do",       "return",        "break",
    "continue", "switch",    "case",     "default",       "goto",
    "sizeof",   0};
char keyword_next[64];
char keyword_bucket[HASH_MAX];

void print_text(char *s)
{
	write(diag_fd, s, string_length(s));
}

/* text that belongs after "sh4cc: file:line: " (a name, an expected token) */
char error_text[200];
int error_length;
void error_detail(char *s)
{
	while (*s && error_length < 190)
		error_text[error_length++] = *s++;
	error_text[error_length] = 0;
}

/* No token consumed? Stop before looping on bad input */
int token_serial;
void compile_error(char *message);
void need_progress(int *mark)
{
	if (*mark == token_serial) {
		if (token_kind == KEOF)
			compile_error("unexpected end of file (missing } or ; ?)");
		compile_error(
		    "syntax not supported here (C++ source needs sh4cpp, or the file is damaged)");
	}
	*mark = token_serial;
}

void compile_error(char *message)
{
	char digits[12];
	int i = 11;
	int n = line;

	digits[i] = 0;
	do {
		digits[--i] = '0' + n % 10;
		n /= 10;
	} while (n);
	print_text("sh4cc: ");
	if (file_name)
		print_text(file_name);
	print_text(":");
	print_text(digits + i);
	print_text(": ");
	print_text(error_text);
	print_text(message);
	print_text("\n");
	exit(1);
}

char *intern_string(char *text, int length)
{
	char *copy = pool + pool_used;
	int i;

	if (pool_used + local_pool + length + 1 >= POOL_MAX)
		compile_error("name pool full");
	for (i = 0; i < length; i++)
		pool[pool_used++] = text[i];
	pool[pool_used++] = 0;
	return copy;
}

/* a copy that is released with the current function */
char *intern_local(char *text, int length)
{
	char *copy;
	int i;

	if (!in_function)
		return intern_string(text, length);
	if (pool_used + local_pool + length + 1 >= POOL_MAX)
		compile_error("name pool full");
	local_pool += length + 1;
	copy = pool + POOL_MAX - local_pool;
	for (i = 0; i < length; i++)
		copy[i] = text[i];
	copy[length] = 0;
	return copy;
}

/* One input window per open file */
int file_fd[FILE_DEPTH];
int file_base[FILE_DEPTH];
int file_end[FILE_DEPTH];
int file_depth;
void push_input(char *text, int is_file)
{
	if (input_depth >= INPUT_MAX)
		compile_error("includes or macros nested too deeply");
	inputs[input_depth].resume = cursor;
	inputs[input_depth].file_name = file_name;
	inputs[input_depth].line = line;
	inputs[input_depth].is_file = is_file;
	inputs[input_depth].body = text;
	inputs[input_depth].expand_mark = next_mark >= 0 ? next_mark : expand_used;
	next_mark = -1;
	refill_at = 0;
	input_depth++;
	cursor = text;
	if (!is_file)
		macro_depth++;
}

void pop_input(void)
{
	input_depth--;
	refill_at = 0;
	cursor = inputs[input_depth].resume;
	if (inputs[input_depth].is_file) {
		line = inputs[input_depth].line;
		file_name = inputs[input_depth].file_name;
		file_depth--;
		if (file_fd[file_depth] >= 0) {
			close(file_fd[file_depth]);
			source_used = file_base[file_depth];
		}
	} else {
		macro_depth--;
		expand_used = inputs[input_depth].expand_mark;
	}
}

/* keeps at least half a window of the current file ahead of the cursor */
void refill(void)
{
	int level;
	char *base;
	int kept, i, n, end;
	int eof = 0;

	if (macro_depth)
		return;
	refill_at = (char *)-1;
	if (!file_depth)
		return;
	level = file_depth - 1;
	if (file_fd[level] < 0 || file_end[level] < 0)
		return;
	base = source_arena + file_base[level];
	end = file_end[level];
	refill_at = base + end - WINDOW / 2 + 1;
	if (cursor < refill_at)
		return;
	kept = base + end - cursor;
	for (i = 0; i < kept; i++)
		base[i] = cursor[i];
	cursor = base;
	while (kept < WINDOW - 1) {
		n = read(file_fd[level], base + kept, WINDOW - 1 - kept);
		if (n < 0)
			compile_error("cannot read source");
		if (!n)
			break;
		for (i = 0; i < n; i++)
			if (base[kept + i] == 26) { /* DOS end-of-file marker (Ctrl-Z) */
				n = i;
				eof = 1;
				break;
			}
		kept += n;
		if (eof)
			break;
	}
	base[kept] = 0;
	file_end[level] = (kept < WINDOW - 1 || eof) ? -1 : kept;
	refill_at = 0;
}

#define REFILL()                                                                     \
	if (cursor >= refill_at)                                                         \
	refill()

/* starts reading a file; returns 0 if it cannot be opened */
int open_source(char *path)
{
	int fd;
	int level = file_depth;

	fd = open(path, 0, 0);
	if (fd < 0)
		return 0;
	if (level >= FILE_DEPTH || source_used + WINDOW > SOURCE_MAX)
		compile_error("includes nested too deeply");
	file_fd[level] = fd;
	file_base[level] = source_used;
	file_end[level] = 0;
	source_used += WINDOW;
	source_arena[file_base[level]] = 0;
	push_input(source_arena + file_base[level], 1);
	file_depth++;
	file_name = path;
	line = 1;
	REFILL();
	return 1;
}

void open_builtin(char *text, char *name)
{
	if (file_depth >= FILE_DEPTH)
		compile_error("includes nested too deeply");
	file_fd[file_depth] = -1;
	push_input(text, 1);
	file_depth++;
	file_name = name;
	line = 1;
}

int is_identifier_char(int c)
{
	return is_word[c & 255];
}

int name_hash(char *s)
{
	int h = 0;

	while (*s)
		h += h * 2 + *s++;
	return (h ^ h >> 7) & (HASH_MAX - 1);
}

int find_macro(char *name, int hash)
{
	int i;

	for (i = macro_bucket[hash]; i; i = macro_next[i - 1])
		if (string_equal(macro_name[i - 1], name))
			return i - 1;
	return -1;
}

int find_keyword(char *name, int hash)
{
	int i;

	for (i = keyword_bucket[hash]; i; i = keyword_next[i])
		if (string_equal(keywords[i - 1], name))
			return i;
	return 0;
}

void define_macro(char *name, char *body)
{
	int hash = name_hash(name);

	if (macro_count >= MACRO_MAX)
		compile_error("too many macros");
	macro_name[macro_count] = name;
	macro_params[macro_count] = 0;
	macro_body[macro_count++] = body;
	macro_next[macro_count - 1] = macro_bucket[hash];
	macro_bucket[hash] = macro_count;
}

void read_word(char *out)
{
	int n = 0;

	while (*cursor == ' ' || *cursor == '\t')
		cursor++;
	while (is_identifier_char(*cursor) && n < 255)
		out[n++] = *cursor++;
	out[n] = 0;
}

char *cursor_word(char *out)
{
	read_word(out);
	return out;
}

void skip_line(void)
{
	for (;;) {
		REFILL();
		if (!*cursor || *cursor == '\n')
			return;
		cursor++;
	}
}

/* #if expression parser */
int pp_ternary(void);
/* Literal helpers are defined below and also used in #if expressions. */
int digit_value(int c);
int read_char(void);
void skip_comment(void);
void pp_space(void)
{
	for (;;) {
		if (*cursor == ' ' || (*cursor >= '\t' && *cursor != '\n' && *cursor <= '\r'))
			cursor++;
		else if (*cursor == '\\' && (cursor[1] == '\n' || cursor[1] == '\r')) {
			cursor += cursor[1] == '\n' ? 2 : 3;
			line++;
		} else if (*cursor == '/' && cursor[1] == '*')
			skip_comment();
		else if (*cursor == '/' && cursor[1] == '/')
			skip_line();
		else
			return;
	}
}

int pp_primary(void)
{
	char word[256];
	int v = 0;
	int m, paren;
	char *saved;

	pp_space();
	if (*cursor == '(') {
		cursor++;
		v = pp_ternary();
		pp_space();
		if (*cursor == ')')
			cursor++;
		return v;
	}
	if (*cursor == '!') {
		cursor++;
		return !pp_primary();
	}
	if (*cursor == '~') {
		cursor++;
		return ~pp_primary();
	}
	if (*cursor == '-') {
		cursor++;
		return -pp_primary();
	}
	if (*cursor == '+') {
		cursor++;
		return pp_primary();
	}
	if (*cursor == '\'') {
		cursor++;
		v = (char)read_char();
		if (*cursor == '\'')
			cursor++;
		return v;
	}
	if (*cursor >= '0' && *cursor <= '9') {
		int radix = 10;
		if (*cursor == '0') {
			radix = 8;
			cursor++;
			if (*cursor == 'x' || *cursor == 'X') {
				radix = 16;
				cursor++;
			}
		}
		while (digit_value(*cursor) < radix)
			v = v * radix + digit_value(*cursor++);
		while (*cursor == 'u' || *cursor == 'U' || *cursor == 'l' || *cursor == 'L')
			cursor++;
		return v;
	}
	read_word(word);
	if (string_equal(word, "defined")) {
		pp_space();
		paren = *cursor == '(';
		if (paren)
			cursor++;
		read_word(word);
		pp_space();
		if (paren && *cursor == ')')
			cursor++;
		return find_macro(word, name_hash(word)) >= 0;
	}
	if (!word[0]) {
		if (*cursor && *cursor != '\n')
			cursor++;
		return 0;
	}
	m = find_macro(word, name_hash(word));
	if (m >= 0 && !macro_params[m]) {
		saved = cursor;
		cursor = macro_body[m];
		v = pp_ternary();
		cursor = saved;
	}
	return v;
}

int pp_level(char *op)
{
	char a = op[0];
	char b = op[1];

	if (a == '*' || a == '/' || a == '%')
		return 10;
	if (a == '+' || a == '-')
		return 9;
	if ((a == '<' && b == '<') || (a == '>' && b == '>'))
		return 8;
	if (a == '<' || a == '>')
		return 7;
	if ((a == '=' || a == '!') && b == '=')
		return 6;
	if (a == '&' && b != '&')
		return 5;
	if (a == '^')
		return 4;
	if (a == '|' && b != '|')
		return 3;
	if (a == '&' && b == '&')
		return 2;
	if (a == '|' && b == '|')
		return 1;
	return 0;
}

int pp_binary(int min_level)
{
	int v = pp_primary();
	int r, level;
	char op[3];

	for (;;) {
		pp_space();
		op[0] = cursor[0];
		op[1] = cursor[0] ? cursor[1] : 0;
		op[2] = 0;
		level = pp_level(op);
		if (!level || level < min_level)
			return v;
		if (op[1] == '&' || op[1] == '|' || op[1] == '=' ||
		    (op[0] == '<' && op[1] == '<') || (op[0] == '>' && op[1] == '>'))
			cursor += 2;
		else
			cursor++;
		r = pp_binary(level + 1);
		if (op[0] == '*')
			v = v * r;
		else if (op[0] == '/')
			v = r ? v / r : 0;
		else if (op[0] == '%')
			v = r ? v % r : 0;
		else if (op[0] == '+')
			v = v + r;
		else if (op[0] == '-')
			v = v - r;
		else if (op[0] == '<' && op[1] == '<')
			v = v << r;
		else if (op[0] == '>' && op[1] == '>')
			v = v >> r;
		else if (op[0] == '<' && op[1] == '=')
			v = v <= r;
		else if (op[0] == '>' && op[1] == '=')
			v = v >= r;
		else if (op[0] == '<')
			v = v < r;
		else if (op[0] == '>')
			v = v > r;
		else if (op[0] == '=')
			v = v == r;
		else if (op[0] == '!')
			v = v != r;
		else if (op[0] == '&' && op[1] == '&')
			v = v && r;
		else if (op[0] == '|' && op[1] == '|')
			v = v || r;
		else if (op[0] == '&')
			v = v & r;
		else if (op[0] == '|')
			v = v | r;
		else
			v = v ^ r;
	}
}

int pp_ternary(void)
{
	int c = pp_binary(1);
	int a, b;

	pp_space();
	if (*cursor != '?')
		return c;
	cursor++;
	a = pp_ternary();
	pp_space();
	if (*cursor == ':')
		cursor++;
	b = pp_ternary();
	return c ? a : b;
}

/* the rest of the directive line is a condition */
int eval_condition(void)
{
	int v = pp_ternary();

	skip_line();
	return v;
}

/* skip a disabled region up to its #endif (or #else/#elif when stop_at_else) */
int open_conditionals; /* #if parts being compiled */
/* Cursor at the start of a comment */
void skip_comment(void)
{
	cursor += 2;
	for (;;) {
		REFILL();
		if (!*cursor || (*cursor == '*' && cursor[1] == '/'))
			break;
		if (*cursor == '\n')
			line++;
		cursor++;
	}
	if (*cursor)
		cursor += 2;
}

void skip_conditional(int stop_at_else)
{
	int level = 0;
	char word[256];

	for (;;) {
		REFILL();
		if (!*cursor)
			return;
		if (*cursor == '\n') {
			line++;
			cursor++;
			while (*cursor == ' ' || *cursor == '\t')
				cursor++;
			if (*cursor == '#') {
				cursor++;
				read_word(word);
				if (string_equal(word, "ifdef") || string_equal(word, "ifndef") ||
				    string_equal(word, "if"))
					level++;
				else if (string_equal(word, "endif")) {
					if (!level)
						return;
					level--;
				} else if (string_equal(word, "else") && !level && stop_at_else) {
					open_conditionals++;
					return;
				} else if (string_equal(word, "elif") && !level && stop_at_else) {
					if (eval_condition()) {
						open_conditionals++;
						return;
					}
				}
			}
		} else if (*cursor == '/' && cursor[1] == '*')
			skip_comment();
		else if (*cursor == '/' && cursor[1] == '/')
			skip_line();
		else if (*cursor == '"') {
			cursor++;
			while (*cursor && *cursor != '"' && *cursor != '\n')
				cursor += *cursor == '\\' && cursor[1] && cursor[1] != '\n' ? 2 : 1;
			if (*cursor == '"')
				cursor++;
		} else
			cursor++;
	}
}

/* Macros with arguments */
int mac_start[PARAM_MAX + 1];
int mac_end[PARAM_MAX + 1];
int mac_args;
int par_start[PARAM_MAX + 1];
int par_len[PARAM_MAX + 1];
int par_count;
char *par_names;
/* Parameter index or -1 */
int find_parameter(char *body, int at, int length)
{
	int k, e;

	for (k = 0; k < par_count; k++)
		if (par_len[k] == length) {
			for (e = 0; e < length && par_names[par_start[k] + e] == body[at + e];
			     e++)
				;
			if (e == length)
				return k < mac_args ? k : -1;
		}
	return -1;
}

void arena_put(int *out, int c)
{
	if (*out + 2 >= EXPAND_MAX)
		compile_error("macro expansion too long");
	expand_arena[(*out)++] = c;
}

void arena_put_argument(int *out, int k, int quoted)
{
	int i, c, m;
	char word[256];
	char *text;

	/* A lone name that is a macro: its text goes in, in case a ## waits further on */
	c = mac_end[k] - mac_start[k];
	if (!quoted && c > 0 && c < 256) {
		for (i = 0; i < c && is_word[expand_arena[mac_start[k] + i] & 255]; i++)
			word[i] = expand_arena[mac_start[k] + i];
		word[i] = 0;
		m = i == c && word[0] > '9' ? find_macro(word, name_hash(word)) : -1;
		if (m >= 0 && !macro_params[m] && !string_equal(macro_body[m], word)) {
			for (text = macro_body[m]; *text; text++)
				arena_put(out, *text);
			return;
		}
	}
	m = 0;
	for (i = mac_start[k]; i < mac_end[k]; i++) {
		c = expand_arena[i];
		if (c == '"' && (i == mac_start[k] || expand_arena[i - 1] != '\\'))
			m = !m; /* inside a string */
		if (quoted == 1 && c == ' ' && expand_arena[i - 1] == ' ' && !m)
			continue;
		if (quoted == 1 && (c == '"' || c == '\\'))
			arena_put(out, '\\');
		arena_put(out, c);
	}
}

/* Cursor past macro name */
int expand_function_macro(int m)
{
	int mark = expand_used;
	int depth = 0;
	int quote = 0;
	int fixed = 0; /* parameters before "..." */
	int pasted = 0; /* right after ## */
	int saved_line = line;
	char *saved = cursor;
	char *body = macro_body[m];
	char *params = macro_params[m];
	int out, i, j, k, c;

	for (;;) {
		REFILL();
		if (*cursor == '\n' && !macro_depth)
			line++;
		if (*cursor == ' ' || (*cursor >= '\t' && *cursor != '\n' && *cursor <= '\r') || *cursor == '\n')
			cursor++;
		else if (!*cursor && input_depth > 1 && !inputs[input_depth - 1].is_file) {
			pop_input(); /* the name was all of another macro: its '(' comes after that one */
			saved = cursor;
			saved_line = line;
			mark = expand_used;
		} else
			break;
	}
	if (*cursor != '(') {
		cursor = saved;
		line = saved_line;
		return 0;
	}
	cursor++;
	for (i = 0; params[i]; i++)
		if (params[i] == ',')
			fixed++;
	if (i && params[i - 1] == '.')
		fixed--;
	else if (i < 11 || !string_equal(params + i - 11, "__VA_ARGS__"))
		fixed = 99;
	mac_args = 0;
	mac_start[0] = expand_used;
	for (;;) {
		REFILL();
		c = *cursor;
		if (!c && input_depth > 1 && !inputs[input_depth - 1].is_file) {
			inputs[input_depth - 1].expand_mark = expand_used;
			pop_input();
			continue;
		}
		if (!c)
			compile_error("unterminated macro arguments");
		cursor++;
		if (c == '\n') {
			if (!macro_depth)
				line++;
			c = ' ';
		}
		if (quote) {
			if (c == '\\' && *cursor) {
				arena_put(&expand_used, c);
				c = *cursor++;
			} else if (c == quote)
				quote = 0;
		} else if (c == '"' || c == '\'')
			quote = c;
		else if (c == '/' && *cursor == '*') { /* comments may hold commas and quotes */
			cursor--;
			skip_comment();
			c = ' ';
		} else if (c == '/' && *cursor == '/') {
			while (*cursor && *cursor != '\n')
				cursor++;
			c = ' ';
		} else if (c == '(')
			depth++;
		else if (c == ')') {
			if (!depth)
				break;
			depth--;
		} else if (c == ',' && !depth && mac_args < fixed) {
			mac_end[mac_args] = expand_used;
			if (++mac_args >= PARAM_MAX)
				compile_error("too many macro arguments");
			mac_start[mac_args] = expand_used;
			continue;
		}
		arena_put(&expand_used, c);
	}
	mac_end[mac_args] = expand_used;
	mac_args++;
	for (i = 0; i < mac_args; i++) {
		while (mac_start[i] < mac_end[i] && expand_arena[mac_start[i]] == ' ')
			mac_start[i]++;
		while (mac_end[i] > mac_start[i] && expand_arena[mac_end[i] - 1] == ' ')
			mac_end[i]--;
	}
	par_names = params;
	par_count = 0;
	if (params[0])
		for (i = 0; par_count < PARAM_MAX; i++) {
			par_start[par_count] = i;
			while (params[i] && params[i] != ',')
				i++;
			par_len[par_count] = i - par_start[par_count];
			par_count++;
			if (!params[i])
				break;
		}
	for (; mac_args < par_count; mac_args++) /* left out: empty */
		mac_start[mac_args] = mac_end[mac_args] = expand_used;
	out = expand_used;
	for (i = 0; body[i];) {
		c = body[i];
		if (is_identifier_char(c) && !(c >= '0' && c <= '9')) {
			for (j = i; is_identifier_char(body[j]); j++)
				;
			k = find_parameter(body, i, j - i);
			for (c = j; body[c] == ' '; c++)
				;
			if (k >= 0)
				arena_put_argument(&out, k, (body[c] == '#' && body[c + 1] == '#') || pasted ? 2 : 0);
			else
				for (k = i; k < j; k++)
					arena_put(&out, body[k]);
			i = j;
		} else if (c == '#' && body[i + 1] == '#') {
			while (out > expand_used && expand_arena[out - 1] == ' ')
				out--;
			i += 2;
			while (body[i] == ' ')
				i++;
			pasted = 1;
			continue;
		} else if (c == '#') {
			for (j = i + 1; body[j] == ' '; j++)
				;
			for (k = j; is_identifier_char(body[k]); k++)
				;
			c = find_parameter(body, j, k - j);
			if (c < 0) {
				arena_put(&out, '#');
				i++;
			} else {
				arena_put(&out, '"');
				arena_put_argument(&out, c, 1);
				arena_put(&out, '"');
				i = k;
			}
		} else {
			arena_put(&out, c);
			i++;
		}
		pasted = 0;
	}
	expand_arena[out] = 0;
	/* slide the text down over the arguments */
	k = out - expand_used + 1;
	for (i = 0; i < k; i++)
		expand_arena[mark + i] = expand_arena[expand_used + i];
	expand_used = mark + k;
	next_mark = mark;
	push_input(expand_arena + mark, 0);
	return 1;
}

/* headers that need no file on disk */
char *builtin_header(char *name)
{
	if (string_equal(name, "stdint.h"))
		return "#ifndef SH4CC_STDINT\n#define SH4CC_STDINT\ntypedef signed char int8_t; typedef "
		       "unsigned char uint8_t;\ntypedef short int16_t; typedef unsigned short "
		       "uint16_t;\ntypedef int int32_t; typedef unsigned int uint32_t;\ntypedef int "
		       "intptr_t; typedef unsigned int uintptr_t;\n#endif\n";
	if (string_equal(name, "stddef.h"))
		return "#ifndef SH4CC_STDDEF\n#define SH4CC_STDDEF\n#define NULL ((void*)0)\ntypedef "
		       "unsigned int size_t;\n#endif\n";
	return 0;
}

char *join_path(char *dir, int dir_length, char *name)
{
	char path[512];
	int n = 0;
	int i;

	for (i = 0; i < dir_length && n < 500; i++)
		path[n++] = dir[i];
	if (n && path[n - 1] != '/' && path[n - 1] != '\\')
		path[n++] = '/';
	for (i = 0; name[i] && n < 511; i++)
		path[n++] = name[i];
	return intern_string(path, n);
}

/* As written, then the part from "base" in capitals and in small letters: DOS
   headers come in all three. Names of files that aren't there are forgotten. */
int open_source_any_case(char *path, int base)
{
	int i, mode;

	for (mode = 0; mode < 3; mode++) {
		for (i = base; mode && path[i]; i++)
			if (path[i] == '\\')
				path[i] = '/';
			else if (mode == 1 && path[i] >= 'a' && path[i] <= 'z')
				path[i] -= 32;
			else if (mode == 2 && path[i] >= 'A' && path[i] <= 'Z')
				path[i] += 32;
		if (open_source(path))
			return 1;
	}
	pool_used = path - pool;
	return 0;
}

void handle_include(void)
{
	char name[256];
	int n = 0;
	int closing, i;
	int slash = 0;
	char *path, *text;
	int found = 0;
	char *saved = 0;

	while (*cursor == ' ' || *cursor == '\t')
		cursor++;
	if (is_identifier_char(*cursor)) { /* #include MACRO */
		read_word(name);
		i = find_macro(name, name_hash(name));
		if (i < 0 || macro_params[i])
			compile_error("#include needs a file name");
		saved = cursor;
		cursor = macro_body[i];
	}
	closing = *cursor == '<' ? '>' : '"';
	cursor++;
	while (*cursor && *cursor != closing && n < 255)
		name[n++] = *cursor++;
	name[n] = 0;
	if (saved)
		cursor = saved;
	skip_line();
	if (closing == '"') {
		for (i = 0; file_name[i]; i++)
			if (file_name[i] == '/' || file_name[i] == '\\')
				slash = i + 1;
		path = join_path(file_name, slash, name);
		found = open_source_any_case(path, slash);
	}
	for (i = 0; !found && i < include_dir_count; i++) {
		path = join_path(include_dirs[i], string_length(include_dirs[i]), name);
		found = open_source_any_case(path, string_length(path) - n);
	}
	if (found)
		return;
	text = builtin_header(name);
	if (!text) {
		error_detail(name);
		compile_error(": include file not found (use -I)");
	}
	open_builtin(text, intern_string(name, n));
}

/* #pragma pack(n), pack(), pack(push), pack(push, n), pack(pop) */
#define PACK_MAX 16
int pack_align = 8;
char pack_stack[PACK_MAX];
int pack_depth;
char pragma_text[256];
int abi_of_name(char *s)
{
	return string_equal(s, "gcc") ? ABI_GCC : string_equal(s, "shc") ? ABI_SHC : string_equal(s, "ms") ? ABI_MS : -1;
}
int abi_before; /* #pragma abi() goes back to it */
void handle_pragma(void)
{
	char word[256];
	int v;

	read_word(word);
	pp_space();
	if (string_equal(word, "startup") || string_equal(word, "exit") || string_equal(word, "init_seg")) {
		/* Borland's and Microsoft's order of start; for sh4cpp */
		for (v = 0; pragma_text[v]; v++)
			;
		if (v < 160) {
			pragma_text[v++] = '#';
			pragma_text[v++] = word[0];
			pragma_text[v++] = ' ';
			while (*cursor && *cursor != '\r' && *cursor != '\n' && v < 254)
				pragma_text[v++] = *cursor++;
			pragma_text[v++] = '\n';
			pragma_text[v] = 0;
		}
	}
	if (string_equal(word, "abi") && *cursor == '(') { /* #pragma abi(ms), abi() */
		cursor++;
		pp_space();
		v = *cursor == ')' ? abi_before : abi_of_name(cursor_word(word));
		if (v < 0)
			compile_error("#pragma abi wants gcc, shc or ms");
		abi_now = v;
		return;
	}
	if (!string_equal(word, "pack") || *cursor != '(')
		return;
	do {
		cursor++;
		pp_space();
		if (*cursor == ')')
			pack_align = 8;
		else if (string_equal(cursor_word(word), "push")) {
			if (pack_depth >= PACK_MAX)
				compile_error("#pragma pack(push) too deep");
			pack_stack[pack_depth++] = pack_align;
		} else if (string_equal(word, "pop")) {
			if (pack_depth)
				pack_align = pack_stack[--pack_depth];
		} else {
			v = word[0] - '0';
			if (find_macro(word, name_hash(word)) >= 0)
				v = macro_body[find_macro(word, name_hash(word))][0] - '0';
			if (v == 1 || v == 2 || v == 4 || v == 8)
				pack_align = v;
		}
		pp_space();
	} while (*cursor == ',');
}

void handle_directive(void)
{
	char word[256];
	int negate;
	char *start;
	int i;

	read_word(word);
	if (string_equal(word, "include")) {
		handle_include();
		return;
	}
	if (string_equal(word, "define")) {
		char *name;
		char *body = token_text; /* nothing is in it now */
		char params[256];
		int n = 0;
		int np = -1;
		int quoted = 0;
		read_word(word);
		name = intern_string(word, string_length(word));
		if (*cursor == '(') {
			cursor++;
			np = 0;
			for (;;) {
				pp_space();
				if (*cursor == '\\' && (cursor[1] == '\n' || cursor[1] == '\r')) {
					cursor += cursor[1] == '\n' ? 2 : 3;
					line++;
					continue;
				}
				if (*cursor == ')' || !*cursor || *cursor == '\n') {
					if (*cursor == ')')
						cursor++;
					break;
				}
				if (*cursor == ',') {
					params[np++] = *cursor++;
					continue;
				}
				if (*cursor == '.') {
					while (*cursor == '.')
						cursor++;
					if (np && params[np - 1] != ',') { /* GNU "name...": marked by ",." */
						params[np++] = ',';
						params[np++] = '.';
					} else
						for (i = 0; i < 11; i++)
							params[np++] = "__VA_ARGS__"[i];
					continue;
				}
				read_word(params + np + 0 > params ? word : word);
				if (np + string_length(word) + 2 >= 255)
					compile_error("macro parameters too long");
				for (i = 0; word[i]; i++)
					params[np++] = word[i];
			}
			params[np] = 0;
		}
		while (*cursor == ' ' || *cursor == '\t')
			cursor++;
		for (;;) {
			REFILL();
			if (!*cursor || *cursor == '\n')
				break;
			if (n >= TOKEN_MAX - 4)
				compile_error("macro too long");
			if (*cursor == '\\' &&
			    (cursor[1] == '\n' || (cursor[1] == '\r' && cursor[2] == '\n'))) {
				cursor += cursor[1] == '\n' ? 2 : 3;
				line++;
				body[n++] = ' ';
				continue;
			}
			if (*cursor == '"')
				quoted = !quoted;
			else if (*cursor == '\\' && cursor[1]) {
				if (cursor[1] == '"' || cursor[1] == '\\')
					body[n++] = *cursor++;
			} else if (*cursor == '\'' && cursor[1] == '"' && cursor[2] == '\'')
				body[n++] = *cursor++, body[n++] = *cursor++;
			else if (*cursor == '/' && cursor[1] == '/' && !quoted)
				break;
			if (*cursor == '/' && cursor[1] == '*' && !quoted) {
				cursor += 2;
				while (*cursor && !(*cursor == '*' && cursor[1] == '/')) {
					if (*cursor == '\n')
						line++;
					cursor++;
				}
				if (*cursor)
					cursor += 2;
				body[n++] = ' ';
				continue;
			}
			if (*cursor != '\r')
				body[n++] = *cursor;
			cursor++;
		}
		while (n && (body[n - 1] == ' ' || body[n - 1] == '\t'))
			n--;
		if (np < 0) { /* x ## y in a macro without parameters */
			for (i = np = 0; i < n; i++)
				if (body[i] == '#' && i + 1 < n && body[i + 1] == '#') {
					while (np && body[np - 1] == ' ')
						np--;
					for (i++; body[i + 1] == ' ' && i + 1 < n; i++)
						;
				} else
					body[np++] = body[i];
			n = np;
			np = -1;
		}
		define_macro(name, intern_string(body, n));
		if (np >= 0)
			macro_params[macro_count - 1] = intern_string(params, np);
	} else if (string_equal(word, "ifdef") || string_equal(word, "ifndef")) {
		negate = word[2] == 'n';
		read_word(word);
		if ((find_macro(word, name_hash(word)) >= 0) == negate)
			skip_conditional(1);
		else
			open_conditionals++;
	} else if (string_equal(word, "if")) {
		if (!eval_condition())
			skip_conditional(1);
		else
			open_conditionals++;
	} else if (string_equal(word, "else") || string_equal(word, "elif") ||
	           string_equal(word, "endif")) {
		if (!open_conditionals--)
			compile_error("#else or #endif without #if");
		if (word[1] == 'l')
			skip_conditional(0);
	}
	else if (string_equal(word, "pragma"))
		handle_pragma();
	else if (string_equal(word, "error"))
		compile_error("#error");
	else if (string_equal(word, "undef")) {
		int m;
		read_word(word);
		while ((m = find_macro(word, name_hash(word))) >= 0)
			macro_name[m] = "";
	} else if (
	           !string_equal(word, "line") && word[0])
		compile_error("unsupported preprocessor directive");
	skip_line();
}

int digit_value(int c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return 99;
}

int read_char(void)
{
	int c = *cursor++;
	int value, i;

	if (c != '\\')
		return c;
	c = *cursor++;
	if (c >= '0' && c <= '7') {
		value = c - '0';
		for (i = 0; i < 2 && *cursor >= '0' && *cursor <= '7'; i++)
			value = value * 8 + *cursor++ - '0';
		return value;
	}
	if (c == 'x') {
		value = 0;
		while (digit_value(*cursor) < 16)
			value = value * 16 + digit_value(*cursor++);
		return value;
	}
	if (c == 'n')
		return 10;
	if (c == 't')
		return 9;
	if (c == 'r')
		return 13;
	if (c == 'a')
		return 7;
	if (c == 'b')
		return 8;
	if (c == 'f')
		return 12;
	if (c == 'v')
		return 11;
	return c;
}

int hex_digit(int c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	c |= 32;
	return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/* C99 0x1.8p+3: hex digits times a power of two */
void read_hex_float(void)
{
	unsigned mantissa = 0;
	unsigned scale;
	int exponent = 0, point = 0, value = 0, negative = 0, d;

	for (cursor += 2; (d = hex_digit(*cursor)) >= 0 || (*cursor == '.' && !point); cursor++) {
		if (*cursor == '.') {
			point = 1;
			continue;
		}
		if (mantissa < 0x1000000u) {
			mantissa = mantissa * 16 + d;
			exponent -= 4 * point;
		} else
			exponent += 4 * !point;
	}
	if (*cursor == 'p' || *cursor == 'P') {
		cursor++;
		if (*cursor == '-' || *cursor == '+')
			negative = *cursor++ == '-';
		while (*cursor >= '0' && *cursor <= '9')
			if ((value = value * 10 + *cursor++ - '0') > 999)
				value = 999;
		exponent += negative ? -value : value;
	}
	if (*cursor == 'f' || *cursor == 'F' || *cursor == 'l' || *cursor == 'L')
		cursor++;
	scale = __utof(mantissa);
	for (; exponent > 0 && value < 1000; exponent--)
		scale = __fmul(scale, 0x40000000u);
	for (; exponent < 0; exponent++)
		scale = __fmul(scale, 0x3F000000u);
	token_value = scale;
	token_kind = KNUM;
	token_unsigned = 0;
	token_float = 1;
	token_text[0] = 0;
}

/* Mantissa times a power of ten */
void read_float_literal(void)
{
	unsigned mantissa = 0;
	int digits = 0;
	int exponent = 0;
	int negative = 0;
	int value;
	unsigned ten = 0x41200000u;
	unsigned scale;

	while (*cursor >= '0' && *cursor <= '9') {
		if (digits < 9) {
			mantissa = mantissa * 10 + (*cursor - '0');
			if (mantissa)
				digits++;
		} else
			exponent++;
		cursor++;
	}
	if (*cursor == '.') {
		cursor++;
		while (*cursor >= '0' && *cursor <= '9') {
			if (digits < 9) {
				mantissa = mantissa * 10 + (*cursor - '0');
				if (mantissa)
					digits++;
				exponent--;
			}
			cursor++;
		}
	}
	if (*cursor == 'e' || *cursor == 'E') {
		cursor++;
		if (*cursor == '-' || *cursor == '+')
			negative = *cursor++ == '-';
		value = 0;
		while (*cursor >= '0' && *cursor <= '9')
			value = value * 10 + *cursor++ - '0';
		exponent += negative ? -value : value;
	}
	if (*cursor == 'f' || *cursor == 'F' || *cursor == 'l' || *cursor == 'L')
		cursor++;
	scale = __utof(mantissa);
	if (exponent > 0) {
		if (exponent > 45)
			exponent = 45; /* far enough to overflow to infinity */
		while (exponent--)
			scale = __fmul(scale, ten);
	} else if (exponent < 0) {
		value = 0;
		negative = 0x3F800000;
		for (value = 0; value < -exponent && value < 45; value++)
			negative = __fmul(negative, ten);
		scale = __fdiv(scale, negative);
	}
	token_value = scale;
	token_kind = KNUM;
	token_unsigned = 0;
	token_float = 1;
	token_text[0] = 0;
}

int is_one_of(int c, char *set)
{
	while (*set && *set != c)
		set++;
	return *set;
}

int is_open_macro(char *body) /* a macro isn't replaced inside its own text */
{
	int i;

	for (i = input_depth - 1; i > 0 && !inputs[i].is_file; i--)
		if (inputs[i].body == body)
			return 1;
	return 0;
}
int wide_quote; /* just after L */
int keep_spelling; /* -P: numbers, strings and :: as they are written */

int spelling_length(void)
{
	char *p = cursor;
	int c = *p;

	if (c == '"' || c == '\'') {
		for (p++; *p && *p != c && *p != '\n'; p++)
			if (*p == '\\' && p[1])
				p += p[1] == '\r' && p[2] == '\n' ? 2 : 1;
		if (p - cursor > TOKEN_MAX - 3)
			compile_error("string too long");
		return p - cursor + (*p == c);
	}
	if ((c >= '0' && c <= '9') || (c == '.' && p[1] >= '0' && p[1] <= '9')) {
		while (is_word[*p & 255] || *p == '.' ||
		       ((*p == '-' || *p == '+') && (p[-1] == 'e' || p[-1] == 'E') && cursor[1] != 'x' && cursor[1] != 'X'))
			p++;
		return p - cursor;
	}
	if (c == '-' && p[1] == '>' && p[2] == '*')
		return 3;
	return (c == ':' && p[1] == ':') || (c == '.' && p[1] == '*') ? 2 : 0;
}

void next_token(void)
{
	int c;

	token_serial++;
	int i, length, macro, hash;
	char *p;

	for (;;) {
		REFILL();
		c = *cursor;
		if (!c) {
			if (input_depth > 1) {
				pop_input();
				continue;
			}
			token_kind = KEOF;
			token_text[0] = 0;
			return;
		}
		if (c == '\n') {
			if (!macro_depth)
				line++;
			cursor++;
			continue;
		}
		if (c == ' ' || (c > '\n' && c <= '\r') || c == '\t') { /* page breaks too */
			cursor++;
			continue;
		}
		if (c == '\\' && (cursor[1] == '\n' || cursor[1] == '\r')) {
			cursor++; /* a continued line */
			continue;
		}
		if (c == '/' && cursor[1] == '/') {
			while (input_depth > 1 && !inputs[input_depth - 1].is_file)
				pop_input(); /* made by a macro: the line it stands in is a comment */
			skip_line();
			continue;
		}
		if (c == '/' && cursor[1] == '*') {
			skip_comment();
			continue;
		}
		if (c == '#') {
			cursor++;
			handle_directive();
			continue;
		}
		break;
	}
	token_length = 0;
	if (keep_spelling && c != '_' && (!is_word[c & 255] || (c >= '0' && c <= '9'))) {
		length = spelling_length();
		if (length) {
			for (; length; length--)
				if (*cursor == '\\' && (cursor[1] == '\n' || cursor[1] == '\r')) {
					length -= cursor[1] == '\r';
					cursor += cursor[1] == '\r' ? 3 : 2;
					length--;
					line++;
				} else
					token_text[token_length++] = *cursor++;
			token_text[token_length] = 0;
			token_kind = KPUNCT;
			return;
		}
	}
	token_float = 0;
	token_long = token_wide = 0;
	token_key = 0;
	if ((c >= '0' && c <= '9') ||
	    (c == '.' && cursor[1] >= '0' && cursor[1] <= '9')) {
		p = cursor;
		if (!(c == '0' && (cursor[1] == 'x' || cursor[1] == 'X'))) {
			while (*p >= '0' && *p <= '9')
				p++;
			if (*p == '.' ||
			    ((*p == 'e' || *p == 'E') &&
			     ((p[1] >= '0' && p[1] <= '9') || p[1] == '-' || p[1] == '+')))
				token_float = 1;
		}
		else {
			for (p += 2; hex_digit(*p) >= 0; p++)
				;
			if (*p == '.' || *p == 'p' || *p == 'P') {
				read_hex_float();
				return;
			}
		}
		if (token_float) {
			read_float_literal();
			return;
		}
		int radix = 10;
		token_value = 0;
		token_unsigned = 0;
		token_kind = KNUM;
		if (c == '0') {
			radix = 8;
			cursor++;
			if (*cursor == 'x' || *cursor == 'X') {
				radix = 16;
				cursor++;
			}
		}
		token_high = 0;
		while (digit_value(*cursor) < radix) {
			i = (token_value & 65535) * radix + digit_value(*cursor++);
			length = ((unsigned)token_value >> 16) * radix + ((unsigned)i >> 16);
			token_high = token_high * radix + ((unsigned)length >> 16);
			token_value = length << 16 | (i & 65535);
		}
		length = 0;
		for (;; cursor++)
			if (*cursor == 'u' || *cursor == 'U')
				token_unsigned = 1;
			else if (*cursor == 'l' || *cursor == 'L')
				length++;
			else if ((*cursor == 'i' || *cursor == 'I') && cursor[1] == '6' && cursor[2] == '4') {
				length = 2; /* Borland's 5i64 */
				cursor += 2;
			} else
				break;
		token_long = length > 1 || token_high;
		if ((token_long ? token_high : token_value) < 0 && radix != 10)
			token_unsigned = 1;
		token_text[0] = 0;
		return;
	}
	if (c == '`') { /* a name of any characters, from sh4cpp */
		for (cursor++; *cursor && *cursor != '`' && token_length < 255;)
			token_text[token_length++] = *cursor++;
		if (*cursor != '`')
			compile_error("name too long");
		cursor++;
		token_text[token_length] = 0;
		token_kind = KID;
		return;
	}
	if (is_identifier_char(c)) {
		if (c == 'L' && (cursor[1] == '\'' || cursor[1] == '"')) {
			cursor++;
			wide_quote = 1;
			next_token();
			wide_quote = 0;
			if (keep_spelling) {
				for (i = ++token_length; i; i--)
					token_text[i] = token_text[i - 1];
				token_text[0] = 'L';
			}
			token_wide = 1;
			return;
		}
		macro = 0; /* the same as name_hash() */
		while (is_word[(c = *cursor) & 255] && token_length < 255) {
			token_text[token_length++] = c;
			macro += macro * 2 + c;
			cursor++;
		}
		hash = (macro ^ macro >> 7) & (HASH_MAX - 1);
		token_text[token_length] = 0;
		if (token_text[0] == '_' && token_text[1] == '_' &&
		    string_equal(token_text, "__LINE__")) {
			token_kind = KNUM;
			token_value = line;
			token_unsigned = 0;
			token_text[0] = 0;
			return;
		}
		if (token_text[0] == '_' && token_text[1] == '_' &&
		    string_equal(token_text, "__FILE__")) {
			for (token_length = 0; file_name[token_length] && token_length < 250;
			     token_length++)
				token_text[token_length] = file_name[token_length];
			token_text[token_length] = 0;
			token_kind = KSTR;
			return;
		}
		macro = find_macro(token_text, hash);
		if (macro >= 0 && macro_params[macro]) {
			if (expand_function_macro(macro)) {
				next_token();
				return;
			}
		} else if (macro >= 0 && !is_open_macro(macro_body[macro])) {
			push_input(macro_body[macro], 0);
			next_token();
			return;
		}
		token_kind = KID;
		token_key = find_keyword(token_text, hash);
		return;
	}
	if (c == '\'') {
		cursor++;
		token_value = read_char();
		while (*cursor && *cursor != '\'' && *cursor != '\n') /* 'ab' */
			token_value = (token_value << 8) | (read_char() & 255);
		if (token_value < 256 && !wide_quote)
			token_value = (char)token_value; /* char has a sign */
		cursor++;
		token_kind = KNUM;
		token_unsigned = 0;
		token_text[0] = 0;
		return;
	}
	if (c == '"') {
		cursor++;
		while (*cursor && *cursor != '"') {
			if (*cursor == '\\' && (cursor[1] == '\n' || (cursor[1] == '\r' && cursor[2] == '\n'))) {
				cursor += cursor[1] == '\n' ? 2 : 3; /* goes on in the next line */
				line++;
				continue;
			}
			if (token_length >= TOKEN_MAX - 1)
				compile_error("string too long");
			token_text[token_length++] = read_char();
		}
		cursor++;
		token_text[token_length] = 0;
		token_kind = KSTR;
		return;
	}
	token_kind = KPUNCT;
	i = cursor[1];
	length = 1;
	if (i == '=' && is_one_of(c, "+-*/%&|^<>=!"))
		length = 2;
	else if (i == c && is_one_of(c, "+-<>&|"))
		length = cursor[2] == '=' && (c == '<' || c == '>') ? 3 : 2;
	else if (c == '-' && i == '>')
		length = 2;
	else if (c == '.' && i == '.' && cursor[2] == '.')
		length = 3;
	for (i = 0; i < length; i++)
		token_text[i] = *cursor++;
	token_text[length] = 0;
}

int token_is(char *s)
{
	return (token_kind == KPUNCT || token_kind == KID) && token_text[0] == s[0] &&
	       string_equal(token_text, s);
}

int accept(char *s)
{
	if (token_is(s)) {
		next_token();
		return 1;
	}
	return 0;
}

void expect(char *s)
{
	if (!accept(s)) {
		error_detail("expected '");
		error_detail(s);
		error_detail("' before '");
		error_detail(token_text);
		error_detail("': ");
		compile_error("syntax error");
	}
}

/* Section spool files */
char spool_path_buffer[256];
char *spool_path(struct Spool *s)
{
	int n = 0;
	int i;

	while (output_path[n] && n < 250) {
		spool_path_buffer[n] = output_path[n];
		n++;
	}
	for (i = 0; s->suffix[i]; i++)
		spool_path_buffer[n++] = s->suffix[i];
	spool_path_buffer[n] = 0;
	return spool_path_buffer;
}

void spool_write(struct Spool *s, char *bytes, int n)
{
	if (s->fd < 0)
		s->fd = open(spool_path(s), OUTPUT_FLAGS, 420);
	if (s->fd < 0 || write(s->fd, bytes, n) != n)
		compile_error("cannot write a temporary file");
	s->flushed += n;
}

/* Slide by half a buffer */
int window_index(struct Spool *s, char *window, int capacity, int offset)
{
	int i;
	int half = capacity / 2;

	while (offset - s->flushed >= capacity) {
		spool_write(s, window, half);
		for (i = 0; i < half; i++) {
			window[i] = window[i + half];
			window[i + half] = 0;
		}
	}
	if (offset < s->flushed)
		compile_error("initializer designator reaches back too far");
	return offset - s->flushed;
}

void set_data(int offset, int value)
{
	data[window_index(&data_spool, data, DATA_MAX, offset)] = value;
}

void or_data(int offset, int value)
{
	data[window_index(&data_spool, data, DATA_MAX, offset)] |= value;
}

void add_string_byte(int value)
{
	int i = window_index(&string_spool, strings, STRING_MAX, string_size);

	strings[i] = value;
	string_size++;
}

int string_bucket[HASH_MAX]; /* the last literal with each hash, plus 1 */

/* Join adjacent strings, return section offset. The same text again shares
   the first copy as long as that is still in memory. */
int add_string_literal(int *length)
{
	int wide = token_wide;
	int start, i, old;
	int hash = 0;

	if (wide && string_size & 1)
		add_string_byte(0);
	start = string_size;
	while (token_kind == KSTR) {
		for (i = 0; i < token_length; i++) {
			if (wide)
				add_string_byte(0);
			add_string_byte(token_text[i]);
			hash += hash * 2 + token_text[i];
		}
		next_token();
	}
	add_string_byte(0);
	if (wide)
		add_string_byte(0);
	*length = (string_size - start) >> wide;
	hash = (hash ^ hash >> 7) & (HASH_MAX - 1);
	old = string_bucket[hash] - 1;
	if (old >= string_spool.flushed && start >= string_spool.flushed && !wide) {
		for (i = 0; i < *length && strings[old + i - string_spool.flushed] ==
		                               strings[start + i - string_spool.flushed];
		     i++)
			;
		if (i == *length) {
			string_size = start;
			return old;
		}
	}
	string_bucket[hash] = start + 1;
	return start;
}

void init_lexer(void)
{
	int i, hash;

	for (i = 0; i < 26; i++)
		is_word['a' + i] = is_word['A' + i] = 1;
	for (i = 0; i < 10; i++)
		is_word['0' + i] = 1;
	is_word['_'] = 1;
	for (i = 0; keywords[i]; i++) {
		hash = name_hash(keywords[i]);
		keyword_next[i + 1] = keyword_bucket[hash];
		keyword_bucket[hash] = i + 1;
	}
	data_spool.suffix = ".td";
	data_spool.fd = -1;
	string_spool.suffix = ".ts";
	string_spool.fd = -1;
	reloc_spool.suffix = ".tr";
	reloc_spool.fd = -1;
	define_macro("__SH4CC__", "1");
	define_macro(
	    "__FLAT__",
	    "1"); /* flat memory model: Borland headers and samples test for it */
	define_macro("__NEPTUNE__", "1");
}
