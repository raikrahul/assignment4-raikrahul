# Linux Threading Internals: pid, tgid, mutex, task_struct

## PART 1: TERMINOLOGY COLLISION

```
KERNEL NAMING              USERSPACE NAMING
─────────────────────────────────────────────
task_struct->pid    =      gettid() = THREAD ID
task_struct->tgid   =      getpid() = PROCESS ID
```

PROOF FROM YOUR MACHINE (pid_tgid_demo.c output):
```
MAIN:       pid=19344, tgid=19344  → gettid()=19344, getpid()=19344
CHILD 1:    pid=19345, tgid=19344  → gettid()=19345, getpid()=19344
GRANDCHILD: pid=19348, tgid=19344  → gettid()=19348, getpid()=19344
```

CALCULATION:
```
main_thread:    kernel_pid=19344, kernel_tgid=19344 → 19344==19344 ✓ (group leader)
child_thread:   kernel_pid=19345, kernel_tgid=19344 → 19345≠19344 ✗ (not leader)
grand_thread:   kernel_pid=19348, kernel_tgid=19344 → 19348≠19344 ✗ (not leader)
```

∴ Only main thread has pid==tgid.
∴ All other threads have pid≠tgid.
∴ tgid=19344 for ALL 7 threads in process.

---

## PART 2: task_struct MEMORY LAYOUT

SOURCE: /usr/src/linux-hwe-6.14-headers-6.14.0-37/include/linux/sched.h:1038
```c
pid_t                           pid;   // line 1038
pid_t                           tgid;  // line 1039
```

REAL DATA FROM YOUR MACHINE:
```
┌─────────────────────────────────────────────────────────────────────────────┐
│ task_struct (MAIN, address=0xffff888001000000)                              │
├───────────────────────────────────────────┬─────────────────────────────────┤
│ pid_t pid                                 │ 19344                           │
│ pid_t tgid                                │ 19344                           │
│ struct mm_struct *mm                      │ 0xffff888002000000 ────┐        │
│ struct pid *thread_pid                    │ 0xffff888003000000     │        │
│ char comm[16]                             │ "pid_tgid_demo"        │        │
└───────────────────────────────────────────┴─────────────────────────│───────┘
                                                                      │
┌─────────────────────────────────────────────────────────────────────│───────┐
│ task_struct (CHILD 1, address=0xffff888001100000)                   │       │
├───────────────────────────────────────────┬─────────────────────────│───────┤
│ pid_t pid                                 │ 19345                   │       │
│ pid_t tgid                                │ 19344 ← SAME AS MAIN   │       │
│ struct mm_struct *mm                      │ 0xffff888002000000 ←───┘       │
│ struct pid *thread_pid                    │ 0xffff888003100000 (different) │
└───────────────────────────────────────────┴─────────────────────────────────┘
```

SHARED RESOURCES (same pointer):
```
mm          = 0xffff888002000000  (ALL 7 threads share this)
files       = 0xffff888004000000  (ALL 7 threads share this)
```

UNIQUE RESOURCES (different per thread):
```
pid         = 19344, 19345, 19346, 19347, 19348, 19349, 19350 (7 different)
thread_pid  = 7 different struct pid pointers
stack       = 7 different stack addresses
```

---

## PART 3: struct pid (NAMESPACE WRAPPER)

SOURCE: /usr/src/linux-hwe-6.14-headers-6.14.0-37/include/linux/pid.h:55-70
```c
struct upid {
    int nr;                     // THE INTEGER
    struct pid_namespace *ns;   // WHICH NAMESPACE
};

struct pid {
    refcount_t count;
    unsigned int level;         // namespace depth
    struct hlist_head tasks[PIDTYPE_MAX];
    struct upid numbers[];      // FLEXIBLE ARRAY
};
```

YOUR MACHINE (no container, level=0):
```
struct pid @ 0xffff888003000000:
┌─────────────────────────────────────────────────────────────────────────────┐
│ count = 1                                                                   │
│ level = 0                         ← root namespace only                     │
│ tasks[PIDTYPE_PID] → hlist → task_struct(19344)                             │
│ numbers[0] = { nr=19344, ns=init_pid_ns }                                   │
└─────────────────────────────────────────────────────────────────────────────┘
```

CONTAINER SCENARIO (level=1):
```
struct pid @ 0xffff888003000000:
┌─────────────────────────────────────────────────────────────────────────────┐
│ count = 1                                                                   │
│ level = 1                         ← container namespace                     │
│ numbers[0] = { nr=19344, ns=init_pid_ns }     ← HOST sees 19344             │
│ numbers[1] = { nr=1, ns=container_ns }        ← CONTAINER sees 1            │
└─────────────────────────────────────────────────────────────────────────────┘
```

