/* cmd.exe: a native command prompt. It talks to the system only through
 * ntdll: no display, keyboard or file-system code of its own. */
#include <ntdll.h>

static const char *const commands[] = {
    "dir", "cd", "type", "copy", "del", "md", "cls", "ver", "mem", "ps", "kill", "drivers",
    "run", "objdir", "echo", "selftest", "nttest", "help", "exit", "reboot", "shutdown",
    "color", "mode", "date", "time", "icacls", "fsutil",
};

static HANDLE conIn, conOut;
static char cwd[128];                          /* "" or "\a\b" below drive: */
static char drive = 'C';
static ULONG errorLevel;
static int startColor = -1;

static void out(const char *s)
{
    IO_STATUS_BLOCK io;
    NtWriteFile(conOut, 0, 0, 0, &io, (PVOID)s, (ULONG)strlen(s), 0, 0);
}
static void print(const char *fmt, ...)
{
    char line[160];
    va_list ap;
    va_start(ap, fmt);
    rtl_vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    out(line);
}
static void fail(const char *what, NTSTATUS st)
{
    errorLevel = 1;
    if (st == STATUS_ACCESS_DENIED) out("Access is denied.\n");
    else print("%s failed (0x%08X)\n", what, st);
}

/* A path as typed -> an object-manager path. Handles X:, \, relative, . and ..
 * A path on another drive starts at that drive's root. */
static void resolve(const char *in, char *full, ULONG cap)
{
    char work[192], d = drive;
    if (in[0] && in[1] == ':') {
        d = (char)(in[0] >= 'a' && in[0] <= 'z' ? in[0] - 32 : in[0]);
        in += 2;
    }
    if (in[0] == '\\') rtl_strcpy(work, in, sizeof(work));
    else rtl_snprintf(work, sizeof(work), "%s\\%s", d == drive ? cwd : "", in);
    char norm[192];
    ULONG n = 0;
    const char *p = work;
    while (*p) {
        while (*p == '\\') p++;
        ULONG len = 0;
        while (p[len] && p[len] != '\\') len++;
        if (!len) break;
        if (len == 2 && p[0] == '.' && p[1] == '.') {
            while (n && norm[--n] != '\\') ;
        } else if (!(len == 1 && p[0] == '.') && n + len + 2 < sizeof(norm)) {
            norm[n++] = '\\';
            memcpy(norm + n, p, len);
            n += len;
        }
        p += len;
    }
    norm[n] = 0;
    rtl_snprintf(full, cap, "\\??\\%c:%s", d, n ? norm : "\\");
}
static NTSTATUS open_path(const char *path, ULONG disposition, ULONG options, HANDLE *h)
{
    WCHAR wide[192];
    UNICODE_STRING name;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK io;
    rtl_ansi_to_wide(wide, ARRAYSIZE(wide), path);
    RtlInitUnicodeString(&name, wide);
    InitializeObjectAttributes(&oa, &name, OBJ_CASE_INSENSITIVE, 0, 0);
    return NtCreateFile(h, GENERIC_READ | GENERIC_WRITE, &oa, &io, 0, 0, 0, disposition, options, 0, 0);
}
static ULONG query(ULONG class, void *buffer, ULONG size)
{
    ULONG used = 0;
    return NT_SUCCESS(NtQuerySystemInformation(class, buffer, size, &used)) ? used : 0;
}

