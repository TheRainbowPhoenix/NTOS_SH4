Borland Turbo C++ 1.01 samples, byte-for-byte as shipped (CRLF line endings, Ctrl-Z end marks, 8.3 names).
They come from the TurboCPP4Linux collection; they are Borland's, kept here only to show that sh4cc takes
old Borland C as it is.  Build any of them with   cc -r name   (or open it in TC and press F9).

  HELLO     compiles, links, runs
  SALESTAG  compiles, links, runs (float scanf/printf)
  PLOTEMP2-6, BARCHART   compile and link; PLOTEMP2 runs its menu; BARCHART runs and draws its chart on
            the text console (graphics.h is drawn with character cells, not pixels)
  GREP2MSG, TASM2MSG    compile and link (FILTER.H): filters for stdin
  GETOPT, MATHERR       compile: they are modules without main (getopt() with DOS int 21h/37h, matherr())
  PLOTEMP1  left out on purpose: the tutorial file has a missing ';' that Borland's own compiler rejects too

TCALC\   the Turbo C++ calculator (6 modules, struct returned by value).  Compiled and linked on the PC with this
          toolchain; it uses the conio window functions of \TC\LIB.  Not yet run from the on-device TC.
WHELLO\   Borland C++ 4.5 Windows 3.1 sample (C++: classes, virtual functions, static members, nested struct with
          constructor, new/delete), as shipped.  The C++ front end (sh4cpp) runs on the PC only for now:
              sh4cxx -I sdk/include WHELLO.CPP -o WHELLO.OBJ   then link with \TC\LIB\WINRT.RSP objects
          The linked program needs win32k.sys (CP400 and QEMU images).  Compiles and links; not yet seen running.

C++ that needs exceptions, templates or the class library is not supported by sh4cpp (see cpp/README.md).
