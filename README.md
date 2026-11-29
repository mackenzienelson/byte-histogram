# Byte Histogram

A long-running Unix tool in C that counts how often each byte value (`0x00`–`0xFF`) appears in a stream and draws the result as a text histogram. You control it with signals while it runs, so you can do things like pipe in `/dev/urandom` and check how evenly the bytes are distributed. Passes **24/24** of the course tests.

```
                   0 0x41 |
                   5 0x42 |##################################################|
                   0 0x43 |
                   1 0x44 |##########|
```

## Usage

| Event | Action |
|---|---|
| `SIGUSR1` | Write the current histogram to `histo.out` and keep running |
| `SIGINT` / `SIGTERM` | Write the current histogram to `histo.out` and exit |
| End of input | Print the histogram to stdout and exit |

```bash
make

# Count the bytes in a file
./histogram < some_file

# Watch a live stream
cat /dev/urandom | ./histogram &
kill -USR1 %1        # snapshot to histo.out; check it as often as you like
kill -INT  %1        # final snapshot, then exit
```

Each line shows the count (right-aligned to 20 characters), the byte in hex, and a bar of `#`s scaled so the most common byte gets 50, rounded down. Bytes that never appeared get no bar.

## Design

**Safe signal handling.** The signal handlers only set a flag, and all the file writing happens in the main loop. That matters because functions like `fprintf` and `fopen` aren't safe to call from inside a signal handler: if a signal arrived while the program was already in the middle of one of those calls, the output could get corrupted.

**No missed signals.** Flag-only handlers have a known gap. If a signal arrives after the loop checks its flags but before it starts waiting on `read()`, the program won't notice until more input shows up. For an idle stream, that could be never. To close that gap, the program normally keeps `SIGUSR1`, `SIGINT`, and `SIGTERM` blocked, and only lets them through while it's waiting in `ppoll()`, which unblocks them for exactly that wait. A signal can only arrive at that point, so it's always handled right away.

**Fast reads.** Input is read in 4 KB chunks instead of one byte per `read()` call. On 50 MB of random data, that cut the run time from 9.8 seconds to 0.08 seconds (about 130× faster), since almost all of the original time went to system call overhead.

## Testing

```bash
make test    # builds, then runs grade.py
```

The test suite checks the output after end of input, partial snapshots (half the input, then `SIGUSR1`), full snapshots, and the final `histo.out` after `SIGINT` or `SIGTERM`. Each input file and its expected output are in `tests/`.

## Key Files

| File | Description |
|---|---|
| `histogram.c` | The program (this project) |
| `histogram.h` | Count type and bar width |
| `grade.py`, `tests/` | Test runner and test cases provided by the course |

## Acknowledgments

Built for CMPSC 311 (Systems Programming) at Penn State. The specification, `grade.py`, and test cases were provided by the course.