static void cmd_ver(void)
{
    SYSTEM_BASIC_INFORMATION i;
    query(SystemBasicInformation, &i, sizeof(i));
    print("Neptune OS [Version 0.3.4]\n%s\n", i.BoardName);
}
static void cmd_dir(const char *arg)
{
    char path[192];
    HANDLE h;
    resolve(arg, path, sizeof(path));
    NTSTATUS st = open_path(path, FILE_OPEN, FILE_DIRECTORY_FILE, &h);
    if (!NT_SUCCESS(st)) { out("File Not Found\n"); return; }
    print(" Directory of %s\n\n", path + 4);
    ULONG files = 0, dirs = 0, bytes = 0;
    for (ULONG restart = TRUE;; restart = FALSE) {
        FILE_DIRECTORY_INFORMATION d;
        IO_STATUS_BLOCK io;
        char name[64];
        if (!NT_SUCCESS(NtQueryDirectoryFile(h, 0, 0, 0, &io, &d, sizeof(d), FileDirectoryInformation,
                                             TRUE, 0, restart))) break;
        rtl_wide_to_ansi(name, sizeof(name), d.FileName, d.FileNameLength / 2);
        if (d.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) print("<DIR>     %s\n", name), dirs++;
        else print("%8u  %s\n", d.EndOfFile, name), files++, bytes += d.EndOfFile;
    }
    print("  %u File(s) %u bytes\n  %u Dir(s)\n", files, bytes, dirs);
    NtClose(h);
}
static void cmd_cd(const char *arg)
{
    char path[192];
    HANDLE h;
    if (!*arg) { print("%c:%s\n", drive, cwd[0] ? cwd : "\\"); return; }
    resolve(arg, path, sizeof(path));
    if (!NT_SUCCESS(open_path(path, FILE_OPEN, FILE_DIRECTORY_FILE, &h))) {
        out("The system cannot find the path specified.\n");
        return;
    }
    NtClose(h);
    drive = path[4];
    rtl_strcpy(cwd, path[7] ? path + 6 : "", sizeof(cwd));
}
/* copies src to the handle dst until end of file */
static NTSTATUS pump(HANDLE src, HANDLE dst)
{
    static char buffer[512];
    IO_STATUS_BLOCK io;
    for (;;) {
        NTSTATUS st = NtReadFile(src, 0, 0, 0, &io, buffer, sizeof(buffer), 0, 0);
        if (st == STATUS_END_OF_FILE) return STATUS_SUCCESS;
        if (!NT_SUCCESS(st) || !io.Information) return st;
        st = NtWriteFile(dst, 0, 0, 0, &io, buffer, (ULONG)io.Information, 0, 0);
        if (!NT_SUCCESS(st)) return st;
    }
}
static void cmd_type(const char *arg)
{
    char path[192];
    HANDLE h;
    resolve(arg, path, sizeof(path));
    NTSTATUS st = open_path(path, FILE_OPEN, 0, &h);
    if (!NT_SUCCESS(st)) { out("The system cannot find the file specified.\n"); return; }
    st = pump(h, conOut);
    if (!NT_SUCCESS(st)) fail("TYPE", st);
    out("\n");
    NtClose(h);
}
static void cmd_copy(char *arg)
{
    char *second = arg;
    while (*second && *second != ' ') second++;
    if (*second) *second++ = 0;
    while (*second == ' ') second++;
    if (!*arg || !*second) { out("usage: COPY source target\n"); return; }
    char from[192], to[192];
    HANDLE in, o;
    resolve(arg, from, sizeof(from));
    resolve(second, to, sizeof(to));
    if (!rtl_stricmp(from, to)) { out("The file cannot be copied onto itself.\n"); return; }
    NTSTATUS st = open_path(from, FILE_OPEN, 0, &in);
    if (!NT_SUCCESS(st)) { fail("COPY", st); return; }
    st = open_path(to, FILE_OVERWRITE_IF, 0, &o);
    if (NT_SUCCESS(st)) st = pump(in, o), NtClose(o);
    NtClose(in);
    if (NT_SUCCESS(st)) out("        1 file(s) copied.\n");
    else fail("COPY", st);
}
static void cmd_del(const char *arg)
{
    char path[192];
    HANDLE h;
    IO_STATUS_BLOCK io;
    if (!*arg) { out("usage: DEL name\n"); return; }
    resolve(arg, path, sizeof(path));
    NTSTATUS st = open_path(path, FILE_OPEN, 0, &h);
    if (NT_SUCCESS(st)) {
        UCHAR remove = 1;
        st = NtSetInformationFile(h, &io, &remove, 1, FileDispositionInformation);
        NtClose(h);
    }
    if (!NT_SUCCESS(st)) fail("DEL", st);
}
static void cmd_md(const char *arg)
{
    char path[192];
    HANDLE h;
    if (!*arg) { out("usage: MD name\n"); return; }
    resolve(arg, path, sizeof(path));
    NTSTATUS st = open_path(path, FILE_CREATE, FILE_DIRECTORY_FILE, &h);
    if (NT_SUCCESS(st)) NtClose(h);
    else fail("MD", st);
}
static void cmd_mem(const char *arg)
{
    if (arg && (arg[0] == '-' || arg[0] == '/') && (arg[1] == 'c' || arg[1] == 'C')) {
        ULONG u[2];
        query(104, u, sizeof(u));
        print("Cleaned up: %u KiB free (was %u KiB)\n", u[0] * 4, u[1] * 4);
    }
    if (arg && (arg[0] == '-' || arg[0] == '/') && (arg[1] == 'l' || arg[1] == 'L')) {   /* low-water mark: the least memory free since the last look */
        ULONG u[2];
        u[0] = 1;
        query(106, u, sizeof(u));
        print("Lowest free memory since the last look: %u KiB\n", u[0] * 4);
        return;
    }
    SYSTEM_BASIC_INFORMATION i;
    query(SystemBasicInformation, &i, sizeof(i));
    ULONG k = i.PageSize / 1024;
    print("%6u KiB managed memory\n%6u KiB free\n%6u KiB used\n%6u KiB kernel image\n",
          i.PhysicalPages * k, i.FreePages * k, (i.PhysicalPages - i.FreePages) * k, i.KernelPages * k);
}
static void cmd_ps(void)
{
    static SYSTEM_PROCESS_ENTRY p[16];
    ULONG n = query(SystemProcessInformation, p, sizeof(p)) / sizeof(p[0]);
    out(" PID PPID Thr    Mem  Image\n");
    for (ULONG i = 0; i < n; i++)
        print("%4u %4u %3u %5uK  %s\n", p[i].ProcessId, p[i].ParentId, p[i].ThreadCount,
              p[i].PrivatePages * 4, p[i].ImageName);
}
static void cmd_drivers(void)
{
    static SYSTEM_MODULE_ENTRY m[32];
    ULONG n = query(SystemModuleInformation, m, sizeof(m)) / sizeof(m[0]);
    out("Base      Size    Module\n");
    for (ULONG i = 0; i < n; i++) print("%08X %6u  %s\n", m[i].Base, m[i].Size, m[i].Name);
}
/* KILL pid | name[.exe]: process ids are 4, 8, 12... as PS lists them. Killing
 * smss.exe stops the system, as a critical process does on NT. */
