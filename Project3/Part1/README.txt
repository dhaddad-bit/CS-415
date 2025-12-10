CS 415 — Project 3
Submission
-----------------

Name: David Haddad

Description:
This current folder's program implements Part 1 of DuckPark.
Passengers enter the park, explore for a random time, and then board a single car
when it becomes available. The car loads one passenger at a time (capacity = 1),
runs for the configured ride duration, then returns and unloads before loading
the next passenger.

This part includes no ticket queue and no max ride queue size. There is also
no monitor thread in Part 1.

----------------

I kind of worked backwards. I started with part 2 and then had it work in the -n 1 -c 1 case. At first it felt simpler
to work in the more general case. Then as I was struggling to get part 3 working
I ended up refactoring my entire code to attempt a pipe approach,
this then got resimplified back down into part 2 and eventually part 1. As I began to realize that my "successful" tests,
were most likley just happy accidents and that upon repeated testing, there could in fact be deadlicks.
 I hope this final code isn't too messy.
----------------

How to Compile:
    make

How to Run:
    ./park -n <num_passengers> -c 1 -p 1 -w <wait_time> -r <ride_time> -t <duration> -j <ignored>

Example:
    ./park -n 1 -c 1 -p 1 -w 1 -r 1 -t 20 -j 1

Known Issues:
None. Valgrind reports no memory leaks.

(Associated Makefiles in each subfolder Part1/, Part2/, Part3/)
----------------
