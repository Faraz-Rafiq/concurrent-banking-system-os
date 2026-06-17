#ifndef BANKING_H
#define BANKING_H

/* ============================================================
 * banking.h — Master header for the Concurrent Banking System
 * ============================================================ */

#include <pthread.h>
#include <semaphore.h>
#include <time.h>
#include <stdint.h>

/* ─── System-wide Constants ─────────────────────────────── */
#define MAX_CUSTOMERS          20
#define MAX_ACCOUNTS           20
#define MAX_RESOURCES          5
#define MAX_PAGES              16
#define PHYSICAL_FRAMES        8
#define ROUND_ROBIN_QUANTUM    3
#define MAX_DEPOSIT_THREADS    3
#define CORPORATE_PAYROLL_N    4    /* sub-threads per corporate client      */
#define MAX_PAGE_LOG           64   /* max page refs recorded per customer   */
#define LOG_FILE               "logs/bank_transactions.log"
#define GANTT_FILE             "logs/gantt_chart.html"

/* ─── Customer Types ────────────────────────────────────── */
typedef enum {
    REGULAR        = 0,
    PREMIUM        = 1,
    LOAN_APPLICANT = 2,
    CORPORATE      = 3,
    VIP            = 4
} CustomerType;

static const int CUSTOMER_PRIORITY[] = {1, 2, 3, 4, 5};

static const char *CUSTOMER_TYPE_STR[] __attribute__((unused)) = {
    "Regular", "Premium", "LoanApplicant", "Corporate", "VIP"
};

/* ─── Transaction Types ─────────────────────────────────── */
typedef enum {
    TXN_DEPOSIT    = 0,
    TXN_WITHDRAW   = 1,
    TXN_LOAN_REQ   = 2,
    TXN_BALANCE    = 3,
    TXN_TRANSFER   = 4
} TransactionType;

static const char *TXN_TYPE_STR[] __attribute__((unused)) = {
    "DEPOSIT", "WITHDRAW", "LOAN_REQUEST", "BALANCE", "TRANSFER"
};

/* ─── Scheduler Algorithms ──────────────────────────────── */
typedef enum {
    SCHED_FCFS         = 0,
    SCHED_PRIORITY     = 1,
    SCHED_ROUND_ROBIN  = 2
} SchedulerAlgo;

/* ─── Account ────────────────────────────────────────────── */
typedef struct {
    int             id;
    double          balance;
    pthread_mutex_t lock;
} Account;

/* ─── IPC Request Message (customer → server) ───────────── */
typedef struct {
    long            mtype;
    int             customer_id;
    int             account_id;
    TransactionType txn_type;
    double          amount;
    int             to_account_id;
    int             resource_request[MAX_RESOURCES];
} BankMessage;

/* ─── IPC Response Message (server → customer) ─────────── */
typedef struct {
    int    customer_id;
    int    success;          /* 1 = OK, 0 = denied/failed                   */
    double balance_after;
    char   message[64];
} BankResponse;

/* ─── Customer / Thread Control Block ──────────────────────*/
typedef struct {
    int             id;
    CustomerType    type;
    int             priority;
    int             burst_time;
    int             remaining_time;
    int             arrival_time;
    int             start_time;
    int             finish_time;
    int             account_id;

    /* Memory: page refs logged during thread execution */
    int             page_log[MAX_PAGE_LOG];
    int             page_log_len;
    pthread_mutex_t page_log_lock;

    pthread_t       thread;

    /* Two-way IPC pipes:
       req_pipe: customer writes → server reads
       res_pipe: server writes  → customer reads  */
    int             req_pipe[2];
    int             res_pipe[2];
} Customer;

/* ─── Scheduling Metrics ────────────────────────────────── */
typedef struct {
    int    customer_id;
    int    arrival_time;
    int    start_time;
    int    finish_time;
    int    waiting_time;
    int    turnaround_time;
    char   type_str[20];
} SchedMetric;

/* ─── Banker's Algorithm State ──────────────────────────── */
typedef struct {
    int             available[MAX_RESOURCES];
    int             maximum[MAX_CUSTOMERS][MAX_RESOURCES];
    int             allocation[MAX_CUSTOMERS][MAX_RESOURCES];
    int             need[MAX_CUSTOMERS][MAX_RESOURCES];
    int             num_customers;
    int             num_resources;
    pthread_mutex_t lock;
} BankerState;

/* ─── Page Replacement State ────────────────────────────── */
typedef struct {
    int  frames[PHYSICAL_FRAMES];
    int  num_frames;
    long page_faults;
    long page_hits;
    int  lru_counter[PHYSICAL_FRAMES];
    int  lru_clock;
    int  fifo_ptr;
} PageTable;

/* ─── Globals ───────────────────────────────────────────── */
extern Account         g_accounts[MAX_ACCOUNTS];
extern Customer        g_customers[MAX_CUSTOMERS];
extern BankerState     g_banker;
extern sem_t           g_deposit_sem;
extern pthread_mutex_t g_log_mutex;

/* ─── Prototypes ────────────────────────────────────────── */
/* accounts.c  */ void   account_init(int id, double balance);
                  int    account_deposit(int id, double amt);
                  int    account_withdraw(int id, double amt);
                  double account_balance(int id);
                  int    account_transfer(int from, int to, double amt);

/* scheduler.c */ void   sched_run(SchedulerAlgo algo, Customer *c,
                                   int n, SchedMetric *m);
                  void   sched_print_metrics(SchedMetric *m, int n,
                                             SchedulerAlgo algo);
                  void   sched_gantt_html(SchedMetric *m, int n,
                                          SchedulerAlgo algo);

/* banker.c    */ void   banker_init(int nc, int nr, int avail[],
                                     int max[][MAX_RESOURCES]);
                  int    banker_request(int cust_id, int req[]);
                  void   banker_release(int cust_id, int rel[]);
                  int    banker_is_safe(void);

/* ipc.c       */ void   ipc_server_start(void);
                  void   ipc_send_request(int wfd, BankMessage *msg);
                  int    ipc_recv_response(int rfd, BankResponse *resp);

/* memory.c    */ void   memory_init(PageTable *pt, int num_frames);
                  int    memory_access_fifo(PageTable *pt, int page);
                  int    memory_access_lru(PageTable *pt, int page);
                  void   memory_print_stats(PageTable *pt, const char *name);

/* logger.c    */ void   log_init(void);
                  void   log_event(const char *fmt, ...);
                  void   log_close(void);

/* customer.c  */ void  *customer_thread_fn(void *arg);
                  void   customer_init_all(int n);

#endif /* BANKING_H */