# EX-word installer templates

These are the JP/CN HTML templates from
https://github.com/TheRainbowPhoenix/exword-xd-a8500-TEST/tree/main/html
used by the existing NTOS_SH4 EX-word CI. The Python packager follows
https://github.com/TheRainbowPhoenix/fxsdk-exword/blob/exword/fxsdk/cmake/PackageEXWORD.cmake :
substitute title, application ID and D01 filename, write CRLF line endings,
and create a zero-byte fileinfo.cji. The source templates are kept here so
the Neptune build does not depend on fetching another repository.

Both JP and CN packages carry the same adaptive D01. A8500 ROM32A selects
the 8 MiB profile and tests candidate OS spans below 6 MiB; D6600 selects
the existing 16 MiB profile. The loader displays its chosen memory range.
Install all matching package files together.
