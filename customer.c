/* ============================================================
 * customer.c — Customer thread logic
 *
 * Fixes applied:
 *  1. TWO-WAY IPC: each customer reads the BankResponse back
 *     from the server after every request (req_pipe + res_pipe).
 *  2. CORPORATE MULTI-THREADING: a corporate customer spawns
 *     CORPORATE_PAYROLL_N sub-threads, each making a deposit,
 *     simulating a payroll run for multiple employees.
 *  3. PAGE LOGGING: every customer records which virtual pages
 *     it "accesses" based on its transaction pattern. These
 *     logs feed the real per-customer memory simulation.
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include "../include/banking.h"

extern int g_num_customers;

Customer g_customers[MAX_CUSTOMERS];

/* ── page_touch ──────────────────────────────────────────── */
/* Record a virtual page access in the customer's page log.  */
static void page_touch(Customer *c, int page) {
    pthread_mutex_lock(&c->page_log_lock);
    if (c->page_log_len < MAX_PAGE_LOG)
        c->page_log[c->page_log_len++] = page % MAX_PAGES;
    pthread_mutex_unlock(&c->page_log_lock);
}

/* ── send_and_recv ───────────────────────────────────────── */
/* Helper: send a request and block until the server responds. */
static BankResponse send_and_recv(Customer *c, BankMessage *msg) {
    ipc_send_request(c->req_pipe[1], msg);

    BankResponse resp;
    memset(&resp, 0, sizeof(resp));
    ipc_recv_response(c->res_pipe[0], &resp);

    log_event("IPC REPLY     | cust=%d [%s] \"%s\"",
              c->id,
              resp.success ? "OK" : "FAIL",
              resp.message);
    return resp;
}

/* ── payroll_thread_fn ───────────────────────────────────── */
/* Sub-thread for corporate payroll: deposits employee salary */
typedef struct { int account_id; double amount; int emp_id; } PayrollArg;

static void *payroll_thread_fn(void *arg) {
    PayrollArg *pa = (PayrollArg *)arg;
    log_event("PAYROLL THREAD| employee=%d acct=%d salary=%.2f",
              pa->emp_id, pa->account_id, pa->amount);
    /* Direct account deposit — payroll threads bypass IPC for simplicity */
    account_deposit(pa->account_id, pa->amount);
    free(pa);
    return NULL;
}

/* ── customer_init_all ───────────────────────────────────── */
void customer_init_all(int n) {
    g_num_customers = n;
    CustomerType types[] = {REGULAR, PREMIUM, LOAN_APPLICANT, CORPORATE, VIP};

    for (int i = 0; i < n; i++) {
        g_customers[i].id             = i;
        g_customers[i].type           = types[i % 5];
        g_customers[i].priority       = CUSTOMER_PRIORITY[types[i % 5]];
        g_customers[i].burst_time     = 3 + (i % 4);
        g_customers[i].remaining_time = g_customers[i].burst_time;
        g_customers[i].arrival_time   = i;
        g_customers[i].account_id     = i % MAX_ACCOUNTS;
        g_customers[i].page_log_len   = 0;
        pthread_mutex_init(&g_customers[i].page_log_lock, NULL);

        /* Create bidirectional pipes */
        if (pipe(g_customers[i].req_pipe) != 0 ||
            pipe(g_customers[i].res_pipe) != 0) {
            perror("pipe");
            exit(EXIT_FAILURE);
        }

        log_event("CUSTOMER INIT | id=%d type=%s priority=%d burst=%d acct=%d",
                  i, CUSTOMER_TYPE_STR[g_customers[i].type],
                  g_customers[i].priority,
                  g_customers[i].burst_time,
                  g_customers[i].account_id);
    }
}

