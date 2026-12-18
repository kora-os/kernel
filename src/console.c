#include "console.h"
#include "arch/irq.h"
#include "arch/systick.h"
#include "common.h"
#include "input/input.h"
#include "input/keylog.h"
#include "input/typing.h"
#include "lib/timer.h"
#include "lib/printf.h"
#include "lib/string.h"
#include "mini_uart.h"
#include "mm.h"
#include "mm/frame_alloc.h"
#include "mm/kmalloc.h"
#include "arch/percpu.h"
#include "arch/smp.h"
#include "proc/cpu_speed.h"
#include "proc/task.h"
#include "utils.h"
#include "video/frame.h"
#include "video/vblank.h"

// conlog: the consoles copy what they show to the serial line (tty.c, and
// user consoles through the conlog syscall), and this console stops echoing
// and prompting so its own text does not mix in. On under QEMU, where the
// smoke test reads the serial line.
#ifdef QEMU_TESTING
static bool conlog = true;
#else
static bool conlog = false;
#endif

bool console_conlog(void) {
  return conlog;
}

// The input source `type` and `key` post their events as.
static unsigned typing_source;

void console_init(void) {
  typing_source = input_source_register("debug-console");

  // Print welcome banner
  uart_puts("\n");
  uart_puts("======================================\n");
  uart_puts("   KoraOS Debug Console\n");
  uart_puts("======================================\n");
  uart_puts("Type 'help' for available commands.\n");
}

void console_cmd_help(const char *args) {
  uart_puts("Available commands:\n");
  uart_puts("  help - Show available commands\n");
  uart_puts("  get_el - Get current Exception Level\n");
  uart_puts("  version - Print current KoraOS version\n");
  uart_puts("  irqs - Show interrupt counters and the system tick\n");
  uart_puts("  clock - Show the CPU's clock and what decides it\n");
  uart_puts("  heap - Show kernel heap and page pool usage\n");
  uart_puts("  heaptest [rounds] - Stress the kernel heap (default 2000 rounds)\n");
  uart_puts("  tasks - List tasks with their state and kernel stack use\n");
  uart_puts("  cpus - List cores with their timer ticks and current task\n");
  uart_puts("  keylog [on|off] - Trace input events: device, receiver, key\n");
  uart_puts("  type TEXT - Type TEXT as keys (\\n Enter, \\t, \\e, \\s, \\\\, \\xHH)\n");
  uart_puts("  key NAME... - Press keys by name: ret, esc, up, ctrl-c, meta_l-m...\n");
  uart_puts("  mouse DX DY | to X Y | down|up|click BUTTON | wheel N - Be a mouse\n");
  uart_puts("  conlog [on|off] - Copy the consoles' text to this line; no echo\n");
}

void console_cmd_get_el(const char *args) {
  printf("Current Exception Level: %d\n", get_el());
}

void console_cmd_version(const char *args) {
  printf("KoraOS version %s (%s)\n", KORAOS_VERSION, koraos_build_id);
}

// Interrupt health at a glance: the tick count should track the uptime (100 per
// second), and every connected IRQ is listed with how often it fired.
void console_cmd_irqs(const char *args) {
  uint64_t ms = timer_us() / 1000;
  printf("controller: %s\n", irq_controller());
  printf("systick: %lu ticks, uptime %lu.%03lu s\n",
         (unsigned long)systick_count(), (unsigned long)(ms / 1000),
         (unsigned long)(ms % 1000));
  printf("  IRQ        hits  source\n");
  for (unsigned irq = 0; irq < irq_lines(); irq++) {
    unsigned long hits = irq_hits(irq);
    const char *name = irq_name(irq);
    if (hits == 0 && name[0] == '\0') {
      continue;
    }
    printf("  %3u  %10lu  %s\n", irq, hits, name[0] ? name : "(no handler)");
  }
}

