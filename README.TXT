/**********************************************************************/
                  Welcome to the SH-Compiler Toolchain
                      SH4CC, ASMSH, SHLINK, SH4CPP
                              December 2026
------------------------------------------------------------------------

This file tells you what is in the package, what is new and what to
expect. Please read it before you compile a large program.

--------
CONTENTS
--------
* What you get
* Two models
* A first program
* What's new
* How it holds up
* Known limits
* Where to read on

------------
What you get
------------

SH4CC       C compiler. One file in, one object out, no temporary
            assembler file and no library needed.
ASMSH       Assembler for the few routines that C can't express.
SHLINK      Linker. ELF, EDL, flat binary and SH PE output.
SH4CPP      C++ front end for small programs. See its limits below.

All four are written in the C that SH4CC compiles. The compiler builds
itself on the machine it compiles for.

----------
Two models
----------

The same sources make two sizes of compiler.

DESK        For a PC. Tables for the largest files we could find:
            windows.h, 60,000 names, one million bytes of open source.
            This is what you get from make.

POCKET      For the device. Program, tables and stack run from a
            944K arena. This is what you get when SH4CC compiles
            itself, or from make pocket.

Both write the same object, byte for byte. A program that outgrows the
pocket model says so and stops. Take it to the desk.

---------------
A first program
---------------

        ./sh4cc -Iexamples examples/hello.c -o hello.o

No message is good news. MANUAL.TXT shows how to link and run it.

----------
What's new
----------

Language
--------

* long long and __int64, with constants such as 5i64 and 5LL. Link
  rt/int64.c if you multiply, divide or shift by a variable
* #pragma pack, with push and pop
* L"text" and L'x' (16-bit characters)
* A cast on the left of an assignment: *((int *)p)++ = n;
* Up to 32 arguments in a call
* Page breaks, backslashes and capitals in #include names

Compiler
--------

* Two models, see above. The pocket model has 60 % more room for
  names than the last release and needs 22,000 bytes less
* -P writes the text after macros and #include

Corrections
-----------

These were wrong in earlier releases. Compile again if you use them.

* '\xff' and other characters above '\x7f' were positive numbers,
  so c == '\xff' was never true for a char c
* A macro defined as the name of another one (#define A B) lost its
  arguments: A(1) called a function B
* A comment inside the arguments of a macro was taken for text. With
  a comma or a quote in it the expansion went wrong
* A string continued on the next line with \ kept the line break
* #x of an argument kept every blank

---------------
How it holds up
---------------

We compiled the sources of Borland C++ 5.02 with Borland's own
headers.

        Runtime library, C                578 of 593 files
        C examples                        325 of 334
        Database Engine examples, C        87 of  87
        Math library (x87 tricks)          11 of  20

What remains wants x86 registers, __try or a file that isn't on the
disk. 32 of the runtime's files (strings, sorting, strtol, dates,
sprintf, sscanf) were linked and run on the simulator. They give what
the PC gives, but for choices of Borland's own.

The preprocessor was compared with GCC's on 1,679 C and C++ sources,
all of OWL and the class library among them. The words are the same.

NicheStack and a cITRON kernel run on the ExQlem emulator with TCP,
UDP, DNS, FTP, TFTP and 5 % of the packets lost.

No figure or test here is from a real calculator.

------------
Known limits
------------

* double is a float. There is no 64-bit floating point
* Classes yes, class libraries no. SH4CPP has no templates, operator
  functions, exceptions, namespaces or virtual base classes. Of
  Borland's C++ sources (OWL, iostream, string, the containers) it
  translates next to nothing. See CPP.TXT
* Borland's own STDARG.H doesn't suit the SH4. See PORTING.TXT
* No inline x86 code, no _AX and friends, no __try

----------------
Where to read on
----------------

INSTALL.TXT         Requirements, both models, building from source
doc/MANUAL.TXT      User's guide: commands and options
doc/ERRORS.TXT      Every message, what it means and what to do
doc/PORTING.TXT     Bringing Borland C programs to the SH4
doc/CPP.TXT         The C++ front end
doc/SAMPLES.TXT     Sample programs
doc/INTERNAL.TXT    How the compiler works
doc/BENCH.TXT       Size and speed

/**************************** END OF FILE *****************************/
