// User-level threads with cooperative scheduling.
#include "kernel/types.h"
#include "user/user.h"

#define NTHREAD   8
#define STACKSIZE 8192

enum tstate { FREE, RUNNABLE, EXITED };

struct context {
  uint64 ra;
  uint64 sp;
  uint64 s[12]; // s0..s11
};

struct thread {
  char stack[STACKSIZE] __attribute__((aligned(16)));
  struct context ctx;
  enum tstate state;
  void (*fn)(void *);
  void *arg;
};

struct mutex {
  int locked;
};

static struct thread threads[NTHREAD];
static int current;

void thread_switch(struct context *old, struct context *new);
void thread_exit(void) __attribute__((noreturn));

void
thread_init(void)
{
  memset(threads, 0, sizeof(threads));
  current = 0;
  threads[0].state = RUNNABLE;
}

// First code a new thread runs: its context's ra points here.
static void
thread_start(void)
{
  struct thread *t = &threads[current];
  t->fn(t->arg);
  thread_exit();
}

int
thread_create(void (*fn)(void *), void *arg)
{
  for (int i = 1; i < NTHREAD; i++) {
    struct thread *t = &threads[i];
    if (t->state != FREE)
      continue;
    memset(&t->ctx, 0, sizeof(t->ctx));
    t->ctx.ra = (uint64)thread_start;
    t->ctx.sp = (uint64)(t->stack + STACKSIZE);
    t->fn = fn;
    t->arg = arg;
    t->state = RUNNABLE;
    return i;
  }
  return -1;
}

void
thread_yield(void)
{
  for (int i = 1; i < NTHREAD; i++) {
    int next = (current + i) % NTHREAD;
    if (threads[next].state == RUNNABLE) {
      int old = current;
      current = next;
      thread_switch(&threads[old].ctx, &threads[next].ctx);
      return;
    }
  }
}

void
thread_exit(void)
{
  threads[current].state = EXITED;
  thread_yield(); // never returns here unless no thread is left to run
  exit(0);
}

int
thread_join(int tid)
{
  if (tid < 0 || tid >= NTHREAD || tid == current || threads[tid].state == FREE)
    return -1;
  while (threads[tid].state != EXITED)
    thread_yield();
  threads[tid].state = FREE;
  return 0;
}

int
thread_self(void)
{
  return current;
}

void
mutex_lock(struct mutex *m)
{
  while (__sync_lock_test_and_set(&m->locked, 1))
    thread_yield();
}

void
mutex_unlock(struct mutex *m)
{
  __sync_lock_release(&m->locked);
}

// ---- self-test (weak so a grader's own main can replace it) ----

static int order[64];
static int norder;
static struct mutex mu;
static int counter;

static void
check(int ok, char *what)
{
  if (!ok) {
    printf("uthread: FAIL %s\n", what);
    exit(1);
  }
}

static void
worker(void *arg)
{
  for (int i = 0; i < 3; i++) {
    order[norder++] = thread_self();
    thread_yield();
  }
}

static void
locker(void *arg)
{
  for (int i = 0; i < 100; i++) {
    mutex_lock(&mu);
    int c = counter;
    thread_yield(); // others must block on the mutex here
    counter = c + 1;
    mutex_unlock(&mu);
  }
}

static void
quitter(void *arg)
{
  *(int *)arg = thread_self();
  thread_exit();
}

__attribute__((weak)) int
main(void)
{
  thread_init();
  check(thread_self() == 0, "self 0");
  check(thread_join(0) == -1 && thread_join(3) == -1 && thread_join(99) == -1, "bad join");

  // round-robin in id order: 1,2,3 each run once per round
  int a = thread_create(worker, 0), b = thread_create(worker, 0), c = thread_create(worker, 0);
  check(a == 1 && b == 2 && c == 3, "ids");
  check(norder == 0, "create does not run");
  thread_join(a);
  thread_join(b);
  thread_join(c);
  int want[] = {1, 2, 3, 1, 2, 3, 1, 2, 3};
  check(norder == 9, "count");
  for (int i = 0; i < 9; i++)
    check(order[i] == want[i], "order");

  // slot limit: 7 threads besides thread 0
  int ids[7], got = -2;
  for (int i = 0; i < 7; i++)
    check((ids[i] = thread_create(quitter, &got)) == i + 1, "fill slots");
  check(thread_create(quitter, &got) == -1, "full");
  for (int i = 0; i < 7; i++)
    check(thread_join(ids[i]) == 0, "join");
  check(got == 7, "thread_exit");
  check(thread_join(ids[0]) == -1, "join freed");

  // mutex
  for (int i = 0; i < 4; i++)
    ids[i] = thread_create(locker, 0);
  for (int i = 0; i < 4; i++)
    thread_join(ids[i]);
  check(counter == 400, "mutex");

  thread_yield(); // nobody else runnable: returns at once
  printf("uthread: OK\n");
  exit(0);
}
