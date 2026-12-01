/* NTTEST.EXE: runs the programs in C:\Tests and compares each exit status.
 * NTTEST is also "the launcher" for the NTOS serial hand-off tests. */
#include <ntdll.h>

static HANDLE conOut;
static void print(const char *fmt, ...)
{
    char line[128];
    IO_STATUS_BLOCK io;
    va_list ap;
    va_start(ap, fmt);
    rtl_vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    NtWriteFile(conOut, 0, 0, 0, &io, line, (ULONG)strlen(line), 0, 0);
}
/* C:\Tests, or the host drive on a board whose image leaves the tests out */
static NTSTATUS run(const char *name)
{
    char path[96];
    WCHAR image[96];
    RTL_USER_PROCESS_INFORMATION child;
    NTSTATUS st = STATUS_OBJECT_NAME_NOT_FOUND;
    static const char *const folders[] = { "C:\\Tests\\", "H:\\" };
    for (ULONG i = 0; i < ARRAYSIZE(folders); i++) {
        rtl_snprintf(path, sizeof(path), "\\??\\%s%s", folders[i], name);
        rtl_ansi_to_wide(image, ARRAYSIZE(image), path);
        st = RtlCreateUserProcess(image, L"test", L"\\??\\C:\\Tests", &child);
        if (st != STATUS_OBJECT_NAME_NOT_FOUND && st != STATUS_OBJECT_PATH_NOT_FOUND) break;
    }
    if (!NT_SUCCESS(st)) return st;
    NtResumeThread(child.Thread, 0);
    NtWaitForSingleObject(child.Process, FALSE, 0);
    PROCESS_BASIC_INFORMATION info;
    ULONG n;
    st = NtQueryInformationProcess(child.Process, ProcessBasicInformation, &info, sizeof(info), &n);
    if (NT_SUCCESS(st)) st = info.ExitStatus;
    NtClose(child.Thread);
    NtClose(child.Process);
    return st;
}
/* the program a finished test asked to be started, if any */
static int pending(char *next, ULONG cap)
{
    UNICODE_STRING name, value;
    OBJECT_ATTRIBUTES oa;
    HANDLE key;
    KEY_VALUE_INFO info;
    ULONG n;
    RtlInitUnicodeString(&name, L"\\Registry\\Machine\\System\\Control\\NtosLaunch");
    InitializeObjectAttributes(&oa, &name, 0, 0, 0);
    if (!NT_SUCCESS(NtOpenKey(&key, 0, &oa))) return 0;
    RtlInitUnicodeString(&value, L"Next");
    int found = NT_SUCCESS(NtQueryValueKey(key, &value, 0, &info, sizeof(info), &n)) && info.DataLength > 1;
    if (found) {
        const char *path = (const char *)info.Data, *leaf = path;
        for (const char *p = path; *p; p++)
            if (*p == '\\') leaf = p + 1;
        rtl_strcpy(next, leaf, cap);
        NtSetValueKey(key, &value, 0, REG_SZ, "", 1);
    }
    NtClose(key);
    return found;
}

static const struct { const char *name; ULONG expected; } tests[] = {
    { "mmtest.exe",    0x4D4D0060u }, { "mmrotest.exe",  0x4D520010u },
    { "vmtest.exe",    0x564D0010u }, { "nativevm.exe",  0x4E560010u },
    { "mmreuse.exe",   0x4D444331u }, { "mmstress.exe",  0x4D535431u },
    { "obtest.exe",    0x0B0B0010u }, { "evtest.exe",    0xE7000010u },
    { "pooltest.exe",  0x50010200u }, { "iotest.exe",    0x10F00010u },
    { "proctest.exe",  0x70010001u }, { "procnext.exe",  0x70020002u },
    { "procfinal.exe", 0x70030003u }, { "rofault.exe",   0xC0000005u },
    { "gonefault.exe", 0xC0000005u },
};

