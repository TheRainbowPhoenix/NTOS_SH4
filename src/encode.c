/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Branch sizes, delay slots and PC-relative literals */

#define POOL_ENTRY_MAX 160
#define POOL_USE_MAX   400
int delay_barrier; /* nothing before this may move into a delay slot */
int label_barrier; /* what registers hold is unknown before this */
/* Two bits per halfword. Branch relaxation may overwrite an old pool. */
enum { INS, DATA_W, DATA_L, DSP_PAIR };
unsigned char kinds[CODE_MAX / 8];
int want_listing;

void mark_code(int at, int kind)
{
	int shift = at & 6;

	if (!want_listing)
		return;
	kinds[at >> 3] = (kinds[at >> 3] & ~(3 << shift)) | (kind << shift);
}

void put16(int at, int v)
{
	code[at] = (v >> 8) & 255;
	code[at + 1] = v & 255;
}

void put32(int at, int v)
{
	if (at > CODE_MAX - 4)
		compile_error("code full");
	put16(at, (v >> 16) & 65535);
	put16(at + 2, v & 65535);
	mark_code(at, DATA_L);
}

int get16(int at)
{
	return (code[at] << 8) | code[at + 1];
}

void emit16(int v)
{
	if (code_pos + 2 >= CODE_MAX)
		compile_error("code full");
	if (want_listing)
		mark_code(code_pos, INS);
	put16(code_pos, v);
	code_pos += 2;
}

void emit_rr(int base, int n, int m)
{
	emit16(base | (n << 8) | (m << 4));
}

void emit_mov(int n, int m)
{
	if (n != m)
		emit_rr(0x6003, n, m);
}

void emit_mov_imm(int n, int v)
{
	emit16(0xE000 | (n << 8) | (v & 255));
}

void emit_add_imm(int n, int v)
{
	emit16(0x7000 | (n << 8) | (v & 255));
}

void emit_push(int r)
{
	emit_rr(0x2006, 15, r);
}

void emit_pop(int r)
{
	emit_rr(0x6006, r, 15);
}

void emit_nop(void)
{
	emit16(0x0009);
}

/* Current pool and absolute fixups */
int pool_kind[POOL_ENTRY_MAX];
int pool_value[POOL_ENTRY_MAX];
struct Sym *pool_symbol[POOL_ENTRY_MAX];
int pool_count;
int pool_use_pos[POOL_USE_MAX];
int pool_use_entry[POOL_USE_MAX];
int pool_use_count;
int fixup_pos[FIXUP_MAX];
char fixup_kind[FIXUP_MAX];
int fixup_value[FIXUP_MAX];
struct Sym *fixup_symbol[FIXUP_MAX];
int fixup_count;
void emit_load_literal(int r, int kind, int val, struct Sym *s)
{
	int i;

	for (i = pool_count - 1; i >= 0; i--)
		if (pool_kind[i] == kind && pool_value[i] == val && pool_symbol[i] == s)
			break;
	if (i < 0) {
		i = pool_count;
		if (pool_count >= POOL_ENTRY_MAX)
			compile_error("literal pool full");
		pool_kind[i] = kind;
		pool_value[i] = val;
		pool_symbol[i] = s;
		pool_count++;
	}
	if (pool_use_count >= POOL_USE_MAX)
		compile_error("literal pool full");
	pool_use_pos[pool_use_count] = code_pos;
	pool_use_entry[pool_use_count++] = i;
	emit16(0xD000 | (r << 8));
}

/* Where the last literal would go if the pool came next, seen from the
   first load. The load reaches 1020 bytes. */
int pool_distance(void)
{
	if (!pool_use_count)
		return 0;
	if (pool_count > POOL_ENTRY_MAX - 32 || pool_use_count > POOL_USE_MAX - 32)
		return 2000;
	return code_pos + 4 * pool_count - pool_use_pos[0];
}

/* Can literal i be a halfword at this place? MOV.W reaches 510 bytes. */
int is_short_literal(int i, int at)
{
	int j;

	if (pool_kind[i] || pool_value[i] < -32768 || pool_value[i] > 32767)
		return 0;
	for (j = 0; j < pool_use_count; j++)
		if (pool_use_entry[j] == i)
			return at - (pool_use_pos[j] + 4) <= 510; /* the first is the farthest */
	return 1;
}

