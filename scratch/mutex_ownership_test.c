#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <unistd.h>

pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_errorcheck;

void *thread_A(void *arg) {
  pid_t tid = syscall(SYS_gettid);
  printf("Thread A: tid=%d, locking mutex...\n", tid);
  pthread_mutex_lock(&mutex);
  printf("Thread A: tid=%d, locked! Sleeping 2 seconds...\n", tid);
  sleep(2);
  printf("Thread A: tid=%d, unlocking...\n", tid);
  pthread_mutex_unlock(&mutex);
  printf("Thread A: tid=%d, done\n", tid);
  return NULL;
}

void *thread_B(void *arg) {
  pid_t tid = syscall(SYS_gettid);
  printf("Thread B: tid=%d, sleeping 1 second...\n", tid);
  sleep(1);
  printf("Thread B: tid=%d, trying to UNLOCK mutex I don't own...\n", tid);
  int ret = pthread_mutex_unlock(&mutex);
  printf("Thread B: tid=%d, pthread_mutex_unlock returned %d\n", tid, ret);
  printf("Thread B: ret=0 means 'success' but behavior is UNDEFINED!\n");
  return NULL;
}

void *thread_C(void *arg) {
  pid_t tid = syscall(SYS_gettid);
  printf("Thread C: tid=%d, trying errorcheck mutex unlock without lock...\n",
         tid);
  int ret = pthread_mutex_unlock(&mutex_errorcheck);
  printf("Thread C: tid=%d, pthread_mutex_unlock returned %d (EPERM=1)\n", tid,
         ret);
  return NULL;
}

int main() {
  pthread_t tA, tB, tC;

  printf("\n=== TEST 1: Normal mutex (UNDEFINED BEHAVIOR) ===\n");
  printf("Main: pid=%d, tid=%d\n", getpid(), (int)syscall(SYS_gettid));

  pthread_create(&tA, NULL, thread_A, NULL);
  pthread_create(&tB, NULL, thread_B, NULL);
  pthread_join(tA, NULL);
  pthread_join(tB, NULL);

  printf("\n=== TEST 2: ERRORCHECK mutex (returns error) ===\n");
  pthread_mutexattr_t attr;
  pthread_mutexattr_init(&attr);
  pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK);
  pthread_mutex_init(&mutex_errorcheck, &attr);

  pthread_create(&tC, NULL, thread_C, NULL);
  pthread_join(tC, NULL);

  printf("\n=== PROOF COMPLETE ===\n");
  return 0;
}
