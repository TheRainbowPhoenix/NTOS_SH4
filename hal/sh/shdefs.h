#pragma once
#include <hal.h>
#define R8(a)  (*(volatile UCHAR *)(a))
#define R16(a) (*(volatile USHORT *)(a))
#define R32(a) (*(volatile ULONG *)(a))