// Kernel heap usage per size class, page runs, and the frame pool under both.
void console_cmd_heap(const char *args) {
  (void)args;
  struct kmalloc_stats st;
  kmalloc_get_stats(&st);
  printf("  class  slabs   used / capacity\n");
  for (unsigned i = 0; i < KMALLOC_CLASSES; i++) {
    printf("  %5u  %5u  %5u / %u\n", (unsigned)st.classes[i].block_size,
           (unsigned)st.classes[i].slabs, (unsigned)st.classes[i].used,
           (unsigned)st.classes[i].capacity);
  }
  printf("large: %u allocations in %u pages\n", (unsigned)st.large_allocs,
         (unsigned)st.large_pages);
  printf("heap: %u live, %u allocated, %u failed, %u bad frees\n",
         (unsigned)st.live_allocs, (unsigned)st.total_allocs,
         (unsigned)st.failed_allocs, (unsigned)st.bad_frees);
  printf("pages: %u of %u free, longest run %u\n", (unsigned)frame_alloc_free_count(),
         (unsigned)frame_alloc_total_count(), (unsigned)frame_alloc_largest_run());
}

// The display's frames: what paces them, the count, the buffers and flips.
void console_cmd_frames(const char *args) {
  (void)args;
  static const char *const sources[] = {"none", "timer", "vertical blank"};
  struct display_state st;
  frame_state(&st);
  uint64_t flips, blanks;
  uint32_t longest_us;
  bool stormed;
  frame_flip_stats(&flips, &longest_us);
  frame_clock_stats(&blanks, &stormed);
  printf("frames: %lu by the %s, %u Hz\n", (unsigned long)st.frame,
         sources[st.source < 3 ? st.source : 0], (unsigned)st.hz);
  printf("vertical blanks seen: %lu%s\n", (unsigned long)blanks,
         stormed ? " (their interrupt did not clear: stopped)" : "");
  struct vblank_info valve;
  if (vblank_info(&valve)) {
    printf("from %s: control 0x%x 0x%x, interrupts 0x%x (the blank's 0x%x), status 0x%x\n",
           valve.name, (unsigned)valve.control, (unsigned)valve.v_control,
           (unsigned)valve.int_enable, (unsigned)valve.ours, (unsigned)valve.int_status);
  }
  printf("buffers: 0x%lx 0x%lx, %u shown%s\n", (unsigned long)st.buffers[0],
         (unsigned long)st.buffers[1], (unsigned)st.shown,
         st.pending ? ", a flip waits" : "");
  printf("flips: %lu, the longest call %u us\n", (unsigned long)flips, (unsigned)longest_us);
}

// The ARM clock and what decides it. Asking the firmware is not for an
// interrupt handler, which this is: the boot thread asks and prints.
void console_cmd_clock(const char *args) {
  (void)args;
  cpu_speed_report();
}

// Run the deterministic heap stress; the seed follows the uptime so repeated
// runs cover different sequences. Runs with interrupts masked (the console is
// fed from the UART interrupt), so keep the round count modest.
void console_cmd_heaptest(const char *args) {
  unsigned rounds = 0;
  for (; *args >= '0' && *args <= '9'; args++) {
    rounds = rounds * 10 + (unsigned)(*args - '0');
    if (rounds > 100000) {
      rounds = 100000;
    }
  }
  if (rounds == 0) {
    rounds = 2000;
  }
  size_t free_before = frame_alloc_free_count();
  uint32_t seed = (uint32_t)timer_us() | 1u;
  int rc = kmalloc_stress(rounds, seed);
  if (rc != 0) {
    printf("heaptest: FAILED check %d with seed 0x%x\n", rc, (unsigned)seed);
    return;
  }
  printf("heaptest: %u rounds ok, seed 0x%x, pages free %u -> %u\n", rounds,
         (unsigned)seed, (unsigned)free_before, (unsigned)frame_alloc_free_count());
}

static void print_task(const task_t *t, void *ctx) {
  (void)ctx;
  static const char *const states[] = {"unused  ", "runnable", "blocked ", "exited  "};
  const struct process *p = t->proc;
  printf("  %3d  %3d  %3u  %s  %5u  %s%s%s\n", t->pid, p != NULL ? p->pid : 0, t->core,
         states[t->state], (unsigned)task_kstack_peak(t), t->name,
         t->forbid ? " (forbid)" : "",
         t->killed && t->state != TASK_EXITED ? " (killed)" : "");
}

// Every task (thread) with its process, state and kernel stack high-water mark
// (bytes).
void console_cmd_tasks(const char *args) {
  (void)args;
  printf("  tid  pid  cpu  state     stack  name\n");
  task_for_each(print_task, NULL);
  printf("kernel stack peak: %u of %u bytes\n", (unsigned)task_kstack_peak_max(),
         (unsigned)(KSTACK_PAGES * PAGE_SIZE));
  int holder = bkl_holder_pid();
  if (holder < 0) {
    printf("big kernel lock: free\n");
  } else {
    printf("big kernel lock: pid %d\n", holder);
  }
}

