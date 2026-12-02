// Self-check for vmstat: invariants and lazy sbrk accounting.
#include "kernel/types.h"
#include "kernel/vmstat.h"
#include "user/user.h"

static void
check(int ok, char *what)
{
  if (!ok) {
    printf("vmstattest: FAIL %s\n", what);
    exit(1);
  }
}

int
main(void)
{
  struct vmstat a, b, c;

  check(vmstat(&a) == 0, "vmstat");
  check(a.resident + a.lazy == (a.sz + 4095) / 4096, "resident+lazy");
  check(a.ptpages >= 3, "ptpages");
  check(vmstat((struct vmstat *)0xffffffffff) == -1, "bad pointer");

  sbrklazy(10 * 4096);
  check(vmstat(&b) == 0, "vmstat2");
  check(b.lazy == a.lazy + 10 && b.resident == a.resident, "lazy grows");

  char *p = (char *)a.sz;
  p[0] = 1;
  p[5 * 4096] = 1;
  check(vmstat(&c) == 0, "vmstat3");
  check(c.resident == b.resident + 2 && c.lazy == b.lazy - 2, "faults map pages");
  check(c.freepages < b.freepages, "freepages drops");
  printf("sz=%ld resident=%ld lazy=%ld ptpages=%ld freepages=%ld\n",
         c.sz, c.resident, c.lazy, c.ptpages, c.freepages);
  printf("vmstattest: OK\n");
  exit(0);
}
