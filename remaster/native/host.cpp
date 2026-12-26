// Single-player Linux host. No rewind, run-ahead, network or persistent saves.
#include "platform.h"
#include "state.h"
#include "coop/group.h"
#include <ucontext.h>
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>

struct HostFiber {
  ucontext_t context;
  void (*entry)(void *);
  void *arg;
  void *mapping;
  bool used;
};
static thread_local volatile sig_atomic_t inGame;
static HostFiber pool[72], *active;
static ucontext_t root;
constexpr size_t stackSize = 1024 * 1024, guard = 4096;

static void startFiber() {
  active->entry(active->arg);
  hw_panic("fiber returned");
}

extern "C" {
void hw_log(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
}
void hw_panic(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  _exit(70);
}
void host_fibers_begin() {
  if (active || sysconf(_SC_PAGESIZE) != guard)
    hw_panic("bad host context");
}
HostFiber *host_fiber_current() { return active; }
HostFiber *host_fiber_create(void (*entry)(void *), void *arg) {
  for (auto &slot : pool) {
    if (slot.used)
      continue;
    if (!slot.mapping) {
      slot.mapping = mmap(nullptr, stackSize + guard, PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
      if (slot.mapping == MAP_FAILED ||
          mprotect(slot.mapping, guard, PROT_NONE))
        hw_panic("stack allocation failed");
    }
    slot.used = true;
    slot.entry = entry;
    slot.arg = arg;
    if (getcontext(&slot.context))
      hw_panic("getcontext failed");
    slot.context.uc_stack = {static_cast<char *>(slot.mapping) + guard, 0,
                             stackSize};
    slot.context.uc_link = nullptr;
    makecontext(&slot.context, startFiber, 0);
    return &slot;
  }
  hw_panic("no free stack");
  return nullptr;
}
void host_fiber_delete(HostFiber *f) {
  if (f && f != active)
    f->used = false;
}
void host_fiber_switch(HostFiber *to) {
  if (active == to)
    return;
  if (to && !to->used)
    hw_panic("invalid fiber");
  auto *from = active;
  active = to;
  inGame = to != nullptr;
  if (swapcontext(from ? &from->context : &root, to ? &to->context : &root))
    hw_panic("swapcontext failed");
}
void host_fibers_end() {
  if (active)
    hw_panic("shutdown outside host");
  for (auto &slot : pool)
    if (slot.mapping) {
      munmap(slot.mapping, stackSize + guard);
      slot = {};
    }
}
void host_reserve_hardware_range() {
  void *base = reinterpret_cast<void *>(0x04000000);
  if (mmap(base, 0x04000000, PROT_NONE,
           MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != base)
    hw_panic("hardware address range unavailable");
}
// In-game 32-bit division by zero returns the dividend with zero remainder.
// The title particle fade uses this at the final sample. Restrict the Linux
// fallback to register DIV/IDIV on the game thread, leaving other faults fatal.

static void divideFault(int sig, siginfo_t *info, void *context) {
  auto *regs = static_cast<ucontext_t *>(context)->uc_mcontext.gregs;
  const auto *op = reinterpret_cast<const uint8_t *>(regs[REG_EIP]);
  if (!inGame || info->si_code != FPE_INTDIV || op[0] != 0xf7 ||
      (op[1] & 0xf0) != 0xf0)
    _exit(128 + sig);
  regs[REG_EDX] = 0;
  regs[REG_EIP] =
      static_cast<greg_t>(static_cast<uint32_t>(regs[REG_EIP]) + 2u);
}
void host_install_division_fix() {
  struct sigaction action{};
  action.sa_flags = SA_SIGINFO;
  action.sa_sigaction = divideFault;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGFPE, &action, nullptr))
    hw_panic("cannot install division handler");
}
void host_name_of(const void *ptr, char *out, int n) {
  if (n > 0)
    snprintf(out, n, "%p", ptr);
}
void host_clock(int out[7]) {
  time_t now = time(nullptr);
  tm t{};
  localtime_r(&now, &t);
  out[0] = t.tm_year + 1900;
  out[1] = t.tm_mon + 1;
  out[2] = t.tm_mday;
  out[3] = t.tm_wday;
  out[4] = t.tm_hour;
  out[5] = t.tm_min;
  out[6] = t.tm_sec;
}
int deluxe_quiet = 0;
int state_is_open() { return 0; }
int state_try_begin() { return 0; }
int state_try_pages(const StateTry **) {
  hw_panic("unexpected snapshot");
  return 0;
}
void state_skip(void *, size_t) {}
int group_running() { return 0; }
void group_before_step(const CoopPad *) { hw_panic("multiplayer unsupported"); }
void group_after_step() { hw_panic("multiplayer unsupported"); }
int group_exchange(const void *, uint32_t, uint8_t (*)[64]) {
  hw_panic("multiplayer unsupported");
  return 0;
}
uint64_t group_hash() {
  hw_panic("multiplayer unsupported");
  return 0;
}
}