static void cmd_kill(const char *arg)
{
    static SYSTEM_PROCESS_ENTRY p[16];
    while (*arg == ' ' || *arg == '\t') arg++;
    if (!*arg) { out("usage: KILL pid | name\n"); return; }
    ULONG pid = 0, n = query(SystemProcessInformation, p, sizeof(p)) / sizeof(p[0]);
    if (*arg >= '0' && *arg <= '9') {
        while (*arg >= '0' && *arg <= '9') pid = pid * 10 + (ULONG)(*arg++ - '0');
    } else {
        char name[40];
        ULONG len = 0;
        while (arg[len] && arg[len] != ' ' && len < sizeof(name) - 5) name[len] = arg[len], len++;
        name[len] = 0;
        if (len < 4 || rtl_stricmp(name + len - 4, ".exe")) rtl_strcpy(name + len, ".exe", 5);
        for (ULONG i = 0; i < n && !pid; i++)
            if (!rtl_stricmp(p[i].ImageName, name)) pid = p[i].ProcessId;
        if (!pid) { print("No process named %s. PS lists them.\n", name); return; }
    }
    HANDLE h;
    NTSTATUS st = NtOpenProcess(&h, 0, 0, &pid);
    if (st == STATUS_INVALID_PARAMETER) { print("No process with id %u. PS lists them.\n", pid); return; }
    if (NT_SUCCESS(st)) {
        st = NtTerminateProcess(h, STATUS_UNSUCCESSFUL);
        NtClose(h);
    }
    if (!NT_SUCCESS(st)) fail("KILL", st);
}
/* runs an image to completion; its exit status becomes ERRORLEVEL */
static NTSTATUS launch(const char *path, const char *line)
{
    WCHAR image[192], command[CONSOLE_LINE_MAX];
    RTL_USER_PROCESS_INFORMATION child;
    rtl_ansi_to_wide(image, ARRAYSIZE(image), path);
    rtl_ansi_to_wide(command, ARRAYSIZE(command), line);
    char folder[200];
    WCHAR directory[200];
    rtl_snprintf(folder, sizeof(folder), "\\??\\%c:%s\\", drive, cwd);
    rtl_ansi_to_wide(directory, ARRAYSIZE(directory), folder);
    NTSTATUS st = RtlCreateUserProcess(image, command, directory, &child);
    if (!NT_SUCCESS(st)) return st;
    NtResumeThread(child.Thread, 0);
    NtWaitForSingleObject(child.Process, FALSE, 0);
    PROCESS_BASIC_INFORMATION pbi;
    errorLevel = 0;
    if (NT_SUCCESS(NtQueryInformationProcess(child.Process, 0, &pbi, sizeof(pbi), 0)))
        errorLevel = (ULONG)pbi.ExitStatus;
    NtClose(child.Thread);
    NtClose(child.Process);
    return st;
}
static void cmd_run(const char *arg)
{
    char path[192];
    char program[96];
    ULONG n = 0;
    if (!*arg) { out("usage: RUN program.exe [arguments]\n"); return; }
    while (arg[n] && arg[n] != ' ' && n < sizeof(program) - 1) { program[n] = arg[n]; n++; }
    program[n] = 0;
    resolve(program, path, sizeof(path));
    NTSTATUS st = launch(path, arg);
    if (!NT_SUCCESS(st)) fail("RUN", st);
}
/* a bare name: here, System32, \Tests, then H:; ".exe" may be left off */
static int program(const char *verb, const char *line)
{
    static const char *const folders[] = { "", "C:\\Windows\\System32\\", "C:\\TC\\BIN\\", "C:\\Tests\\", "H:\\" };
    char mk[128];
    if (!rtl_stricmp(verb, "make")) {                     /* MAKE is CC: it builds the project (or the one source) of the current folder */
        rtl_snprintf(mk, sizeof(mk), "cc%s", line + 4);
        verb = "cc"; line = mk;
    }
    ULONG n = (ULONG)strlen(verb);
    const char *suffix = n > 4 && !rtl_stricmp(verb + n - 4, ".exe") ? "" : ".exe";
    for (ULONG i = 0; i < ARRAYSIZE(folders); i++) {
        char name[96], path[192];
        HANDLE h;
        rtl_snprintf(name, sizeof(name), "%s%s%s", folders[i], verb, suffix);
        resolve(name, path, sizeof(path));
        if (!NT_SUCCESS(open_path(path, FILE_OPEN, 0, &h))) continue;
        NtClose(h);
        NTSTATUS st = launch(path, line);
        if (!NT_SUCCESS(st)) fail(verb, st);
        return 1;
    }
    return 0;
}
static void cmd_nttest(void)
{
    cmd_run("C:\\Windows\\System32\\nttest.exe");
}
static void cmd_objdir(const char *arg)
{
    WCHAR wide[96];
    UNICODE_STRING name;
    OBJECT_ATTRIBUTES oa;
    HANDLE h;
    char line[96];
    ULONG context = 0, length;
    rtl_ansi_to_wide(wide, ARRAYSIZE(wide), *arg ? arg : "\\??");
    RtlInitUnicodeString(&name, wide);
    InitializeObjectAttributes(&oa, &name, 0, 0, 0);
    NTSTATUS st = NtOpenDirectoryObject(&h, GENERIC_READ, &oa);
    if (!NT_SUCCESS(st)) { fail("OBJDIR", st); return; }
    for (ULONG restart = 1; NT_SUCCESS(NtQueryDirectoryObject(h, line, sizeof(line), 1, restart, &context, &length)); restart = 0)
        print("%s\n", line);
    NtClose(h);
}