// Every core: online, its own timer interrupts, the reschedule IPIs it took,
// and what it is running.
void console_cmd_cpus(const char *args) {
  (void)args;
  printf("  cpu  state     ticks     ipis  running\n");
  for (unsigned i = 0; i < MAX_CPUS; i++) {
    const struct cpu *c = &cpus[i];
    bool up = i == 0 || __atomic_load_n(&c->online, __ATOMIC_ACQUIRE);
    if (!up) {
      printf("  %3u  offline\n", i);
      continue;
    }
    const struct task *t = c->curr;
    printf("  %3u  online  %7lu  %7lu  %s\n", i, (unsigned long)c->ticks,
           (unsigned long)c->ipis, t != NULL ? t->name : "-");
  }
  printf("cpus: %u online, this is cpu %u\n", smp_cores_online(), this_cpu()->id);
}

// keylog on|off: trace every input event as it is taken out of the queue
// (input/keylog.h); with no argument, say whether it is on and who takes
// the events.
void console_cmd_keylog(const char *args) {
  if (strcmp(args, "on") == 0) {
    keylog_enable(true);
  } else if (strcmp(args, "off") == 0) {
    keylog_enable(false);
  } else if (args[0] != '\0') {
    uart_puts("usage: keylog [on|off]\n");
    return;
  }
  int claimer = input_claimer();
  if (claimer != 0) {
    printf("keylog: %s, events go to thread %d\n", keylog_enabled() ? "on" : "off", claimer);
  } else {
    printf("keylog: %s, events go to the kernel console\n", keylog_enabled() ? "on" : "off");
  }
}

// Post one key's down and up events, as a keyboard would. Returns how many
// of the two the input queue dropped.
static unsigned press(const struct typed_key *key) {
  struct input_event down = {.type = INPUT_EVENT_KEY_DOWN, .modifiers = key->modifiers,
                             .keycode = key->keycode, .source = (uint8_t)typing_source,
                             .codepoint = key->codepoint};
  struct input_event up = down;
  up.type = INPUT_EVENT_KEY_UP;
  up.codepoint = 0;
  return (unsigned)!input_post(&down) + (unsigned)!input_post(&up);
}

static void report_dropped(const char *command, unsigned dropped) {
  if (dropped != 0) {
    printf("%s: the input queue dropped %u events\n", command, dropped);
  }
}

// type TEXT: type the text on the keyboard, as it were: each character as its
// key on a US layout, into whoever takes the keys (the front screen's program,
// or the kernel console's reader).
void console_cmd_type(const char *args) {
  char text[CONSOLE_MAX_CMD_LEN];
  int length = typing_unescape(args, text, sizeof(text));
  if (length < 0) {
    uart_puts("type: a broken escape (\\n \\t \\e \\s \\\\ \\xHH)\n");
    return;
  }
  unsigned dropped = 0;
  for (int i = 0; i < length; i++) {
    struct typed_key key;
    if (!typing_key_for_char((unsigned char)text[i], &key)) {
      printf("type: no key types 0x%02x\n", (unsigned)(unsigned char)text[i]);
      break;
    }
    dropped += press(&key);
  }
  report_dropped("type", dropped);
}

// key NAME...: press keys by their names (input/typing.h).
void console_cmd_key(const char *args) {
  unsigned dropped = 0;
  while (*args) {
    size_t length = 0;
    while (args[length] && args[length] != ' ') {
      length++;
    }
    struct typed_key key;
    if (!typing_key_for_name(args, length, &key)) {
      uart_puts("key: unknown key (ret, esc, up, pgup, f1, ctrl-c, shift-a, meta_l-m...)\n");
      break;
    }
    dropped += press(&key);
    args += length;
    while (*args == ' ') {
      args++;
    }
  }
  report_dropped("key", dropped);
}

// conlog on|off (see console_conlog).
void console_cmd_conlog(const char *args) {
  if (strcmp(args, "on") == 0) {
    conlog = true;
  } else if (strcmp(args, "off") == 0) {
    conlog = false;
  } else if (args[0] != '\0') {
    uart_puts("usage: conlog [on|off]\n");
    return;
  }
  printf("conlog: %s\n", conlog ? "on" : "off");
}

