// SPDX-License-Identifier: GPL-3.0-or-later
// EL0 fixture: how long a wake-up takes to reach another core.
//   wakeprobe   two threads pass a message back and forth over two ports
//               (ipc/port.h), ROUNDS round trips, and report the average and
//               worst round trip: first on one core (the reference), then on
//               two idle cores, then with the receiver's core busy running a
//               spinner it must preempt. Each case prints one
//               "wakeprobe: <case>: ..." line; across cores the average must
//               stay under a quarter of a tick, else a FAIL line follows.
//               "wakeprobe: all passed" (exit 0) or exit 1 at the end.
//
// Every round trip wakes a task on the other core twice. Without a
// reschedule IPI, a woken task's core only notices on its next tick, so a
// round trip took one to two ticks (10 to 20 ms); with one it takes
// microseconds.
#include "../../user/libk/koraos.h"

#define WARMUP 10
#define ROUNDS 200

enum { OP_PING = 1, OP_STOP };

struct msg {
    int op;
    int value;
};

struct result {
    unsigned long total_us;
    unsigned long worst_us;
    int ok;
};

static int ping_port, pong_port;
static int spinning;
static int failures;

// Hand each message back with its value plus one, until OP_STOP.
static long pong(void *arg) {
    (void)arg;
    struct port_message got;
    for (;;) {
        if (port_wait(pong_port, &got) != 1 || got.kind != PORT_MESSAGE) {
            return -1;
        }
        struct msg *m = got.msg;
        int op = m->op;
        m->value++;
        if (port_reply(m) != 0) {
            return -1;
        }
        if (op == OP_STOP) {
            return 0;
        }
    }
}

// One round trip: send, then sleep until the reply is back.
static int round_trip(struct msg *m, int op, int value) {
    struct port_message got;
    m->op = op;
    m->value = value;
    return port_put(pong_port, m, ping_port) == 0 && port_wait(ping_port, &got) == 1 &&
           got.kind == PORT_REPLY && got.msg == m && m->value == value + 1;
}

static long ping(void *arg) {
    struct result *r = arg;
    static struct msg m;
    r->ok = 1;
    for (int i = 0; i < WARMUP + ROUNDS && r->ok; i++) {
        unsigned long start = uptime_us();
        r->ok = round_trip(&m, OP_PING, i);
        unsigned long took = uptime_us() - start;
        if (i >= WARMUP) {
            r->total_us += took;
            if (took > r->worst_us) {
                r->worst_us = took;
            }
        }
    }
    if (!round_trip(&m, OP_STOP, 0)) {
        r->ok = 0;
    }
    return 0;
}

static long spin(void *arg) {
    (void)arg;
    while (atomic_get(&spinning)) {
        cpu_relax();
    }
    return 0;
}

// Ping from `from` to `to`, with a spinner next to the receiver if `busy`.
// Returns the average round trip in microseconds, or 0 if a case failed.
static unsigned long measure(const char *name, int from, int to, int busy) {
    struct result r = {0, 0, 0};
    int spinner = -1;
    if (busy) {
        atomic_set(&spinning, 1);
        spinner = thread_create(spin, NULL, to);
    }
    int receiver = thread_create(pong, NULL, to);
    int sender = receiver > 0 ? thread_create(ping, &r, from) : -1;
    long value = -1;
    if (sender > 0) {
        thread_join(sender, NULL);
    }
    if (receiver > 0) {
        thread_join(receiver, &value);
    }
    if (spinner > 0) {
        atomic_set(&spinning, 0);
        thread_join(spinner, NULL);
    }
    if (sender <= 0 || (busy && spinner <= 0) || value != 0 || !r.ok) {
        printf("wakeprobe: FAIL %s: the threads did not pass every message\n", name);
        failures++;
        return 0;
    }
    unsigned long average = r.total_us / ROUNDS;
    printf("wakeprobe: %s (cores %d and %d): %d round trips, average %lu us, worst %lu us\n",
           name, from, to, ROUNDS, average, r.worst_us);
    return average;
}

int main(void) {
    struct sysinfo info;
    sysinfo(&info);
    unsigned long tick_us = 1000000ul / (info.tick_hz != 0 ? info.tick_hz : 100);
    ping_port = port_create(NULL);
    pong_port = port_create(NULL);
    if (ping_port < 0 || pong_port < 0) {
        printf("wakeprobe: FAIL no ports\n");
        return 1;
    }
    // The last two cores: KoraCLI and its console usually sit lower.
    int to = (int)info.cpus - 1;
    int from = to > 0 ? to - 1 : 0;
    measure("one core", to, to, 0);
    if (info.cpus < 2) {
        printf("wakeprobe: one core online, no cross-core wake-ups to measure\n");
    } else {
        unsigned long idle = measure("idle cores", from, to, 0);
        unsigned long busy = measure("busy core", from, to, 1);
        if (idle >= tick_us / 4 || busy >= tick_us / 4) {
            printf("wakeprobe: FAIL a round trip across cores takes %lu us idle, %lu us busy "
                   "(tick %lu us)\n",
                   idle, busy, tick_us);
            failures++;
        }
    }
    if (failures == 0) {
        printf("wakeprobe: all passed\n");
    }
    return failures == 0 ? 0 : 1;
}