/* ── customer_thread_fn ──────────────────────────────────── */
void *customer_thread_fn(void *arg) {
    Customer *c = (Customer *)arg;

    log_event("THREAD START  | cust=%d (%s)",
              c->id, CUSTOMER_TYPE_STR[c->type]);

    usleep(c->arrival_time * 20000);   /* staggered arrival */

    BankMessage msg;
    memset(&msg, 0, sizeof(msg));
    msg.mtype       = c->id + 1;
    msg.customer_id = c->id;
    msg.account_id  = c->account_id;

    switch (c->type) {

        /* ── REGULAR ──────────────────────────────────────── */
        case REGULAR:
            /* Page accesses: code page 0, data page 1 */
            page_touch(c, 0); page_touch(c, 1);

            msg.txn_type = TXN_DEPOSIT;
            msg.amount   = 200.0 + c->id * 10;
            send_and_recv(c, &msg);
            page_touch(c, 1);

            msg.txn_type = TXN_WITHDRAW;
            msg.amount   = 50.0;
            send_and_recv(c, &msg);
            page_touch(c, 0); page_touch(c, 2);
            break;

        /* ── PREMIUM ──────────────────────────────────────── */
        case PREMIUM:
            page_touch(c, 0); page_touch(c, 3);

            msg.txn_type = TXN_DEPOSIT;
            msg.amount   = 1000.0 + c->id * 50;
            send_and_recv(c, &msg);
            page_touch(c, 3); page_touch(c, 1);

            msg.txn_type = TXN_BALANCE;
            msg.amount   = 0;
            send_and_recv(c, &msg);
            page_touch(c, 0); page_touch(c, 4);
            break;

        /* ── LOAN APPLICANT ───────────────────────────────── */
        case LOAN_APPLICANT:
            page_touch(c, 0); page_touch(c, 5);

            msg.txn_type = TXN_LOAN_REQ;
            msg.amount   = 5000.0;
            for (int j = 0; j < MAX_RESOURCES; j++)
                msg.resource_request[j] = 1;
            {
                BankResponse r = send_and_recv(c, &msg);
                page_touch(c, 5);
                if (!r.success)
                    log_event("LOAN RESULT   | cust=%d loan was DENIED by Banker's Algo",
                              c->id);
                else
                    log_event("LOAN RESULT   | cust=%d loan GRANTED, new balance=%.2f",
                              c->id, r.balance_after);
            }
            page_touch(c, 2); page_touch(c, 0);
            break;

        /* ── CORPORATE (multi-threaded payroll) ───────────── */
        case CORPORATE: {
            page_touch(c, 0); page_touch(c, 6);

            /* First: deposit company funds via IPC */
            msg.txn_type = TXN_DEPOSIT;
            msg.amount   = 5000.0;
            send_and_recv(c, &msg);
            page_touch(c, 6);

            /* Spawn CORPORATE_PAYROLL_N sub-threads for employee payroll */
            pthread_t payroll_threads[CORPORATE_PAYROLL_N];
            log_event("CORPORATE     | cust=%d spawning %d payroll threads",
                      c->id, CORPORATE_PAYROLL_N);

            for (int e = 0; e < CORPORATE_PAYROLL_N; e++) {
                PayrollArg *pa = malloc(sizeof(PayrollArg));
                pa->account_id = c->account_id;
                pa->amount     = 500.0 + e * 100;  /* different salary per employee */
                pa->emp_id     = e + 1;
                pthread_create(&payroll_threads[e], NULL,
                               payroll_thread_fn, pa);
                page_touch(c, (6 + e) % MAX_PAGES);
            }
            for (int e = 0; e < CORPORATE_PAYROLL_N; e++)
                pthread_join(payroll_threads[e], NULL);

            log_event("CORPORATE     | cust=%d all %d payroll threads joined",
                      c->id, CORPORATE_PAYROLL_N);

            /* Finally: inter-account transfer */
            msg.txn_type      = TXN_TRANSFER;
            msg.amount        = 1000.0;
            msg.to_account_id = (c->account_id + 1) % MAX_ACCOUNTS;
            send_and_recv(c, &msg);
            page_touch(c, 7); page_touch(c, 0);
            break;
        }

        /* ── VIP ──────────────────────────────────────────── */
        case VIP:
            page_touch(c, 0); page_touch(c, 8);

            msg.txn_type = TXN_DEPOSIT;
            msg.amount   = 10000.0;
            send_and_recv(c, &msg);
            page_touch(c, 8); page_touch(c, 1);

            msg.txn_type = TXN_WITHDRAW;
            msg.amount   = 3000.0;
            send_and_recv(c, &msg);
            page_touch(c, 1); page_touch(c, 9 % MAX_PAGES);

            msg.txn_type = TXN_BALANCE;
            msg.amount   = 0;
            send_and_recv(c, &msg);
            page_touch(c, 0); page_touch(c, 2);
            break;
    }

    /* Close our write end of req_pipe → server sees EOF and closes */
    close(c->req_pipe[1]);
    c->req_pipe[1] = -1;

    log_event("THREAD DONE   | cust=%d (%s) page_refs=%d",
              c->id, CUSTOMER_TYPE_STR[c->type], c->page_log_len);
    return NULL;
}