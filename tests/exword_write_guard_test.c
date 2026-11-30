#include <assert.h>
#include <stdio.h>
#include "../exword/write_guard.h"
int main(void)
{
    const char *r = "\\\\drv0\\NTOSH\\_CONTENT";
    assert(ntos_exword_writable_path(r, "\\\\drv0\\NTOSH\\_CONTENT\\TRY.OBJ"));
    assert(ntos_exword_writable_path(r, "\\\\drv0\\NTOSH\\_CONTENT\\TRY.EXE"));
    assert(!ntos_exword_writable_path(r, "\\\\drv0\\NTOSH\\_CONTENT\\ntos_sh.D01"));
    assert(!ntos_exword_writable_path(r, "\\\\drv0\\NTOSH\\_CONTENT\\diction.htm"));
    assert(!ntos_exword_writable_path(r, "\\\\drv0\\NTOSH\\_CONTENT\\fileinfo.cji"));
    assert(!ntos_exword_writable_path(r, "\\\\drv0\\NTOSH\\_CONTENT\\sub\\a.obj"));
    assert(!ntos_exword_writable_path(r, "\\\\drv0\\NTOSH\\a.obj"));
    assert(!ntos_exword_writable_path(r, "\\\\drv0\\NTOSH\\_CONTENT"));
    assert(!ntos_exword_writable_path(r, "\\\\drv0\\NTOSH\\_CONTENT\\"));
    assert(!ntos_exword_writable_path(r, "\\\\crd0\\NTOSH\\_CONTENT\\a.obj"));
    assert(!ntos_exword_writable_path("", "\\\\drv0\\a"));
    puts("PASS exword write guard");
    return 0;
}
