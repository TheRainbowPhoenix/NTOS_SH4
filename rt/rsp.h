/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* @file expansion for short command lines. Double quotes group words. */

#ifndef SH4CC_RSP_H
#define SH4CC_RSP_H
#define RSP_CHARS 4096
#define RSP_WORDS 256
static char rsp_text[RSP_CHARS];
static char *rsp_words[RSP_WORDS];
static int rsp_count;
static int rsp_used;
static int diag_fd = 2; /* -E redirects diagnostics */
static void rsp_add(char *word)
{
	if (rsp_count < RSP_WORDS - 1)
		rsp_words[rsp_count++] = word;
}

static void rsp_read(char *name)
{
	int fd = open(name, 0, 0);
	int n, i, quoted;
	char *start;

	if (fd < 0)
	{
		rsp_add(name);
		return;
	}
	n = read(fd, rsp_text + rsp_used, RSP_CHARS - 1 - rsp_used);
	close(fd);
	if (n < 0)
		n = 0;
	start = rsp_text + rsp_used;
	i = 0;
	while (i < n)
	{
		while (i < n && (start[i] == ' ' || start[i] == '\t' || start[i] == '\r' ||
		                 start[i] == '\n'))
			i++;
		if (i >= n)
			break;
		quoted = start[i] == '"';
		if (quoted)
			i++;
		rsp_add(start + i);
		while (i < n && (quoted ? start[i] != '"'
		                        : !(start[i] == ' ' || start[i] == '\t' ||
		                            start[i] == '\r' || start[i] == '\n')))
			i++;
		if (i < n)
			start[i++] = 0;
	}
	start[n] = 0;
	rsp_used += n + 1;
}

/* Returns the expanded argv and stores the new count in rsp_count. */
static char **rsp_expand(int argc, char **argv)
{
	int i;

	rsp_count = 0;
	for (i = 0; i < argc; i++)
	{
		if (i > 0 && argv[i][0] == '@' && argv[i][1])
			rsp_read(argv[i] + 1);
		else if (i > 0 && argv[i][0] == '-' && argv[i][1] == 'E' && !argv[i][2] &&
		         i + 1 < argc)
		{
			diag_fd = open(argv[++i], OUTPUT_FLAGS, 438);
			if (diag_fd < 0)
				diag_fd = 2;
		}
		else
			rsp_add(argv[i]);
	}
	/* Pick up -E inside @files too */
	{
		int j = 0;
		for (i = 0; i < rsp_count; i++)
		{
			if (rsp_words[i][0] == '-' && rsp_words[i][1] == 'E' &&
			    !rsp_words[i][2] && i + 1 < rsp_count)
			{
				int fd = open(rsp_words[++i], OUTPUT_FLAGS, 438);
				if (fd >= 0)
					diag_fd = fd;
			}
			else
				rsp_words[j++] = rsp_words[i];
		}
		rsp_count = j;
	}
	rsp_words[rsp_count] = 0;
	return rsp_words;
}

static int tool_main(int argc, char **argv);
int main(int argc, char **argv)
{
	argv = rsp_expand(argc, argv);
	return tool_main(rsp_count, argv);
}
#endif
