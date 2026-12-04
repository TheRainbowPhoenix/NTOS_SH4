Neptune \TC\EXAMPLES

  HELLO.C     plain console program
  PRIMES.C    stdio + math (soft-float)
  WINDOWS.C   conio windows and colours
  BOUNCE.C    conio animation (kbhit/delay)
  MENU.C      arrow-key menu
  BORLAND\    original Turbo C++ 1.01 samples, compiled unchanged (see BORLAND\README.TXT)

From the command line:
  cc -r hello             compile, link and run HELLO.C
  sh4cc hello.c -o hello.obj
  shlink @\TC\LIB\NTRT.RSP -o hello.exe hello.obj

From the editor:  tc hello.c   then F9 (make) or F8 (run).  F10 opens the menus; tap works too.