/* ---- console ---- */
static NTSTATUS console(ULONG code, const void *in, ULONG inLength, void *outBuffer, ULONG outLength)
{
    IO_STATUS_BLOCK io;
    return NtDeviceIoControlFile(conOut, 0, 0, 0, &io, code, (PVOID)in, inLength, outBuffer, outLength);
}
static int hexDigit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    c |= 32;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}
static void color_help(void)
{
    out("Sets the console colours.\n\nCOLOR [attr]\n\n"
        "attr is two hex digits: background, then\nforeground (one digit: foreground on black).\n\n"
        "  0 Black    8 Gray\n  1 Blue     9 Light Blue\n  2 Green    A Light Green\n"
        "  3 Aqua     B Light Aqua\n  4 Red      C Light Red\n  5 Purple   D Light Purple\n"
        "  6 Yellow   E Light Yellow\n  7 White    F Bright White\n\n"
        "No argument restores the colours CMD started\nwith. Equal digits are refused (ERRORLEVEL 1).\n"
        "Example: COLOR fc\n");
}
static void cmd_color(const char *arg)
{
    int value = startColor;
    errorLevel = 0;
    if (*arg) {
        int first = hexDigit(arg[0]), second = first < 0 ? -1 : hexDigit(arg[1]);
        int digits = first < 0 ? 0 : second < 0 ? 1 : 2;
        const char *rest = arg + digits;
        while (*rest == ' ') rest++;
        if (!digits || *rest) { color_help(); errorLevel = 1; return; }
        value = digits == 2 ? first << 4 | second : first;
        if ((value >> 4) == (value & 15)) { errorLevel = 1; return; }
    }
    console(IOCTL_CONSOLE_SET_COLOR, &value, sizeof(value), 0, 0);
}
static void cmd_mode(const char *arg)
{
    CONSOLE_INFO i;
    errorLevel = 0;
    if ((arg[0] | 32) == 'f' && (arg[1] | 32) == 'o' && (arg[2] | 32) == 'n' && (arg[3] | 32) == 't' && arg[4] == '=') {
        int height = 0;
        for (const char *p = arg + 5; *p >= '0' && *p <= '9'; p++) height = height * 10 + *p - '0';
        if (!NT_SUCCESS(console(IOCTL_CONSOLE_SET_FONT, &height, sizeof(height), 0, 0)))
            out("Fonts are 8, 10 or 12 pixels high.\n"), errorLevel = 1;
        return;
    }
    if (*arg) { out("usage: MODE [FONT=8|10|12]\n"); errorLevel = 1; return; }
    if (NT_SUCCESS(console(IOCTL_CONSOLE_GET_INFO, 0, 0, &i, sizeof(i))))
        print("Status for device CON:\n    Lines:   %d\n    Columns: %d\n    Font:    8x%d\n    Colour:  %02x\n",
              i.Rows, i.Columns, i.FontHeight, i.Attribute);
}