/* ---- checks of what 0.2.1 added, done from here ---- */
static ULONG featurePassed, featureRan;
static void feature(const char *what, int ok)
{
    print("  %-14s %s\n", what, ok ? "ok" : "FAILED");
    featureRan++;
    featurePassed += ok != 0;
}
static int open_as(PCWSTR path, ULONG disposition, HANDLE *h)
{
    UNICODE_STRING name;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK io;
    RtlInitUnicodeString(&name, path);
    InitializeObjectAttributes(&oa, &name, OBJ_CASE_INSENSITIVE, 0, 0);
    return NT_SUCCESS(NtCreateFile(h, GENERIC_READ | GENERIC_WRITE, &oa, &io, 0, 0, 0, disposition, 0, 0, 0));
}
static void check_heap(void)
{
    PVOID heap = RtlCreateHeap(0, 0, 8192, 0, 0, 0), block[16];
    int good = heap != 0;
    for (int i = 0; good && i < 16; i++) {
        block[i] = RtlAllocateHeap(heap, HEAP_ZERO_MEMORY, 100u + (ULONG)i * 40);
        good = block[i] && !*(UCHAR *)block[i];
        if (good) memset(block[i], i + 1, 100u + (ULONG)i * 40);
    }
    for (int i = 0; good && i < 16; i += 2) good = RtlFreeHeap(heap, 0, block[i]);
    for (int i = 1; good && i < 16; i += 2)
        good = *(UCHAR *)block[i] == i + 1 && RtlFreeHeap(heap, 0, block[i]);
    PVOID big = good ? RtlAllocateHeap(heap, 0, 20000) : 0;   /* grows */
    good = big != 0;
    if (heap) RtlDestroyHeap(heap);
    feature("heap", good);
}
static void check_strings(void)
{
    ANSI_STRING a, back;
    UNICODE_STRING u, same;
    WCHAR wide[16];
    char narrow[16];
    RtlInitAnsiString(&a, "Neptune");
    u.Buffer = wide, u.MaximumLength = sizeof(wide), u.Length = 0;
    back.Buffer = narrow, back.MaximumLength = sizeof(narrow), back.Length = 0;
    RtlInitUnicodeString(&same, L"NEPTUNE");
    int good = NT_SUCCESS(RtlAnsiStringToUnicodeString(&u, &a, FALSE)) &&
               RtlEqualUnicodeString(&u, &same, TRUE) && !RtlEqualUnicodeString(&u, &same, FALSE) &&
               NT_SUCCESS(RtlUnicodeStringToAnsiString(&back, &u, FALSE)) && !strcmp(narrow, "Neptune");
    feature("rtl strings", good);
}
static void check_dll(void)
{
    UNICODE_STRING name;
    ANSI_STRING symbol;
    PVOID dll = 0, address = 0;
    RtlInitUnicodeString(&name, L"\\??\\C:\\Windows\\System32\\testdll.dll");
    NTSTATUS st = LdrLoadDll(0, 0, &name, &dll);
    int good = NT_SUCCESS(st);
    if (good) {
        RtlInitAnsiString(&symbol, "TestAdd");
        good = NT_SUCCESS(LdrGetProcedureAddress(dll, &symbol, 0, &address)) &&
               ((ULONG (*)(ULONG, ULONG))address)(40, 2) == 42;
        RtlInitAnsiString(&symbol, "TestNameLength");
        good = good && NT_SUCCESS(LdrGetProcedureAddress(dll, &symbol, 0, &address)) &&
               ((ULONG (*)(ULONG))address)(3) == 5;
        RtlInitAnsiString(&symbol, "Missing");
        good = good && LdrGetProcedureAddress(dll, &symbol, 0, &address) == STATUS_PROCEDURE_NOT_FOUND;
        good = NT_SUCCESS(LdrUnloadDll(dll)) && good;
    }
    feature("LdrLoadDll", good);
}
static void check_security(void)
{
    HANDLE h;
    IO_STATUS_BLOCK io;
    SECURITY_DESCRIPTOR_LITE deny = { 0, ACL_DENY_WRITE }, none = { 0, 0 }, got = { 0, 99 };
    char byte = 'x';
    int good = open_as(L"\\??\\C:\\acltest.txt", FILE_OVERWRITE_IF, &h);
    if (good) {
        good = NT_SUCCESS(NtWriteFile(h, 0, 0, 0, &io, &byte, 1, 0, 0)) &&
               NT_SUCCESS(NtSetSecurityObject(h, 0, &deny)) &&
               NtWriteFile(h, 0, 0, 0, &io, &byte, 1, 0, 0) == STATUS_ACCESS_DENIED &&
               NT_SUCCESS(NtQuerySecurityObject(h, 0, &got, sizeof(got), 0)) && got.Mode == ACL_DENY_WRITE &&
               NT_SUCCESS(NtSetSecurityObject(h, 0, &none)) &&
               NT_SUCCESS(NtWriteFile(h, 0, 0, 0, &io, &byte, 1, 0, 0));
        UCHAR remove = 1;
        NtSetInformationFile(h, &io, &remove, 1, FileDispositionInformation);
        NtClose(h);
    }
    feature("file ACL", good);
}
static void check_clock(void)
{
    SYSTEM_TIMEOFDAY_LITE day;
    LARGE_INTEGER first, second, wait;
    TIME_FIELDS t;
    ULONG used, before;
    int good = NT_SUCCESS(NtQuerySystemInformation(SystemTimeOfDayInformation, &day, sizeof(day), &used));
    before = day.UptimeMilliseconds;
    wait.QuadPart = -2000000;                   /* 200 ms by the TMU tick */
    NtQuerySystemTime(&first);
    NtDelayExecution(FALSE, &wait);
    NtQuerySystemTime(&second);
    good = good && NT_SUCCESS(NtQuerySystemInformation(SystemTimeOfDayInformation, &day, sizeof(day), &used)) &&
           day.UptimeMilliseconds - before >= 200 && second.QuadPart > first.QuadPart;
    feature("timer (TMU)", good);
    if (!day.HasRealTimeClock) {
        print("  %-14s none on this board\n", "RTC");
        return;
    }
    RtlTimeToTimeFields(&second, &t);
    feature("RTC date", t.Year >= 2000 && t.Month >= 1 && t.Month <= 12);
}

