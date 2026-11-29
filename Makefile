CC     = gcc
CFLAGS = -Wall -Wextra -Wpedantic -std=c11 -O2

histogram: histogram.c histogram.h
	$(CC) $(CFLAGS) histogram.c -o histogram

test: histogram
	python3 grade.py

clean:
	rm -f histogram histo.out

.PHONY: test clean
