#pragma once
#include "world.h"
#include "../boot/ntldr/ntldr.h"

/* Takes the machine from the host, boots Neptune with a file bridge back into
 * it and returns when Neptune shuts down. */
int HostBoot(BOOT_REQUEST *request, HOST_VOLUME *volume, ULONG kind, const char *description, ULONG hardware);
