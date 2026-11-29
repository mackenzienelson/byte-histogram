#ifndef HISTOGRAM_H
#define HISTOGRAM_H

/* Wide enough to count bytes from an input stream that runs for a long time. */
typedef unsigned long long int hist_int_t;

/* Longest bar drawn; the most frequent byte gets a bar this wide. */
#define MAX_BAR_WIDTH 50

#endif
