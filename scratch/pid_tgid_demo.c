#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <unistd.h>

void *grandchild_thread(void *arg) {
  int parent_tid = *(int *)arg;
  printf("    GRANDCHILD: pid=%d, tgid=%d, parent_was=%d\n",
         (int)syscall(SYS_gettid), (int)getpid(), parent_tid);
  sleep(1);
  return NULL;
}

void *child_thread(void *arg) {
  int my_tid = syscall(SYS_gettid);
  int my_tgid = getpid();
  int parent_tid = *(int *)arg;

  printf("  CHILD: pid=%d, tgid=%d, parent_was=%d\n", my_tid, my_tgid,
         parent_tid);

  // Spawn a grandchild thread from this child thread
  pthread_t grandchild;
  pthread_create(&grandchild, NULL, grandchild_thread, &my_tid);
  pthread_join(grandchild, NULL);

  return NULL;
}

int main() {
  int main_tid = syscall(SYS_gettid);
  int main_tgid = getpid();

  printf("MAIN: pid=%d, tgid=%d\n", main_tid, main_tgid);
  printf("MAIN: pid==tgid? %s\n\n",
         main_tid == main_tgid ? "YES (I am group leader)" : "NO");

  pthread_t children[3];

  // Spawn 3 child threads
  for (int i = 0; i < 3; i++) {
    pthread_create(&children[i], NULL, child_thread, &main_tid);
  }

  for (int i = 0; i < 3; i++) {
    pthread_join(children[i], NULL);
  }

  printf("\n=== SUMMARY ===\n");
  printf("All threads (child and grandchild) have tgid=%d\n", main_tgid);
  printf("Only MAIN has pid==tgid\n");
  printf("Every other thread has pid!=tgid\n");

  return 0;
}
