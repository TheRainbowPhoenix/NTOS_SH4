/* (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights. */

/* 64 byte TLS alignment for static arm64 Bionic */

.section .tbss,"awT",%nobits
.balign 64
.global sh4cc_tls_pad
sh4cc_tls_pad:
    .space 1