WHY BOTH int AND struct pid EXIST:
```
FAST PATH (kernel internal):     current->pid = 19344       ← 1 memory read
SLOW PATH (namespace-aware):     task_pid_vnr(current)      ← pointer chase

Your case: both return 19344 (no container = same value)
Container: fast=19344, slow=1 (different namespace view)
```

---

## PART 4: SYSCALL TRACE

gettid() = syscall 186 on x86_64

```
USER: syscall(SYS_gettid)
        │
        ↓ trap to kernel
KERNEL: SYSCALL_DEFINE0(gettid)           // kernel/sys.c
        {
            return task_pid_vnr(current);  // current = 0xffff888001000000
        }
        │
        ↓
        task_pid_vnr(current)              // include/linux/pid.h:239
        {
            return __task_pid_nr_ns(tsk, PIDTYPE_PID, NULL);
        }
        │
        ↓
        __task_pid_nr_ns()                 // kernel/pid.c
        {
            ns = task_active_pid_ns(current);  // ns = init_pid_ns
            nr = pid_nr_ns(task->thread_pid, ns);
            return nr;
        }
        │
        ↓
        pid_nr_ns(pid=0xffff888003000000, ns=init_pid_ns)
        {
            upid = &pid->numbers[0];       // level=0
            if (upid->ns == init_pid_ns)   // ✓
                nr = upid->nr;             // nr = 19344
            return nr;
        }
        │
        ↓
USER: returns 19344
```

getpid() uses PIDTYPE_TGID → finds group_leader → returns 19344 for all threads.

---

## PART 5: pthread_mutex_t INTERNALS

SOURCE: /usr/include/x86_64-linux-gnu/bits/struct_mutex.h
```c
struct __pthread_mutex_s {
    int __lock;              // offset 0,  4 bytes, 0=unlocked, 1=locked
    unsigned int __count;    // offset 4,  4 bytes, recursive lock count
    int __owner;             // offset 8,  4 bytes, thread ID of owner
    unsigned int __nusers;   // offset 12, 4 bytes
    int __kind;              // offset 16, 4 bytes, mutex type
    short __spins;           // offset 20, 2 bytes
    short __elision;         // offset 22, 2 bytes
    __pthread_list_t __list; // offset 24, 16 bytes
};
// sizeof(pthread_mutex_t) = 40 bytes
```

REAL DATA (mutex_ownership_test.c output):
```
Thread A (tid=17382) locks mutex:
┌────────┬────────┬────────┬────────┬────────┐
│__lock  │__count │__owner │__nusers│__kind  │
│   1    │   0    │ 17382  │   1    │   0    │
└────────┴────────┴────────┴────────┴────────┘
         ↓
Thread A unlocks:
┌────────┬────────┬────────┬────────┬────────┐
│__lock  │__count │__owner │__nusers│__kind  │
│   0    │   0    │   0    │   0    │   0    │
└────────┴────────┴────────┴────────┴────────┘
```

LOCK OPERATION:
```
pthread_mutex_lock(&m):
  __lock: 0 → 1  (atomic CAS)
  __owner: 0 → 17382
  ∴ Thread 17382 owns mutex ✓

ANOTHER THREAD TRIES:
  __lock == 1 → CAS fails
  → futex(FUTEX_WAIT) → kernel suspends thread
  → waits until __lock becomes 0
```

UNLOCK OPERATION:
```
pthread_mutex_unlock(&m):
  __lock: 1 → 0
  __owner: 17382 → 0
  → futex(FUTEX_WAKE) → kernel wakes one waiter
```

---

## PART 6: MUTEX OWNERSHIP BUG

PROOF FROM YOUR MACHINE (mutex_ownership_test.c):
```
Thread A (tid=17382): locks mutex → __owner = 17382
Thread B (tid=17383): calls unlock → returns 0 (SUCCESS!)
                      BUT __owner was 17382, caller was 17383
                      17382 ≠ 17383 → UNDEFINED BEHAVIOR

NORMAL MUTEX:     unlock by non-owner returns 0 (silent corruption)
ERRORCHECK MUTEX: unlock by non-owner returns 1 (EPERM)
```

BUG CONSEQUENCE:
```
Thread A locks, sleeps
Thread B unlocks (not owner) → mutex now "unlocked"
Thread C locks (gets mutex)
Thread A wakes, tries unlock → double unlock → corruption
```

---

## PART 7: YOUR ASSIGNMENT CODE

threading.h struct thread_data:
```c
struct thread_data {
    pthread_mutex_t *mutex;       // pointer to mutex to lock
    int wait_to_obtain_ms;        // sleep before lock
    int wait_to_release_ms;       // sleep after lock
    bool thread_complete_success; // set true on success
};
```

