/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* Bare OS. Two tasks, one system call, one timer. */

#define REG8(a)  (*(volatile unsigned char *)(a))
#define REG16(a) (*(volatile unsigned short *)(a))
#define REG32(a) (*(volatile unsigned *)(a))

typedef struct
{
	unsigned r[15], macl, mach, pr, pc, sr;
} Frame;

static Frame *saved[2];
static unsigned current, delay;
static struct
{
	unsigned stack[108];
	Frame initial;
} task_b_stack __attribute__((aligned(8)));

extern void idle(void);
extern void enable(unsigned sr);
extern void dly_tsk(unsigned ticks);

static void print(const char *s)
{
	while (*s)
	{
		while ((REG16(0xa441001c) >> 8) >= 16)
		{
		}
		REG8(0xa441000c) = *s++;
	}
}

static void halt(const char *message)
{
	print(message);
	for (;;)
		idle();
}

/* Old stack on entry, new SP on return */
Frame *schedule(Frame *frame, unsigned event)
{
	saved[current] = frame;
	if (event == 0x160 && current == 0)
	{
		delay = frame->r[4]; /* dly_tsk(ticks) */
	}
	else if (event == 0x400)
	{
		REG16(0xa4490010) = 0x23; /* clear UNF */
		if (delay)
			--delay;
	}
	else
	{
		halt("FAULT\n");
	}
	current = delay ? 1 : 0;
	return saved[current];
}

/* B never yields. TMU0 must preempt it */
static volatile unsigned request, reply;

static void task_b(void)
{
	unsigned count = 0;

	for (;;)
	{
		if (request != count)
		{
			print("B");
			reply = ++count;
		}
	}
}

static void task_a(void)
{
	for (unsigned round = 1; round <= 3; ++round)
	{
		print("A");
		request = round;
		dly_tsk(3);
		if (reply != round)
			halt("FAIL\n");
	}
	halt("A\nPASS\n");
}

void boot(void)
{
	REG16(0xa4410008) = 0x20; /* SCIF Tx on */
	print("cITRON\n");

	/* A keeps the boot stack. Set up B as if it had been interrupted */
	saved[1] = &task_b_stack.initial;
	saved[1]->pc = (unsigned)task_b;
	saved[1]->sr = 0x40000000;

	REG8(0xa4490004) = 0;
	REG32(0xa4490008) = 244;    /* TCOR0 */
	REG32(0xa449000c) = 244;    /* TCNT0 */
	REG16(0xa4490010) = 0x23;   /* P/256, IRQ on underflow */
	REG16(0xa4080000) = 0xd000; /* TMU0 priority 13 */
	REG8(0xa40800d0) = 0x10;    /* unmask TMU0 */
	REG8(0xa4490004) = 1;
	enable(0x40000000u);
	task_a();
}
