# FML (Fuck My Life)

FML is a 3D register-based esoteric programming language with dynamic bit widths (4 to 64 bit), signed/unsigned toggling, staged 3D vector movement, remote cell indexing, inline arithmetic, and bit-width exit codes.

Unlike 1D tape languages such as Brainfuck (heavy inspiration), FML is across a 3D coordinate grid (RX/Y/Z) anchored around the Void register / Main register (VR / MR) at R-1/0/0.

Architecture

3D address space (RX/Y/Z): Every coordinate holds an independent register with its own value, bit width (default 8 bit) and signedness (default unsigned).
Pointed Register (PR): The currently active register. Execution starts at R-1/0/0 (VR / MR).
Mover Registers (XmR, YmR, ZmR): Relative movement is staged by loading the values into XmR, YmR, and ZmR then executed with !.
Exit codes via VR / MR: When a program finishes, the final bit-width of R-1/0/0 determines the exit status.

Instruction sets

Bit widths & Register statement
Swapping a register's bit width wipes its current value to 0.

Command     Action
#$          Sets PR to 4-bit width and wipes value to 0
#           Sets PR to 8-bit width and wipes value to 0
$           Sets PR to 16-bit width and wipes value to 0
$#          Sets PR to 32-bit width and wipes value to 0
$$#         Sets PR to 64-bit width and wipes value to 0
*           Toggles PR between signed and unsigned it keeps the bit and if the top bit is zero it keeps the same number
<           Sets PR to its current minimum value possible (0 or signed min)
>           Sets PR to its current maximum value possible (unsigned or signed max)
+           Increments PR by 1
-           Decrements PR by 1
.           Wipes PR value to 0 (retains current bit width and signedness)

3D movement & Remote indexing

Command     Action
,           Loads PR value into XmR (x-axis mover register, PR retains its value)
:,          Loads PR value into YmR (y-axis mover register, PR retains its value)
;,          Loads PR value into ZmR (z-axis mover register, PR retains its value)
!           Terminates the line and moves PR by (XmR, YmR, ZmR)
[ X / Y / Z] Remotely reads the value of RX/Y/Z (disclaimer must be written in increments and is absolute) or applies one action ( + - . etc)
[ X / Y / Z . ] Remotely Wipes the value of RX/Y/Z (disclaimer must be written in increments and is absolute)

Arithmetic & Control flow

Command     Action
( expr )    Evaluates inline arithmetic (+, -, *, /, %) using [ X / Y / Z] or literals and stores the result in PR (omitted RHS defaults to 0)
?? [ X / Y / Z ] If (PR == 1) then teleports PR to RX/Y/Z
??          Snaps PR directly to R-1/0/0 if PR == 1
?!          Else (PR != 1): Executes fallback while staying on the same PR (indexing forbidden)

I/O & Comments

Command     Action
,.          Prints the ASCII character of PR
.,          Prints the numeric value of PR
,%          Reads an ASCII character into PR
%           Reads a numeric value into PR
,,          Starts an inline comment

Exit codes

Final Bitwidth  Status    Exit code
32 & 64 bit     Invalid   Please no
$ 16-bit        Ran Fine  0
# 8-bit         Try again 1
#$ 4-bit        Try again and log (dumps register state to stderr) 2

Entry (Main)

$$# > < * ;, :, + , ! ,, R-1/0/0

Initialises R-1/0/0 64-bit signed, clears Ymr and Zmr to 0 and loads 1 to XmR then steps into R0/0/0

Exit (Return)
You must go back to R-1/0/0 and have wiped every register used

$ * ;, :, , | Wipes R-1/0/0 and movers (16 - bit)
# * ;, :, , | Wipes R-1/0/0 and movers (8 - bit)
#$ * ;, :, , | Wipes R-1/0/0 and movers (4 - bit)

Notes

Underflowing or overflower just wraps around.

Building and running

1. Build the interpreter fmli and compiler fmlc
bash

gcc -Wall -Wextra fmli.c -o fmli
gcc -Wall -Wextra fmlc.c -o fmlc

2. Run the interpreter
bash

./fmli calc.fml

3. Compile to a Native Executable
bash

./fmlc calc.fml calc.exe
./calc.exe

Example: calc.fml
$$# > < * ;, :, + , ! ,, R0/0/0
$# * % ! ,, R0/0/0
,% ! ,, R1/0/0
* < - - , + + + :, * $# * % ! ,, R2/0/0
* ([ + / / ] + ) - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - ?? [ / + + / ] ,, R0/1/0
* ([ / / ] + [ + + / / ]) ., [ / / . ] [ + / / . ] [ + + / / . ] [ / + / . ] * < * - - :, + , . ! ,, R0/2/0
$ * . ;, :, , ,, R-1/0/0
?!
([ + / / ] + ) - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - ?? [ / + + / ] ,, R0/1/0
* ([ / / ] - [ + + / / ]) ., [ / / . ] [ + / / . ] [ + + / / . ] [ / + / . ] * < * - - :, + , . ! ,, R0/2/0
$ * . ;, :, , ,, R-1/0/0
?!
([ + / / ] + ) - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - ?? [ / + + / ] ,, R0/1/0
* ([ / / ] * [ + + / / ]) ., [ / / . ] [ + / / . ] [ + + / / . ] [ / + / . ] * < * - - :, + , . ! ,, R0/2/0
$ * . ;, :, , ,, R-1/0/0
?!
([ + / / ] + ) - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - ?? [ / + + / ] ,, R0/1/0
([ + + / / ] + +) ?? [ / / +] ,, R0/2/0
[ / / . ] [ + / / . ] [ + + / / . ] [ / + / . ] [ / + + / . ] * - ;, , . ! ,, R0/0/1
# * . ;, :, , ,, R-1/0/0
?!
([ / / ] / [ + + / / ]) ., [ / / . ] [ + / / . ] [ + + / / . ] [ / + / . ] * < * - - :, + , . ! ,, R0/2/0
$ * . ;, :, , ,, R-1/0/0
?!
* < * - :, + + ;, . ! ,, R0/1/0
[ / / . ] [ + / / . ] [ + + / / . ] * - ;, ,  . ! ,, R0/0/1
# * . ;, :, , ,, R-1/0/0