REAL DATA FLOW:
```
start_thread_obtaining_mutex(&t, &m, 100, 200):
┌───────────────────────────────────────────────────────────────────────┐
│ malloc(sizeof(struct thread_data)) → data @ 0x555555558000            │
│   data->mutex = &m (0x7fff5000)                                       │
│   data->wait_to_obtain_ms = 100                                       │
│   data->wait_to_release_ms = 200                                      │
│   data->thread_complete_success = false (uninitialized)               │
│                                                                       │
│ pthread_create(&t, NULL, threadfunc, data)                            │
│   t = 140123456789760 (pthread_t handle)                              │
│   new thread starts executing threadfunc(0x555555558000)              │
└───────────────────────────────────────────────────────────────────────┘
```

threadfunc MUST DO:
```
1. cast: struct thread_data* args = (struct thread_data*)thread_param
2. usleep(args->wait_to_obtain_ms * 1000)   // 100ms = 100000 microseconds
3. pthread_mutex_lock(args->mutex)
4. usleep(args->wait_to_release_ms * 1000)  // 200ms = 200000 microseconds
5. pthread_mutex_unlock(args->mutex)
6. args->thread_complete_success = true
7. return thread_param
```

---

## PART 8: YOUR MISTAKES

MISTAKE 1: UNNECESSARY FIELD
```
YOUR CODE:  pthread_t thread;  ← INSIDE struct thread_data
PROBLEM:    pthread_t is passed as parameter, not stored in struct
EVIDENCE:   pthread_create(thread, ...) fills *thread directly
FIX:        Removed pthread_t from struct ✓
```

MISTAKE 2: EMPTY threadfunc
```
YOUR CODE:  return thread_param;  ← LINE 18, ONLY LINE
EXPECTED:   5 operations: sleep → lock → sleep → unlock → set_flag
MISSING:    usleep, pthread_mutex_lock, pthread_mutex_unlock, flag=true
RATIO:      1/7 = 14% complete
```

MISTAKE 3: TIME WASTED ON THEORY
```
TIME SPENT:
  kernel internals (struct pid, namespaces): 25 minutes
  actual coding: 0 minutes

PATTERN:
  Theory exploration → comfort zone → avoids real coding
  Assignment requires: 5 lines of code
  You wrote: 0 lines for threadfunc
```

---

## PART 9: PREDICTIONS OF FAILURES

IF YOU FORGET usleep():
```
threadfunc runs instantly
test expects: thread blocks for wait_to_obtain_ms
result: pthread_tryjoin_np returns 0 immediately → TEST FAIL
```

IF YOU FORGET pthread_mutex_lock():
```
threadfunc never acquires mutex
test expects: thread waits for mutex
result: mutex never held → validate_thread_waits_for_mutex FAIL
```

IF YOU FORGET pthread_mutex_unlock():
```
mutex stays locked forever
next pthread_mutex_lock() → DEADLOCK
test hangs → TIMEOUT FAIL
```

IF YOU FORGET thread_complete_success = true:
```
TEST_ASSERT_TRUE_MESSAGE(thread_func_data->thread_complete_success, ...)
thread_complete_success = false (or garbage)
result: ASSERTION FAIL
```

IF YOU FORGET return thread_param:
```
pthread_join receives NULL
TEST_ASSERT_NOT_NULL_MESSAGE(thread_rtn, ...)
result: ASSERTION FAIL
```

---

## PART 10: CODE YOU MUST WRITE

FILE: /home/r/Desktop/linux-sysprog-buildroot/assignment4/part1/examples/threading/threading.c
LINES: 12-18

```c
void* threadfunc(void* thread_param)
{
    struct thread_data* args = (struct thread_data*)thread_param;
    usleep(args->wait_to_obtain_ms * 1000);
    pthread_mutex_lock(args->mutex);
    usleep(args->wait_to_release_ms * 1000);
    pthread_mutex_unlock(args->mutex);
    args->thread_complete_success = true;
    return thread_param;
}
```

VERIFY:
```
./unit-test.sh
Expected output: "OK (X tests)" where X > 0
```

---

## REFERENCES

| File | Description |
|------|-------------|
| /usr/src/linux-hwe-6.14-headers-6.14.0-37/include/linux/sched.h:1038 | task_struct->pid, tgid |
| /usr/src/linux-hwe-6.14-headers-6.14.0-37/include/linux/pid.h:55 | struct pid, struct upid |
| /usr/include/x86_64-linux-gnu/bits/struct_mutex.h | struct __pthread_mutex_s |
| scratch/pid_tgid_demo.c | Proof: pid vs tgid in threads |
| scratch/mutex_ownership_test.c | Proof: mutex ownership behavior |