void place_literal(int i, int size)
{
	int j, d;

	for (j = 0; j < pool_use_count; j++)
		if (pool_use_entry[j] == i) {
			d = size == 2 ? code_pos - (pool_use_pos[j] + 4)
			              : code_pos - ((pool_use_pos[j] & ~3) + 4);
			if (d < 0 || d > 255 * size)
				compile_error("literal out of range");
			put16(pool_use_pos[j], (get16(pool_use_pos[j]) & 0x0F00) |
			                           (size == 2 ? 0x9000 : 0xD000) | d / size);
		}
}

void flush_literal_pool(void)
{
	int i;

	if (!pool_count)
		return;
	for (i = 0; i < pool_count; i++)
		if (is_short_literal(i, code_pos)) {
			place_literal(i, 2);
			emit16(pool_value[i] & 65535);
			mark_code(code_pos - 2, DATA_W);
			pool_kind[i] = -1;
		}
	for (i = 0; i < pool_count; i++) {
		if (pool_kind[i] < 0)
			continue;
		if (code_pos & 2)
			emit_nop();
		place_literal(i, 4);
		if (pool_kind[i]) {
			if (fixup_count >= FIXUP_MAX)
				compile_error("too many fixups");
			fixup_pos[fixup_count] = code_pos;
			fixup_kind[fixup_count] = pool_kind[i];
			fixup_value[fixup_count] = pool_value[i];
			fixup_symbol[fixup_count++] = pool_symbol[i];
		}
		put32(code_pos, pool_value[i]);
		code_pos += 4;
	}
	pool_count = 0;
	pool_use_count = 0;
	delay_barrier = code_pos;
}

/* instructions emit_load_const() needs, 3 for a literal */
int constant_cost(int v)
{
	if (v >= -128 && v <= 127)
		return 1;
	if ((v >= -256 && v <= 255) || (!(v & 3) && v >= -512 && v <= 508) ||
	    (!(v & 255) && v >= -32768 && v <= 32767) ||
	    (!(v & 65535) && v >= -8388608 && v <= 8323072))
		return 2;
	return 3;
}

/* constant into r, using only r */
void emit_load_const(int r, int v)
{
	if (v >= -128 && v <= 127)
		emit_mov_imm(r, v);
	else if (v > 127 &&
	         v <= 254) { /* two 2-byte instructions beat a 6-byte literal load */
		emit_mov_imm(r, 127);
		emit_add_imm(r, v - 127);
	} else if (v < -128 && v >= -256) {
		emit_mov_imm(r, -128);
		emit_add_imm(r, v + 128);
	} else if (v == 255) {
		emit_mov_imm(r, -1);
		emit_rr(0x600C, r, r);
	} else if (!(v & 255) && v >= -32768 && v <= 32767) {
		emit_mov_imm(r, v >> 8);
		emit16(0x4018 | (r << 8));
	} else if (!(v & 3) && v >= -512 && v <= 508) {
		emit_mov_imm(r, v >> 2);
		emit16(0x4008 | (r << 8));
	} else if (!(v & 65535) && v >= -8388608 && v <= 8323072) {
		emit_mov_imm(r, v >> 16);
		emit16(0x4028 | (r << 8));
	} else
		emit_load_literal(r, 0, v, 0);
}

/* Registers read (low half) and written (high half) by an instruction,
   0 if it must stay where it is. The rest of its business is in effects. */
