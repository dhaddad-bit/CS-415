======================================== 
========================================

Author: David Haddad
UO ID: dhaddad

----------------------------------------
HOW TO COMPILE
----------------------------------------
To compile, run the 'make' command from the project's root directory:
$ make

This will create the executable file named 'pseudo-shell'.

For further information on compilation structure, please see included Makefile.

----------------------------------------
HOW TO RUN
----------------------------------------
The pseudo-shell provides two modes it can be run in.

1. Interactive Mode
   To run the shell in interactivly, run the executable with NO additional arguments.
   $ ./pseudo-shell

2. File Mode
   To run the shell in file mode, use the '-f' flag followed by an input file name.
   The output will be written to 'output.txt' in the same directory.
   $ ./pseudo-shell -f <input_filename>

----------------------------------------
KNOWN BUGS AND LIMITATIONS
----------------------------------------
- UNKNOWN 

----------------------------------------
SOURCES
----------------------------------------
- Makefile from lab2 instructor solutions (Oct 9)
- Project Description (Oct 8-13)
- Google Gemini assistance with memory leaks in cp and mv (Oct 14)
    - Further explanation requested for basename() and stat()
- Google Gemini assistance with README template, (Oct 14)
- https://man7.org/linux/man-pages/man2/syscalls.2.html