EX-word diagnostic loader (0.2.6). Use these .d01 files in place of the normal
ones, with the same NEPTUNE.IMG. A black number on a yellow box (top left)
shows the boot stage; note the LAST number that stays on screen.

 none  the add-in never ran (or the panel writes do not reach the screen)
  1    add-in started
  2    ROM identified, loader text drawn
  3    memory check passed
  4    stage1 copied and called
  5    NEPTUNE.IMG read
  6    about to take over the machine
  7    machine taken over, ntldr running
  8    first Neptune frame sent to the panel
  9    boot menu finished
 10    entering the kernel (the kernel's boot text should follow)