/* ---- clock ---- */
static void cmd_clock(const char *arg, int date)
{
    static const char *const days[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    SYSTEM_TIMEOFDAY_LITE day;
    LARGE_INTEGER now;
    TIME_FIELDS t;
    int brief = arg[0] == '/' && (arg[1] | 32) == 't';
    errorLevel = 0;
    if (*arg && !brief) { print("%s is read only here; use %s /T\n", date ? "The date" : "The time", date ? "DATE" : "TIME"); errorLevel = 1; return; }
    if (!query(SystemTimeOfDayInformation, &day, sizeof(day)) || !NT_SUCCESS(NtQuerySystemTime(&now))) return;
    if (!day.HasRealTimeClock) {
        print("This board has no real-time clock driver.\nUp %u.%02u s (timer ticks).\n",
              day.UptimeMilliseconds / 1000, day.UptimeMilliseconds % 1000 / 10);
        errorLevel = 1;
        return;
    }
    RtlTimeToTimeFields(&now, &t);
    if (date) {
        if (brief) print("%s %02u/%02u/%u\n", days[t.Weekday], t.Month, t.Day, t.Year);
        else print("The current date is: %s %02u/%02u/%u\n", days[t.Weekday], t.Month, t.Day, t.Year);
    } else if (brief) print("%02u:%02u\n", t.Hour, t.Minute);
    else print("The current time is: %02u:%02u:%02u.%02u\n(RTC; up %u s by the TMU tick)\n",
               t.Hour, t.Minute, t.Second, t.Milliseconds / 10, day.UptimeMilliseconds / 1000);
}

/* ---- access control: the rights denied to Everyone, per file ---- */
static void rights(char *text, ULONG cap, ULONG mask)
{
    rtl_snprintf(text, cap, "%s%s%s", mask & ACL_DENY_READ ? "R," : "", mask & ACL_DENY_WRITE ? "W," : "",
                 mask & ACL_DENY_DELETE ? "D," : "");
    ULONG n = (ULONG)strlen(text);
    if (n) text[n - 1] = 0;
}
static ULONG parse_rights(const char *p)
{
    ULONG mask = 0;
    for (; *p; p++) {
        char c = (char)(*p | 32);
        if (c == 'r') mask |= ACL_DENY_READ;
        else if (c == 'w') mask |= ACL_DENY_WRITE;
        else if (c == 'd') mask |= ACL_DENY_DELETE;
        else if (c == 'f') mask |= ACL_DENY_ALL;
        else if (c == 'm') mask |= ACL_DENY_ALL;
        else if (c == 'x') continue;
        else if (*p != '(' && *p != ')' && *p != ',') return 0;
    }
    return mask;
}
static char *word(char **line)
{
    char *start = *line, *p = start;
    while (*p && *p != ' ') p++;
    if (*p) *p++ = 0;
    while (*p == ' ') p++;
    *line = p;
    return start;
}
static void cmd_icacls(char *arg)
{
    char *name = word(&arg), *verb = word(&arg), *who = word(&arg);
    char path[192];
    HANDLE h;
    SECURITY_DESCRIPTOR_LITE sd = { 0, 0 };
    errorLevel = 0;
    if (!*name) {
        out("ICACLS name\nICACLS name /deny  Everyone:(R|W|D|F)\nICACLS name /grant Everyone:(R|W|D|F)\nICACLS name /reset\n");
        return;
    }
    resolve(name, path, sizeof(path));
    NTSTATUS st = open_path(path, FILE_OPEN, 0, &h);
    if (!NT_SUCCESS(st)) { out("The system cannot find the file specified.\n"); errorLevel = 2; return; }
    st = NtQuerySecurityObject(h, 0, &sd, sizeof(sd), 0);
    if (!NT_SUCCESS(st)) {
        print("%s: this file system keeps no access control.\n", path + 4);
        errorLevel = 1;
        NtClose(h);
        return;
    }
    if (*verb) {
        ULONG mask = 0;
        int deny = !rtl_stricmp(verb, "/deny"), grant = !rtl_stricmp(verb, "/grant"), reset = !rtl_stricmp(verb, "/reset");
        if (deny || grant) {
            char *colon = who;
            while (*colon && *colon != ':') colon++;
            if (*colon) *colon++ = 0, mask = parse_rights(colon);
            if (rtl_stricmp(who, "Everyone")) { out("The only principal so far is Everyone.\n"); mask = 0; }
        }
        if (!reset && !mask) { out("Invalid parameter.\n"); errorLevel = 87; NtClose(h); return; }
        sd.Mode = reset ? 0 : deny ? sd.Mode | mask : sd.Mode & ~mask;
        st = NtSetSecurityObject(h, 0, &sd);
        if (!NT_SUCCESS(st)) fail("ICACLS", st);
        else print("processed file: %s\n", path + 4);
    } else {
        char denied[8], allowed[8];
        rights(denied, sizeof(denied), sd.Mode);
        rights(allowed, sizeof(allowed), ACL_DENY_ALL & ~sd.Mode);
        print("%s\n", path + 4);
        if (sd.Mode) print("    Everyone:(DENY)(%s)\n", denied);
        if (!sd.Mode) out("    Everyone:(F)\n");
        else if (allowed[0]) print("    Everyone:(%s)\n", allowed);
    }
    print("Successfully processed 1 files; Failed processing %u files\n", errorLevel ? 1 : 0);
    NtClose(h);
}
static void cmd_fsutil(const char *arg)
{
    HANDLE h;
    if (rtl_stricmp(arg, "fsinfo")) { out("usage: FSUTIL FSINFO\n"); return; }
    if (!NT_SUCCESS(open_path("\\Device\\Fugue0", FILE_OPEN, 0, &h))) {
        out("No fugue volume driver on this board.\nUnder a host OS its files are on H:\n");
        return;
    }
    NTSTATUS st = pump(h, conOut);
    if (!NT_SUCCESS(st)) fail("FSUTIL", st);
    NtClose(h);
}
/* %ERRORLEVEL% */
static void cmd_echo(const char *arg)
{
    for (const char *p = arg; *p;) {
        char name[14];
        ULONG n = 0;
        while (n < 12 && p[n]) name[n] = p[n], n++;
        name[n] = 0;
        if (n == 12 && !rtl_stricmp(name, "%ERRORLEVEL%")) {
            print("%u", errorLevel);
            p += 12;
        } else {
            char one[2] = { *p++, 0 };
            out(one);
        }
    }
    out("\n");
}

/* ---- SELFTEST: touch each native API family once ---- */
static void check(const char *what, int ok) { print("  %-34s %s\n", what, ok ? "ok" : "FAILED"); }
static void cmd_selftest(void)
{
    /* virtual memory */
    PVOID base = 0;
    SIZE_T size = 5000;
    NTSTATUS st = NtAllocateVirtualMemory(NtCurrentProcess(), &base, 0, &size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    check("NtAllocateVirtualMemory", NT_SUCCESS(st) && size == 8192);
    if (NT_SUCCESS(st)) {
        size = 0;
        check("NtFreeVirtualMemory", NT_SUCCESS(NtFreeVirtualMemory(NtCurrentProcess(), &base, &size, MEM_RELEASE)));
    }
    /* sections: two views share pages */
    HANDLE section;
    LARGE_INTEGER max;
    max.QuadPart = 0;
    max.u.Low = 4096;
    st = NtCreateSection(&section, 0, 0, &max, PAGE_READWRITE, 0, 0);
    check("NtCreateSection", NT_SUCCESS(st));
    if (NT_SUCCESS(st)) {
        PVOID a = 0, b = 0;
        SIZE_T view = 0;
        NTSTATUS s1 = NtMapViewOfSection(section, NtCurrentProcess(), &a, 0, 0, 0, &view, 1, 0, PAGE_READWRITE);
        NTSTATUS s2 = NtMapViewOfSection(section, NtCurrentProcess(), &b, 0, 0, 0, &view, 1, 0, PAGE_READWRITE);
        if (NT_SUCCESS(s1) && NT_SUCCESS(s2)) *(volatile ULONG *)a = 0x4E455054;
        check("NtMapViewOfSection", NT_SUCCESS(s1) && NT_SUCCESS(s2) && *(volatile ULONG *)b == 0x4E455054);
        NtUnmapViewOfSection(NtCurrentProcess(), a);
        NtUnmapViewOfSection(NtCurrentProcess(), b);
        NtClose(section);
    }
    /* object directories and links */
    UNICODE_STRING name, target;
    OBJECT_ATTRIBUTES oa;
    HANDLE dir = 0, link = 0;
    RtlInitUnicodeString(&name, L"\\BaseNamedObjects\\Test");
    InitializeObjectAttributes(&oa, &name, 0, 0, 0);
    st = NtCreateDirectoryObject(&dir, GENERIC_WRITE, &oa);
    check("NtCreateDirectoryObject", NT_SUCCESS(st) || st == STATUS_OBJECT_NAME_COLLISION);
    RtlInitUnicodeString(&name, L"\\??\\T:");
    RtlInitUnicodeString(&target, L"\\??\\C:\\Windows");
    InitializeObjectAttributes(&oa, &name, 0, 0, 0);
    st = NtCreateSymbolicLinkObject(&link, GENERIC_WRITE, &oa, &target);
    HANDLE f;
    check("NtCreateSymbolicLinkObject", (NT_SUCCESS(st) || st == STATUS_OBJECT_NAME_COLLISION) &&
          NT_SUCCESS(open_path("\\??\\T:\\System32\\smss.exe", FILE_OPEN, 0, &f)) && NT_SUCCESS(NtClose(f)));
    NtClose(link);
    NtClose(dir);
    /* registry */
    HANDLE key;
    RtlInitUnicodeString(&name, L"\\Registry\\Machine\\System\\Control\\Test");
    InitializeObjectAttributes(&oa, &name, 0, 0, 0);
    st = NtCreateKey(&key, 0, &oa, 0, 0, 0, 0);
    int good = NT_SUCCESS(st);
    if (good) {
        UNICODE_STRING value;
        ULONG data = 1234, length;
        KEY_VALUE_INFO info;
        RtlInitUnicodeString(&value, L"Answer");
        good = NT_SUCCESS(NtSetValueKey(key, &value, 0, REG_DWORD, &data, 4)) &&
               NT_SUCCESS(NtQueryValueKey(key, &value, 0, &info, sizeof(info), &length)) &&
               info.Type == REG_DWORD && *(ULONG *)info.Data == 1234;
        NtClose(key);
    }
    check("NtCreateKey / Set / QueryValueKey", good);
    check("NtOpenKey", NT_SUCCESS(NtOpenKey(&key, 0, &oa)) && NT_SUCCESS(NtClose(key)));
    /* ports */
    HANDLE port, client = 0;
    RtlInitUnicodeString(&name, L"\\BaseNamedObjects\\TestPort");
    InitializeObjectAttributes(&oa, &name, 0, 0, 0);
    good = NT_SUCCESS(NtAlpcCreatePort(&port, &oa, 0));
    check("NtAlpcCreatePort", good);
    if (good) {
        static PORT_MESSAGE sent, got;
        sent.DataLength = 4;
        memcpy(sent.Data, "ping", 4);
        good = NT_SUCCESS(NtConnectPort(&client, &name, 0, 0, 0, 0, 0, 0)) &&
               NT_SUCCESS(NtRequestPort(client, &sent)) &&
               NT_SUCCESS(NtReplyWaitReceivePort(port, 0, 0, &got)) && !memcmp(got.Data, "ping", 4);
        check("NtConnectPort and a message", good);
        NtClose(client);
        NtClose(port);
    }
    /* security */
    HANDLE token = 0;
    TOKEN_USER_LITE user;
    ULONG length;
    good = NT_SUCCESS(NtOpenProcessToken(NtCurrentProcess(), 0, &token)) &&
           NT_SUCCESS(NtQueryInformationToken(token, TokenUser, &user, sizeof(user), &length)) && user.IsAdmin;
    check("NtQueryInformationToken", good);
    NtClose(token);
    HANDLE event;
    good = NT_SUCCESS(NtCreateEvent(&event, 0, 0, NotificationEvent, FALSE));
    if (good) {
        SECURITY_DESCRIPTOR_LITE sd = { 0, 3 };
        check("NtSetSecurityObject", NT_SUCCESS(NtSetSecurityObject(event, 0, &sd)));
        NtSetEvent(event, 0);
        check("NtSetEvent / NtWaitForSingleObject", NtWaitForSingleObject(event, FALSE, 0) == STATUS_SUCCESS);
        NtClose(event);
    }
    check("NtCreatePagingFile (stub)", NtCreatePagingFile(0, 0, 0, 0) == STATUS_NOT_IMPLEMENTED);
}

static void cmd_help(void)
{
    out("DIR CD TYPE COPY DEL MD CLS VER MEM PS\n"
        "KILL DRIVERS RUN OBJDIR ECHO SELFTEST\n"
        "COLOR MODE DATE TIME ICACLS FSUTIL\n"
        "NTTEST HELP EXIT REBOOT SHUTDOWN\n"
        "Programs run by name: tvdemo, mmtest...\n");
}
static void execute(char *line);
/* "cmd args > file" and ">> file" for the built-in commands. A program does the same itself (its runtime parses
 * the redirection in the command line it is given), so those lines are passed through untouched. */
static int is_builtin(const char *line)
{
    char verb[16];
    ULONG n = 0, i;
    while (line[n] && line[n] != ' ' && line[n] != '>' && line[n] != '\\' && line[n] != '.' && n < sizeof(verb) - 1) { verb[n] = line[n]; n++; }
    verb[n] = 0;
    for (i = 0; i < ARRAYSIZE(commands); i++) if (!rtl_stricmp(verb, commands[i])) return 1;
    return 0;
}
static int redirected(char *line)
{
    char *p = line, name[96], path[192];
    int quote = 0, append = 0;
    ULONG n = 0;
    HANDLE h, saved;
    NTSTATUS st;
    for (; *p; p++) {
        if (*p == '"') quote = !quote;
        else if (*p == '>' && !quote) break;
    }
    if (*p != '>' || !is_builtin(line)) return 0;
    {
        char *q = p + 1, *rest;
        if (*q == '>') { append = 1; q++; }
        while (*q == ' ') q++;
        while (*q && *q != ' ' && n < sizeof(name) - 1) name[n++] = *q++;
        name[n] = 0;
        rest = q;
        while (*rest == ' ') rest++;
        *p = 0;                                      /* the command ends where the redirection starts */
        while (p > line && p[-1] == ' ') *--p = 0;
        if (*rest) { /* text after the file name is dropped, as the old cmd did for its own arguments */ }
    }
    if (!name[0]) { out("The syntax of the command is incorrect.\n"); errorLevel = 1; return 1; }
    resolve(name, path, sizeof(path));
    st = open_path(path, append ? FILE_OPEN_IF : FILE_OVERWRITE_IF, 0, &h);
    if (!NT_SUCCESS(st)) { fail("redirect", st); return 1; }
    if (append) {
        int info[3];
        IO_STATUS_BLOCK io;
        if (NT_SUCCESS(NtQueryInformationFile(h, &io, info, 12, 5))) {
            int end = info[1];
            NtSetInformationFile(h, &io, &end, 4, 14);
        }
    }
    saved = conOut;
    conOut = h;
    execute(line);
    conOut = saved;
    NtClose(h);
    return 1;
}
static void execute(char *line)
{
    char *arg = line;
    if (redirected(line)) return;
    {   /* a program given by path: \TC\BIN\CC.EXE, C:\X.EXE, .\x, ..\x (used to be dropped silently) */
        ULONG t = 0;
        while (line[t] && line[t] != ' ') t++;
        if (t > 2 && (line[0] == '\\' || line[1] == ':' || line[0] == '.')) {
            char name[96];
            if (t >= sizeof(name)) t = sizeof(name) - 1;
            memcpy(name, line, t);
            name[t] = 0;
            if (!program(name, line)) {
                print("'%s' is not recognized as a command\nor program.\n", name);
                errorLevel = 9009;
            }
            return;
        }
    }
    while (*arg && *arg != ' ' && *arg != '\\' && !(*arg == '.' && arg != line && rtl_stricmp(arg, ".exe"))) arg++;
    char verb[16];
    ULONG n = (ULONG)(arg - line);
    if (!n) return;
    if (n == 2 && line[1] == ':' && !line[2]) { cmd_cd(line); return; }     /* "H:" */
    if (n >= sizeof(verb)) n = sizeof(verb) - 1;
    memcpy(verb, line, n);
    verb[n] = 0;
    while (*arg == ' ') arg++;
    if (!rtl_stricmp(verb, "dir")) cmd_dir(arg);
    else if (!rtl_stricmp(verb, "cd")) cmd_cd(arg);
    else if (!rtl_stricmp(verb, "type")) cmd_type(arg);
    else if (!rtl_stricmp(verb, "copy")) cmd_copy(arg);
    else if (!rtl_stricmp(verb, "del")) cmd_del(arg);
    else if (!rtl_stricmp(verb, "md") || !rtl_stricmp(verb, "mkdir")) cmd_md(arg);
    else if (!rtl_stricmp(verb, "cls")) {
        IO_STATUS_BLOCK io;
        NtDeviceIoControlFile(conOut, 0, 0, 0, &io, IOCTL_CONSOLE_CLEAR, 0, 0, 0, 0);
    } else if (!rtl_stricmp(verb, "ver")) cmd_ver();
    else if (!rtl_stricmp(verb, "mem")) cmd_mem(arg);
    else if (!rtl_stricmp(verb, "ps")) cmd_ps();
    else if (!rtl_stricmp(verb, "drivers")) cmd_drivers();
    else if (!rtl_stricmp(verb, "kill")) cmd_kill(arg);
    else if (!rtl_stricmp(verb, "run")) cmd_run(arg);
    else if (!rtl_stricmp(verb, "nttest")) cmd_nttest();
    else if (!rtl_stricmp(verb, "objdir")) cmd_objdir(arg);
    else if (!rtl_stricmp(verb, "echo")) cmd_echo(arg);
    else if (!rtl_stricmp(verb, "color")) cmd_color(arg);
    else if (!rtl_stricmp(verb, "mode")) cmd_mode(arg);
    else if (!rtl_stricmp(verb, "date")) cmd_clock(arg, 1);
    else if (!rtl_stricmp(verb, "time")) cmd_clock(arg, 0);
    else if (!rtl_stricmp(verb, "icacls")) cmd_icacls(arg);
    else if (!rtl_stricmp(verb, "fsutil")) cmd_fsutil(arg);
    else if (!rtl_stricmp(verb, "selftest")) cmd_selftest();
    else if (!rtl_stricmp(verb, "help")) cmd_help();
    else if (!rtl_stricmp(verb, "exit")) NtTerminateProcess(NtCurrentProcess(), STATUS_SUCCESS);
    else if (!rtl_stricmp(verb, "reboot")) NtShutdownSystem(ShutdownReboot);
    else if (!rtl_stricmp(verb, "shutdown")) NtShutdownSystem(ShutdownNoReboot);
    else if (!program(verb, line)) {
        print("'%s' is not recognized as a command\nor program.\n", verb);
        errorLevel = 9009;
    }
}
/* ---- Tab completion ---- */
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

typedef struct {
    const char *prefix;
    ULONG prefixLength, matches, common;
    char first[64];
    int directory, list;
} COMPLETION;

static void candidate(COMPLETION *c, const char *name, int directory)
{
    for (ULONG i = 0; i < c->prefixLength; i++)
        if (lower(name[i]) != lower(c->prefix[i])) return;
    if (c->list) { print("%s%s  ", name, directory ? "\\" : ""); return; }
    if (!c->matches++) {
        rtl_strcpy(c->first, name, sizeof(c->first));
        c->common = (ULONG)strlen(c->first);
        c->directory = directory;
    } else {
        ULONG n = 0;
        while (n < c->common && lower(c->first[n]) == lower(name[n])) n++;
        c->common = n;
    }
}
static void candidates(COMPLETION *c, const char *folder, int commandsToo)
{
    for (ULONG i = 0; commandsToo && i < ARRAYSIZE(commands); i++) candidate(c, commands[i], 0);
    char path[192];
    HANDLE h;
    resolve(folder, path, sizeof(path));
    if (!NT_SUCCESS(open_path(path, FILE_OPEN, FILE_DIRECTORY_FILE, &h))) return;
    for (ULONG restart = TRUE;; restart = FALSE) {
        FILE_DIRECTORY_INFORMATION d;
        IO_STATUS_BLOCK io;
        char name[64];
        if (!NT_SUCCESS(NtQueryDirectoryFile(h, 0, 0, 0, &io, &d, sizeof(d), FileDirectoryInformation,
                                             TRUE, 0, restart))) break;
        rtl_wide_to_ansi(name, sizeof(name), d.FileName, d.FileNameLength / 2);
        candidate(c, name, (d.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
    }
    NtClose(h);
}
/* Completes the word that ends at the cursor; 1 if a list was printed. */
static int complete(CONSOLE_LINE *line)
{
    ULONG word = line->Cursor, leaf;
    while (word && line->Text[word - 1] != ' ') word--;
    for (leaf = line->Cursor; leaf > word; leaf--)
        if (line->Text[leaf - 1] == '\\' || line->Text[leaf - 1] == ':') break;
    char folder[CONSOLE_LINE_MAX], prefix[CONSOLE_LINE_MAX];
    memcpy(folder, line->Text + word, leaf - word);
    folder[leaf - word] = 0;
    memcpy(prefix, line->Text + leaf, line->Cursor - leaf);
    prefix[line->Cursor - leaf] = 0;
    COMPLETION c = { .prefix = prefix, .prefixLength = line->Cursor - leaf };
    int commandsToo = !word && leaf == word;
    candidates(&c, folder, commandsToo);
    if (!c.matches) return 0;
    char replacement[66];
    ULONG n = c.matches == 1 ? (ULONG)strlen(c.first) : c.common;
    memcpy(replacement, c.first, n);
    if (c.matches == 1) replacement[n++] = c.directory ? '\\' : ' ';
    else if (n == c.prefixLength) {         /* nothing to add: show the choices */
        out("\n");
        c.list = 1;
        candidates(&c, folder, commandsToo);
        out("\n");
        return 1;
    }
    ULONG tail = line->Length - line->Cursor;
    if (leaf + n + tail >= CONSOLE_LINE_MAX) return 0;
    memmove(line->Text + leaf + n, line->Text + line->Cursor, tail);
    memcpy(line->Text + leaf, replacement, n);
    line->Cursor = leaf + n;
    line->Length = leaf + n + tail;
    return 0;
}
static void prompt(void) { print("%c:%s>", drive, cwd[0] ? cwd : "\\"); }
/* a line, edited by the console and completed by us */
static int read_line(char *text)
{
    static CONSOLE_LINE line;
    IO_STATUS_BLOCK io;
    line.Length = line.Cursor = 0;
    for (;;) {
        if (!NT_SUCCESS(NtDeviceIoControlFile(conIn, 0, 0, 0, &io, IOCTL_CONSOLE_READLINE,
                                              &line, sizeof(line), &line, sizeof(line)))) return 0;
        if (line.Terminator != '\t') break;
        if (complete(&line)) prompt();
    }
    memcpy(text, line.Text, line.Length);
    text[line.Length] = 0;
    return 1;
}

void NtProcessStartup(PEB_LITE *Peb)
{
    cwd[0] = 0;
    if (!NT_SUCCESS(open_path("\\??\\CONIN$", FILE_OPEN, 0, &conIn)) ||
        !NT_SUCCESS(open_path("\\??\\CONOUT$", FILE_OPEN, 0, &conOut)))
        NtTerminateProcess(NtCurrentProcess(), STATUS_UNSUCCESSFUL);
    /* "CMD /C command": run it and exit with its ERRORLEVEL (what system() uses) */
    {
        const WCHAR *w = Peb ? Peb->CommandLine : 0;
        char one[CONSOLE_LINE_MAX];
        ULONG i = 0;
        while (w && w[i] && i < sizeof(one) - 1) { one[i] = (char)w[i]; i++; }
        one[i] = 0;
        const char *p = one;
        while (*p == ' ') p++;
        while (*p && *p != ' ') p++;            /* the verb: cmd */
        while (*p == ' ') p++;
        if ((p[0] == '/' || p[0] == '-') && (p[1] == 'c' || p[1] == 'C') && p[2] == ' ') {
            char line[CONSOLE_LINE_MAX];
            const WCHAR *d = Peb->CurrentDirectory;   /* \??\C:\dir\ : the caller's folder */
            if (d[0] == '\\' && d[1] == '?' && d[2] == '?' && d[3] == '\\' && d[5] == ':') {
                ULONG k = 0, j = 6;
                drive = (char)d[4];
                while (d[j] && k < sizeof(cwd) - 1) cwd[k++] = (char)d[j++];
                while (k && cwd[k - 1] == '\\') k--;
                cwd[k] = 0;
            }
            rtl_strcpy(line, p + 3, sizeof(line));
            execute(line);
            NtTerminateProcess(NtCurrentProcess(), (NTSTATUS)errorLevel);
        }
    }
    out("\nNeptune OS [Version 0.3.4]\n(c) Phoebe. All rights reserved.\n\n");
    CONSOLE_INFO info;
    if (NT_SUCCESS(console(IOCTL_CONSOLE_GET_INFO, 0, 0, &info, sizeof(info)))) startColor = info.Attribute;
    for (;;) {
        char line[CONSOLE_LINE_MAX];
        prompt();
        if (!read_line(line)) break;
        ULONG n = (ULONG)strlen(line);
        while (n && line[n - 1] == ' ') n--;
        line[n] = 0;
        execute(line);
    }
    NtTerminateProcess(NtCurrentProcess(), STATUS_SUCCESS);
}