void NtProcessStartup(PEB_LITE *Peb)
{
    UNREFERENCED(Peb);
    UNICODE_STRING name;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK io;
    RtlInitUnicodeString(&name, L"\\??\\CONOUT$");
    InitializeObjectAttributes(&oa, &name, 0, 0, 0);
    if (!NT_SUCCESS(NtCreateFile(&conOut, GENERIC_WRITE, &oa, &io, 0, 0, 0, FILE_OPEN, 0, 0, 0)))
        NtTerminateProcess(NtCurrentProcess(), STATUS_UNSUCCESSFUL);
    ULONG passed = 0, ran = 0;
    char chained[32] = "";
    for (ULONG i = 0; i < ARRAYSIZE(tests); i++) {
        /* a hand-off must ask for exactly the next one in the list */
        if (chained[0] && rtl_stricmp(chained, tests[i].name))
            print("  hand-off asked for %s, not %s: FAILED\n", chained, tests[i].name);
        chained[0] = 0;
        NTSTATUS st = run(tests[i].name);
        int ok = (ULONG)st == tests[i].expected;
        print("  %-14s %08X %s\n", tests[i].name, st, ok ? "ok" : "FAILED");
        if (!ok) print("  %-14s %08X expected\n", "", tests[i].expected);
        if (!ok && st == STATUS_NO_MEMORY) print("  %-14s not enough free memory on this board\n", "");
        if (st == STATUS_OBJECT_NAME_NOT_FOUND) print("  %-14s copy it next to NEPTUNE.IMG\n", "");
        ran++;
        passed += ok;
        pending(chained, sizeof(chained));
    }
    check_heap();
    check_strings();
    check_dll();
    check_security();
    check_clock();
    ran += featureRan;
    passed += featurePassed;
    print("NTTEST: %u of %u passed\n", passed, ran);
    NtTerminateProcess(NtCurrentProcess(), passed == ran ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL);
}
