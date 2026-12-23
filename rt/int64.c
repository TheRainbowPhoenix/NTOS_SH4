/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* What sh4cc calls for long long, written without it. Link it when a program multiplies, divides,
   shifts by a variable or converts to or from float; the rest is done in place. */

struct Long {
	unsigned high, low;
};
unsigned __utof(unsigned v);
unsigned __fadd(unsigned a, unsigned b);
unsigned __fmul(unsigned a, unsigned b);
unsigned __fneg(unsigned a);
unsigned __ftou(unsigned a);
int __flt(unsigned a, unsigned b);

void __llmul(struct Long *r, struct Long *a, struct Long *b)
{
	unsigned x = a->low;
	unsigned y = b->low;
	unsigned p = (x & 0xFFFF) * (y & 0xFFFF);
	unsigned q = (x >> 16) * (y & 0xFFFF) + (p >> 16);
	unsigned s = (x & 0xFFFF) * (y >> 16) + (q & 0xFFFF);
	unsigned high = (x >> 16) * (y >> 16) + (q >> 16) + (s >> 16) + a->high * y + x * b->high;

	r->low = s << 16 | (p & 0xFFFF);
	r->high = high;
}

void __llshl(struct Long *r, struct Long *a, int n)
{
	unsigned h = a->high;
	unsigned l = a->low;

	n &= 63;
	if (n >= 32) {
		h = l << (n - 32);
		l = 0;
	} else if (n) {
		h = h << n | l >> (32 - n);
		l <<= n;
	}
	r->high = h;
	r->low = l;
}

void __llshru(struct Long *r, struct Long *a, int n)
{
	unsigned h = a->high;
	unsigned l = a->low;

	n &= 63;
	if (n >= 32) {
		l = h >> (n - 32);
		h = 0;
	} else if (n) {
		l = l >> n | h << (32 - n);
		h >>= n;
	}
	r->high = h;
	r->low = l;
}

void __llshr(struct Long *r, struct Long *a, int n)
{
	int h = a->high;
	unsigned l = a->low;

	n &= 63;
	if (n >= 32) {
		l = h >> (n - 32);
		h >>= 31;
	} else if (n) {
		l = l >> n | h << (32 - n);
		h >>= n;
	}
	r->high = h;
	r->low = l;
}

static void divide(struct Long *a, struct Long *b, struct Long *quotient, struct Long *rest)
{
	unsigned h = a->high;
	unsigned l = a->low;
	unsigned y = b->high;
	unsigned x = b->low;
	unsigned rh = 0;
	unsigned rl = 0;
	int i, over;

	if (!h && !y && x) {
		rl = l % x;
		l = l / x;
	} else
		for (i = 64; i; i--) {
			over = rh >> 31;
			rh = rh << 1 | rl >> 31;
			rl = rl << 1 | h >> 31;
			h = h << 1 | l >> 31;
			l <<= 1;
			if (over || rh > y || (rh == y && rl >= x)) {
				rh = rh - y - (rl < x);
				rl -= x;
				l |= 1;
			}
		}
	quotient->high = h;
	quotient->low = l;
	rest->high = rh;
	rest->low = rl;
}

static void negate(struct Long *a)
{
	a->low = 0 - a->low;
	a->high = ~a->high + !a->low;
}

static void divide_signed(struct Long *a, struct Long *b, struct Long *q, struct Long *r)
{
	struct Long x = *a, y = *b;

	if (a->high >> 31)
		negate(&x);
	if (b->high >> 31)
		negate(&y);
	divide(&x, &y, q, r);
	if ((a->high ^ b->high) >> 31)
		negate(q);
	if (a->high >> 31)
		negate(r);
}

void __lldivu(struct Long *r, struct Long *a, struct Long *b) { struct Long q, m; divide(a, b, &q, &m); *r = q; }
void __llmodu(struct Long *r, struct Long *a, struct Long *b) { struct Long q, m; divide(a, b, &q, &m); *r = m; }
void __lldiv(struct Long *r, struct Long *a, struct Long *b) { struct Long q, m; divide_signed(a, b, &q, &m); *r = q; }
void __llmod(struct Long *r, struct Long *a, struct Long *b) { struct Long q, m; divide_signed(a, b, &q, &m); *r = m; }

unsigned __ulltof(struct Long *a)
{
	unsigned h = a->high;
	unsigned l = a->low;
	int n = 0;

	if (!h)
		return __utof(l);
	while (!(h >> 31)) { /* 32 bits and a sticky one are enough to round once */
		h = h << 1 | l >> 31;
		l <<= 1;
		n++;
	}
	h |= l != 0;
	return __utof(h) + ((32 - n) << 23);
}
unsigned __lltof(struct Long *a)
{
	struct Long x = *a;

	if (!(x.high >> 31))
		return __ulltof(&x);
	negate(&x);
	return __ulltof(&x) | 0x80000000;
}

void __ftoull(struct Long *r, unsigned f)
{
	int e = (f >> 23 & 255) - 150;
	struct Long m;

	m.high = 0;
	m.low = (f & 0x7FFFFF) | 0x800000;
	if (e < -24)
		m.low = 0;
	else if (e < 0)
		m.low >>= -e;
	else
		__llshl(&m, &m, e > 63 ? 63 : e);
	*r = m;
}
void __ftoll(struct Long *r, unsigned f)
{
	__ftoull(r, f & 0x7FFFFFFF);
	if (f >> 31)
		negate(r);
}
