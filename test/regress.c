/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Shapes of code that broke the optimizer once. The Makefile compares the
   output with the PC compiler's. */

int write(int fd, char *text, int length);

struct Pair {
	int x;
	short w;
	char v;
};
struct Big {
	int pad[20];
	struct Pair pair[3];
	char tag[5];
	short q;
};
struct Big big, *pb = &big;
int table[16] = {1, -2, 3, -4, 5, -6, 7, -8, 900, -1000, 11111, -12222};
char text[32] = "The quick brown fox";
short half = -300;
unsigned count_u = 3000000000u;
int later; /* gets its value further down */
volatile int port;

void put(int v)
{
	char t[9];
	int k, d;

	for (k = 0; k < 8; k++) {
		d = (v >> (28 - 4 * k)) & 15;
		t[k] = d < 10 ? '0' + d : 'a' + d - 10;
	}
	t[8] = '\n';
	write(1, t, 9);
}

/* the first parameter is not used, the others come from the stack */
int stack_only(char a, unsigned short b, unsigned c, unsigned d, unsigned short e,
               unsigned f, unsigned short g)
{
	return f + g;
}

/* a store in one arm of an if must be seen after it */
int store_in_arm(int c)
{
	half = c;
	if (table[1])
		half = 3;
	else
		text[1] = 13;
	return table[half & 15];
}

/* x = y << x */
int shift_itself(void)
{
	int n = 12;

	n = table[8] << (n & 31);
	return n;
}

/* many values and a pointer that starts as a constant and then moves */
int pressure(int a, int b, int c, int d)
{
	int e = a * 3, f = b ^ c, g = c - d, h = a + d, i = b * 5, j = c | 9, k = d & 77;
	int l = a - 9, m = b + 1000, n = 0, o;
	char *p = text;

	for (o = 0; o < 19; o++)
		n += *p++ * o;
	for (o = 7; o; o--) {
		e += f * o;
		f ^= g + i;
		g -= h & j;
		h += table[(k + o) & 15];
		i = i * 78 + l;
		j ^= m;
		l += e >> 3;
	}
	return a + b + c + d + e + f + g + h + i + j + k + l + m + n;
}

int far_fields(struct Big *p, int i)
{
	p->pair[1].x += i;
	p->pair[2].w = i;
	p->q = p->pair[1].x;
	p->tag[3] = i;
	return p->q + p->tag[3] + p->pair[2].w;
}

int big_frame(int k)
{
	int a[70], b[70], i;
	int t = 0;
	char c[90];

	for (i = 0; i < 70; i++) {
		a[i] = i * k;
		b[i] = a[i] ^ i;
		c[i] = b[i];
	}
	c[80] = k;
	a[69] = c[80];
	for (i = 0; i < 70; i += 3)
		t += a[i] - b[69 - i] + c[i];
	return t + a[69];
}

struct Pair by_value(struct Pair a, int k)
{
	a.x += k;
	a.w ^= k;
	a.v = k;
	return a;
}

int classify(int c)
{
	if (c >= 'a' && c <= 'z')
		return 1;
	if (c >= '0' && c <= '9')
		return 2;
	return c == '_' || c == '$';
}

int divide(int a, unsigned b)
{
	return a / 3 + a / 7 * 10 + a / 1000 + a % 10 + a % 16 + a / -5 + b / 3 + b / 7 +
	       b / 10 + b % 641 + b / 65537 + a / (a | 1) + b % 7;
}

/* unsigned constants stay unsigned */
int constants(unsigned short s, unsigned char c)
{
	return (s > ~16u) + 2 * ((count_u ? c : count_u) >= 254) + 4 * (-1u > 5) +
	       8 * ((1 ? 255 : 508u) < -82);
}

int jump_table(int v)
{
	int r = 0;

	switch (v) {
	case 40000:
		r = 1;
	case 40001:
		r += 2;
		break;
	case 40002:
		return 9;
	case 40003:
		r = v;
		break;
	case 40004:
	case 40005:
		r = -v;
		break;
	default:
		r = 77;
	}
	return r + 1;
}

int polls(void)
{
	int n = 0;

	port = 3;
	while (port) {
		port = port - 1;
		n += port;
	}
	return n;
}

int later = 41;

int main(void)
{
	struct Pair p;
	int i;

	put(stack_only(1, 2, 3, 4, 5, 60000, 7));
	put(store_in_arm(5));
	put(shift_itself());
	for (i = -3; i < 40000; i = i * 5 + 9) {
		put(pressure(i, i + 7, i * i, -i));
		put(far_fields(pb, i));
		put(big_frame(i));
		put(divide(i, i));
		put(divide(-i * 77777, -i));
		put(constants(i, i));
	}
	p.x = 5;
	p.w = 6;
	p.v = 7;
	p = by_value(by_value(p, 100), -20);
	put(p.x + p.w * 256 + p.v);
	for (i = 39999; i < 40008; i++)
		put(jump_table(i));
	for (i = 30; i < 128; i += 3)
		put(classify(i));
	put(polls());
	put(later);
	return 0;
}
