/* Static arm64 Bionic needs PT_TLS aligned to at least 64 bytes.
   The compiler tools themselves have no thread-local variables. */
.section .tbss,"awT",%nobits
.balign 64
.global sh4cc_tls_pad
sh4cc_tls_pad:
    .space 1
