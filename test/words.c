/* Macros, comments and constants as old sources write them; prints "words 0 failures" */
int printf(char *f, ...);
int fails;
#define T(e) do { if (!(e)) { fails++; printf("FAIL %d %s\n", __LINE__, #e); } } while (0)
#define SUM(a, b) ((a) + (b))
#define ADD SUM /* a macro that is only the name of another */
#define OPEN SUM(1,
#define TEXT_(x) L##x
#define TEXT(x) TEXT_(x)
#define NAME "wide"
#define SHOW(x) #x
#if '\x80' < 0
int minus = 1;
#else
int minus = 0;
#endif
char *split = "one\
two";
int same(char *a, char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
int main(void)
{
	char c = '\xff';
	int open;
	unsigned short *w = TEXT(NAME);

	T(ADD(2, 3) == 5);
	T(ADD
	  (2, 3) == 5);
	open = OPEN 2);
	T(open == 3);
	T(SUM(1 /* one, "1 */, 2 // don't, stop )
	  ) == 3);
	T(w[0] == 'w' && w[3] == 'e' && !w[4]);
	T(same(SHOW(a   /* , */ b), "a b"));
	T(same(split, "onetwo"));
	T(minus && c == '\xff' && '\377' == -1 && L'\xff' == 255);
	switch (c) {
	case '\xff':
		break;
	default:
		T(!"case");
	}
	printf("words %d failures\n", fails);
	return 0;
}