enum { USES_T = 1, READS_MEMORY = 2, WRITES_MEMORY = 4, USES_MAC = 8, NO_SLOT = 16 };
int effects;
int registers_of(int op)
{
	int n = 1 << ((op >> 8) & 15);
	int m = 1 << ((op >> 4) & 15);
	int k = op & 15;

	effects = 0;
	switch (op >> 12) {
	case 0:
		if (k >= 12 && k <= 14) {
			effects = READS_MEMORY;
			return 1 | m | n << 16;
		}
		if (k == 7)
			effects = USES_MAC;
		else if (k == 10) {
			effects = USES_MAC;
			return n << 16;
		} else if (k == 9 && m == 4) {
			effects = USES_T;
			return n << 16;
		} else
			return 0;
		return n | m;
	case 1:
		effects = WRITES_MEMORY;
		return n | m;
	case 2:
		if (k < 3) {
			effects = WRITES_MEMORY;
			return n | m;
		}
		if (k == 8) {
			effects = USES_T;
			return n | m;
		}
		return k >= 9 && k <= 11 ? n | m | n << 16 : 0;
	case 3:
		if (k == 8 || k == 12)
			return n | m | n << 16;
		effects = k == 5 || k == 13 ? USES_MAC : USES_T;
		return k == 4 ? 0 : k < 8 || k == 13 ? n | m : n | m | n << 16;
	case 4:
		if (op == 0x4F26) { /* lds.l @r15+,pr stays before its rts */
			effects = NO_SLOT | READS_MEMORY;
			return n | n << 16;
		}
		if (k == 12 || k == 13)
			return n | m | n << 16;
		if (k == 8 || k == 9)
			return n | n << 16;
		effects = USES_T;
		return k < 2 || (k == 5 && m <= 2) ? n | n << 16 : 0;
	case 5:
		effects = READS_MEMORY;
		return m | n << 16;
	case 6:
		if (k == 10)
			effects = USES_T;
		else if (k < 3 || (k >= 4 && k <= 6))
			effects = READS_MEMORY;
		return m | (k >= 4 && k <= 6 ? n | m : n) << 16;
	case 7:
		return n | n << 16;
	case 8:
		if (n < 4) {
			effects = WRITES_MEMORY;
			return 1 | m;
		}
		if (n == 16 || n == 32) {
			effects = READS_MEMORY;
			return m | 1 << 16;
		}
		effects = USES_T;
		return n == 256 ? 1 : 0;
	case 9:
	case 13:
		effects = NO_SLOT;
		return n << 16;
	case 12:
		if (n == 256)
			effects = USES_T;
		return n == 256 ? 1 : n > 256 && n < 4096 ? 1 | 1 << 16 : 0;
	case 14:
		return n << 16;
	}
	return 0;
}

/* Take an instruction from before a jump for its delay slot, or a nop. The
   jump needs the registers in busy, and T if busy_fx says so. */
int take_delay_slot(int busy, int busy_fx)
{
	int at, op, regs, fx, i, k;
	int seen = busy; /* registers the instructions passed over read and write */
	int seen_fx = busy_fx;

	for (at = code_pos - 2; at >= delay_barrier && at >= code_pos - 8; at -= 2) {
		op = get16(at);
		regs = registers_of(op);
		fx = effects;
		if (!regs)
			break;
		if (!(fx & NO_SLOT) && !((regs >> 16) & (seen | seen >> 16) & 65535) &&
		    !(regs & (seen >> 16) & 65535) && !(fx & seen_fx & (USES_T | USES_MAC)) &&
		    !(fx & WRITES_MEMORY && seen_fx & (READS_MEMORY | WRITES_MEMORY)) &&
		    !(seen_fx & WRITES_MEMORY && fx & READS_MEMORY)) {
			for (k = at; k < code_pos - 2; k += 2)
				put16(k, get16(k + 2));
			for (i = pool_use_count - 1; i >= 0 && pool_use_pos[i] > at; i--)
				pool_use_pos[i] -= 2;
			code_pos -= 2;
			return op;
		}
		seen |= regs;
		seen_fx |= fx;
	}
	return 0x0009;
}

int can_fill_slot(void)
{
	return code_pos - 2 >= delay_barrier && registers_of(get16(code_pos - 2)) &&
	       !(effects & NO_SLOT);
}

/* Grow branches until they fit. 0 BRA, 1 BT, 2 BF, 3 BT/S, 4 BF/S */
int label_pos[JUMP_MAX];
int label_count;
int jump_size[JUMP_MAX];
int jump_pos[JUMP_MAX];
int jump_label[JUMP_MAX];
int jump_kind[JUMP_MAX];
int jump_count;
int new_label(void)
{
	if (label_count >= JUMP_MAX)
		compile_error("function too big");
	return label_count++;
}

