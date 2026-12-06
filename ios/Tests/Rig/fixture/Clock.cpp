// SPDX-License-Identifier: GPL-3.0-or-later
// The rig's second clock: it wakes every PERIOD milliseconds (default 10) on CLOCK_MONOTONIC and logs the time of each
// wake as "MONOTONIC_NANOSECONDS", the clock rig-picture logs. Run in the same container as the picture, it tells a
// pause of one program (its own log keeps ticking through the picture's hole) from a pause of everything that runs
// there (a hole of its own at the same time); run on the host beside the row, it tells a pause of the whole machine.
// It needs nothing but the C library, so the same build runs in the rig image and on the host.
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace {
volatile std::sig_atomic_t stopping = 0;
void onSignal(int) { stopping = 1; }
long long nanoseconds(const timespec &t) { return t.tv_sec * 1000000000LL + t.tv_nsec; }
}

int main(int argc, char **argv) {
    if (argc != 2 && argc != 3) {
        std::fprintf(stderr, "usage: rig-clock LOG [PERIOD_MS]\n");
        return 2;
    }
    const long long period = (argc == 3 ? std::atoll(argv[2]) : 10) * 1000000LL;
    if (period <= 0) {
        std::fprintf(stderr, "rig-clock: the period must be a positive number of milliseconds\n");
        return 2;
    }
    FILE *log = std::fopen(argv[1], "w");
    if (!log) {
        std::perror(argv[1]);
        return 1;
    }
    std::signal(SIGTERM, onSignal);
    std::signal(SIGINT, onSignal);
    timespec next{};
    clock_gettime(CLOCK_MONOTONIC, &next);
    while (!stopping) {
        long long due = nanoseconds(next) + period;
        next.tv_sec = due / 1000000000LL;
        next.tv_nsec = due % 1000000000LL;
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, nullptr);
        timespec now{};
        clock_gettime(CLOCK_MONOTONIC, &now);
        std::fprintf(log, "%lld\n", nanoseconds(now));
        std::fflush(log);
        // Late by more than a period: start again from now, so one pause is one hole in the log, not a burst after it.
        if (nanoseconds(now) - due > period)
            next = now;
    }
    std::fclose(log);
    return 0;
}
