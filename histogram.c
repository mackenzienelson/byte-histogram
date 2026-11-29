/*
 * histogram.c — live byte-frequency histogram of standard input
 *
 * Author: Mackenzie Nelson
 *
 * Reads bytes from stdin and counts how often each value (0x00-0xFF) appears.
 * The program can run indefinitely (e.g. fed from /dev/urandom) and is
 * controlled with signals:
 *
 *   SIGUSR1          write the current histogram to histo.out and keep going
 *   SIGINT, SIGTERM  write the current histogram to histo.out and exit
 *   EOF on stdin     print the histogram to stdout and exit
 *
 * ── Signal handling ─────────────────────────────────────────────────────────
 *
 * The handlers only set a flag. All file I/O happens in the main loop, because
 * stdio functions are not safe to call from inside a signal handler (a signal
 * could arrive while the main code is in the middle of its own stdio call).
 *
 * A flag-only design has a classic race: if a signal arrives after the loop
 * checks the flags but before it blocks in read(), the signal is not noticed
 * until more input shows up, which might be never. To close that gap, the
 * three signals are blocked during normal execution and only unblocked inside
 * ppoll(), which atomically swaps in the original signal mask while it waits.
 * A signal can therefore only be delivered while we are waiting in ppoll(),
 * which then returns EINTR and the loop handles the flag right away.
 */

#define _GNU_SOURCE /* ppoll */

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "histogram.h"

#define READ_CHUNK 4096

static hist_int_t histogram[256];

static volatile sig_atomic_t dump_requested = 0; /* SIGUSR1 */
static volatile sig_atomic_t exit_requested = 0; /* SIGINT / SIGTERM */

/* ── Output ────────────────────────────────────────────────────────────── */

static hist_int_t get_max_count(void)
{
    hist_int_t max_count = 0;
    for (int i = 0; i < 256; i++) {
        if (histogram[i] > max_count) {
            max_count = histogram[i];
        }
    }
    return max_count;
}

/*
 * Prints one line per byte value:
 *     <count, width 20> 0xXX |<bar>|
 * The bar is scaled so the most frequent byte gets MAX_BAR_WIDTH '#'s, rounded
 * down. Bytes that never appeared get no bar and no closing '|'.
 */
static void output_histogram(FILE *out)
{
    hist_int_t max_count = get_max_count();

    for (int i = 0; i < 256; i++) {
        hist_int_t count = histogram[i];
        fprintf(out, "%20llu 0x%02X |", count, i);

        if (count > 0) {
            /* count > 0 means max_count > 0, so the division is safe. */
            int bar = (int)(((double)count / (double)max_count) * MAX_BAR_WIDTH);
            for (int j = 0; j < bar; j++) {
                fputc('#', out);
            }
            fputc('|', out);
        }
        fputc('\n', out);
    }
}

/* Writes the histogram to histo.out. Returns 0 on success, -1 on failure. */
static int dump_to_file(void)
{
    FILE *file = fopen("histo.out", "w");
    if (file == NULL) {
        fprintf(stderr, "Error: could not open histo.out: %s\n", strerror(errno));
        return -1;
    }

    output_histogram(file);

    if (fclose(file) == EOF) {
        fprintf(stderr, "Error: could not write histo.out: %s\n", strerror(errno));
        return -1;
    }
    return 0;
}

/* ── Signals ───────────────────────────────────────────────────────────── */

static void handle_signal(int signum)
{
    if (signum == SIGUSR1) {
        dump_requested = 1;
    } else {
        exit_requested = 1;
    }
}

/*
 * Installs the handlers and blocks the three signals. The previous mask is
 * stored in *wait_mask so ppoll() can unblock them only while waiting.
 */
static int setup_signals(sigset_t *wait_mask)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = handle_signal;
    sigemptyset(&sa.sa_mask);

    const int signals[] = { SIGUSR1, SIGINT, SIGTERM };
    sigset_t blocked;
    sigemptyset(&blocked);

    for (size_t i = 0; i < sizeof signals / sizeof signals[0]; i++) {
        if (sigaction(signals[i], &sa, NULL) == -1) {
            fprintf(stderr, "Error: could not install handler for %s: %s\n",
                    strsignal(signals[i]), strerror(errno));
            return -1;
        }
        sigaddset(&blocked, signals[i]);
    }

    if (sigprocmask(SIG_BLOCK, &blocked, wait_mask) == -1) {
        fprintf(stderr, "Error: could not block signals: %s\n", strerror(errno));
        return -1;
    }
    return 0;
}

/* ── Main loop ─────────────────────────────────────────────────────────── */

int main(void)
{
    sigset_t wait_mask;
    if (setup_signals(&wait_mask) != 0) {
        return EXIT_FAILURE;
    }

    unsigned char buf[READ_CHUNK];
    struct pollfd stdin_poll = { .fd = STDIN_FILENO, .events = POLLIN };

    for (;;) {
        /* Act on any signal that arrived while we were waiting. */
        if (exit_requested) {
            return dump_to_file() == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        if (dump_requested) {
            dump_requested = 0;
            dump_to_file();
        }

        /* Sleep until input is ready or one of our signals arrives. */
        if (ppoll(&stdin_poll, 1, NULL, &wait_mask) == -1) {
            if (errno == EINTR) {
                continue;
            }
            fprintf(stderr, "Error: waiting for stdin failed: %s\n", strerror(errno));
            return EXIT_FAILURE;
        }

        /* Signals are blocked again here, so read() cannot be interrupted. */
        ssize_t n = read(STDIN_FILENO, buf, sizeof buf);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            fprintf(stderr, "Error: reading stdin failed: %s\n", strerror(errno));
            return EXIT_FAILURE;
        }
        if (n == 0) {
            output_histogram(stdout);
            return EXIT_SUCCESS;
        }

        for (ssize_t i = 0; i < n; i++) {
            histogram[buf[i]]++;
        }
    }
}