void emit_jump(int kind, int l)
{
	int j = jump_count++;
	int i, delayed;

	if (j >= JUMP_MAX)
		compile_error("function too big");
	jump_label[j] = l;
	jump_kind[j] = kind;
	if (!jump_size[j]) {
		if (kind) {
			delayed = take_delay_slot(0, USES_T);
			jump_pos[j] = code_pos;
			emit16(0);
			if (delayed != 0x0009) {
				jump_kind[j] = kind + 2;
				emit16(delayed);
			}
		} else {
			delayed = take_delay_slot(0, 0);
			jump_pos[j] = code_pos;
			emit16(0);
			emit16(delayed);
			label_barrier = code_pos;
		}
	} else {
		jump_pos[j] = code_pos;
		if (kind)
			emit16(0);
		if (jump_size[j] == 1) {
			emit16(0);
			emit_nop();
		} else {
			for (i = 0; i < 5; i++)
				emit16(0);
			emit16(0x0123);
			emit_nop();
			label_barrier = code_pos;
		}
	}
	delay_barrier = code_pos;
}

void put_const24(int at, int r, int v)
{
	int b0 = v & 255;
	int b1, b2;

	if (b0 > 127)
		b0 -= 256;
	v = (v - b0) >> 8;
	b1 = v & 255;
	if (b1 > 127)
		b1 -= 256;
	v = (v - b1) >> 8;
	b2 = v & 255;
	put16(at, 0xE000 | (r << 8) | b2);
	put16(at + 2, 0x4018 | (r << 8));
	put16(at + 4, 0x7000 | (r << 8) | (b1 & 255));
	put16(at + 6, 0x4018 | (r << 8));
	put16(at + 8, 0x7000 | (r << 8) | (b0 & 255));
}

int far_jumps; /* some branch goes through r1 */
int relax_jumps(void)
{
	int j, d, at, k;
	int changed = 0;

	for (j = 0; j < jump_count; j++) {
		at = jump_pos[j];
		k = jump_kind[j];
		if (!jump_size[j]) {
			d = (label_pos[jump_label[j]] - at - 4) >> 1;
			if (k) {
				if (d < -128 || d > 127) {
					jump_size[j] = 1;
					changed = 1;
				} else
					put16(at, 0x8700 + 512 * k | (d & 255));
			} else {
				if (d < -2048 || d > 2047) {
					jump_size[j] = 2;
					far_jumps = 1;
					changed = 1;
				} else
					put16(at, 0xA000 | (d & 4095));
			}
		} else if (jump_size[j] == 1) {
			if (k) {
				put16(at, (k == 1 ? 0x8B00 : 0x8900) | 1);
				at += 2;
			}
			d = (label_pos[jump_label[j]] - at - 4) >> 1;
			if (d < -2048 || d > 2047) {
				jump_size[j] = 2;
				far_jumps = 1;
				changed = 1;
			} else
				put16(at, 0xA000 | (d & 4095));
		} else {
			if (k) {
				put16(at, (k == 1 ? 0x8B00 : 0x8900) | 6);
				at += 2;
			}
			put_const24(at, 1, label_pos[jump_label[j]] - (at + 14));
		}
	}
	return changed;
}

/* The delay slot instruction must not disturb the address of a jump */
int spare_register(int op)
{
	int regs = registers_of(op);
	int r = 0;

	while ((regs | regs >> 16) >> r & 1)
		r++;
	return r;
}

/* BSR to a routine nearby already compiled, otherwise JSR through the pool.
   A call in tail position jumps there instead. */
struct Sym *signed_div, *unsigned_div;
void emit_call(struct Sym *s, int tail)
{
	int delayed = take_delay_slot(0, 0);
	int d = (s->offset - (code_pos + 4)) >> 1;
	int r;

	s->uses = 1;
	if (s->defined == 1 && d >= -2048)
		emit16((tail ? 0xA000 : 0xB000) | (d & 4095));
	else {
		r = spare_register(delayed);
		emit_load_literal(r, REL_SYMBOL, 0, s);
		emit16((tail ? 0x402B : 0x400B) | (r << 8));
	}
	emit16(delayed);
	delay_barrier = code_pos;
}