// mouse ...: what a mouse would report (input/typing.h's typing_mouse), into
// whoever takes the events: a movement, a position, a button or the wheel.
static uint8_t mouse_buttons;  // held, between commands

void console_cmd_mouse(const char *args) {
  struct input_event events[2];
  unsigned count = typing_mouse(args, &mouse_buttons, events);
  if (count == 0) {
    uart_puts("usage: mouse DX DY | to X Y | down|up|click left|right|middle|side|extra"
              " | wheel N\n");
    return;
  }
  unsigned dropped = 0;
  for (unsigned i = 0; i < count; i++) {
    events[i].source = (uint8_t)typing_source;
    dropped += (unsigned)!input_post(&events[i]);
  }
  report_dropped("mouse", dropped);
}

console_command_t commands[] = {
    {"help", "Show available commands", console_cmd_help},
    {"get_el", "Get the current Exception Level", console_cmd_get_el},
    {"version", "Get current KoraOS version", console_cmd_version},
    {"irqs", "Show interrupt counters and the system tick", console_cmd_irqs},
    {"heap", "Show kernel heap and page pool usage", console_cmd_heap},
    {"heaptest", "Stress the kernel heap", console_cmd_heaptest},
    {"frames", "Show the display's frames, buffers and flips", console_cmd_frames},
    {"clock", "Show the CPU's clock and what decides it", console_cmd_clock},
    {"tasks", "List tasks and kernel stack use", console_cmd_tasks},
    {"cpus", "List cores, their ticks and current tasks", console_cmd_cpus},
    {"keylog", "Trace input events (on or off)", console_cmd_keylog},
    {"type", "Type text as keys", console_cmd_type},
    {"key", "Press keys by name", console_cmd_key},
    {"mouse", "Move, click or turn the wheel of a mouse", console_cmd_mouse},
    {"conlog", "Copy the consoles' text to the serial line (on or off)", console_cmd_conlog},
    {NULL, NULL, NULL},
};

// The first word names the command; the handler gets the rest of the line
// with leading spaces skipped.
void console_parse_and_execute(const char *input) {
  size_t len = 0;
  while (input[len] != '\0' && input[len] != ' ') {
    len++;
  }
  const char *args = input + len;
  while (*args == ' ') {
    args++;
  }
  for (int i = 0; commands[i].name != NULL; i++) {
    if ((size_t)strlen(commands[i].name) == len &&
        strncmp(input, commands[i].name, len) == 0) {
      commands[i].handler(args);
      return;
    }
  }

  uart_puts("Unknown command: '");
  uart_puts(input);
  uart_puts("'\nType 'help' for available commands.\n\n");
}

static char line[CONSOLE_MAX_CMD_LEN];
static int line_len;
static bool last_was_cr;

// The prompt and the echo go out through uart_puts, in whole pieces under
// the serial output lock, so other cores' lines never split them.
void console_prompt(void) {
  if (conlog) {
    return;  // quiet: the serial line carries the consoles' text
  }
  char prompt[sizeof("koraos> ") + CONSOLE_MAX_CMD_LEN];
  int n = 0;
  for (const char *p = "koraos> "; *p; p++) {
    prompt[n++] = *p;
  }
  for (int i = 0; i < line_len; i++) {
    prompt[n++] = line[i];
  }
  prompt[n] = '\0';
  uart_puts(prompt);
}

void console_input(char c) {
  // Serial terminals send CR, LF or CR LF for Enter: treat the LF of a CR LF
  // pair as part of the same keypress.
  if (c == '\n' && last_was_cr) {
    last_was_cr = false;
    return;
  }
  last_was_cr = (c == '\r');

  if (c == '\r' || c == '\n') {
    if (!conlog) {
      uart_puts("\n");
    }
    line[line_len] = '\0';
    if (line_len > 0) {
      console_parse_and_execute(line);
    }
    line_len = 0;
    console_prompt();
    return;
  }
  if (c == 8 || c == 127) {  // backspace / delete
    if (line_len > 0) {
      line_len--;
      if (!conlog) {
        uart_puts("\b \b");
      }
    }
    return;
  }
  if (c >= 32 && c < 127 && line_len < CONSOLE_MAX_CMD_LEN - 1) {
    line[line_len++] = c;
    if (!conlog) {
      char echo[2] = {c, '\0'};
      uart_puts(echo);
    }
  }
}

void console_log(const char *message) {
  uart_puts("[LOG] ");
  uart_puts(message);
  uart_puts("\n");
}
