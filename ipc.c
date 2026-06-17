/* ============================================================
 * ipc.c — Bidirectional IPC via Anonymous Pipes
 *
 * Each customer has TWO pipes:
 *   req_pipe: customer writes BankMessage  → server reads
 *   res_pipe: server writes  BankResponse  → customer reads
 *
 * This implements the full request/response cycle shown in the
 * project spec: customer sends a request, server processes it
 * and sends back "Transaction Successful" or "Denied".
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include "../include/banking.h"

extern Customer  g_customers[MAX_CUSTOMERS];
extern int       g_num_customers;
int              g_num_customers = 0;

/* ── ipc_build_response ──────────────────────────────────── */
static void ipc_build_response(BankResponse *resp, int cust_id,
                                int success, double bal,
                                const char *msg) {
    resp->customer_id  = cust_id;
    resp->success      = success;
    resp->balance_after = bal;
    strncpy(resp->message, msg, sizeof(resp->message) - 1);
    resp->message[sizeof(resp->message) - 1] = '\0';
}

/* ── ipc_dispatch ────────────────────────────────────────── */
static void ipc_dispatch(BankMessage *msg, int res_wfd) {
    BankResponse resp;
    memset(&resp, 0, sizeof(resp));

    log_event("IPC SERVER | cust=%d type=%s acct=%d amt=%.2f",
              msg->customer_id,
              TXN_TYPE_STR[msg->txn_type],
              msg->account_id,
              msg->amount);

    switch (msg->txn_type) {

        case TXN_DEPOSIT: {
            int r = account_deposit(msg->account_id, msg->amount);
            double bal = account_balance(msg->account_id);
            ipc_build_response(&resp, msg->customer_id,
                               r == 0, bal,
                               r == 0 ? "Deposit successful"
                                      : "Deposit failed");
            break;
        }
        case TXN_WITHDRAW: {
            int r = account_withdraw(msg->account_id, msg->amount);
            double bal = account_balance(msg->account_id);
            ipc_build_response(&resp, msg->customer_id,
                               r == 0, bal,
                               r == 0 ? "Withdrawal successful"
                                      : "Insufficient funds");
            break;
        }
        case TXN_BALANCE: {
            double bal = account_balance(msg->account_id);
            ipc_build_response(&resp, msg->customer_id, 1, bal,
                               "Balance query successful");
            break;
        }
        case TXN_TRANSFER: {
            int r = account_transfer(msg->account_id,
                                     msg->to_account_id, msg->amount);
            double bal = account_balance(msg->account_id);
            ipc_build_response(&resp, msg->customer_id,
                               r == 0, bal,
                               r == 0 ? "Transfer successful"
                                      : "Transfer failed");
            break;
        }
        case TXN_LOAN_REQ: {
            /* Gate through Banker's Algorithm */
            int granted = banker_request(msg->customer_id,
                                          msg->resource_request);
            if (granted == 0) {
                account_deposit(msg->account_id, msg->amount);
                double bal = account_balance(msg->account_id);
                banker_release(msg->customer_id, msg->resource_request);
                ipc_build_response(&resp, msg->customer_id, 1, bal,
                                   "Loan granted — safe state confirmed");
            } else {
                double bal = account_balance(msg->account_id);
                ipc_build_response(&resp, msg->customer_id, 0, bal,
                                   "Loan DENIED — would cause unsafe state");
            }
            break;
        }
    }

    /* Send response back to customer through res_pipe */
    log_event("IPC RESPONSE  | cust=%d [%s] %s bal=%.2f",
              resp.customer_id,
              resp.success ? "OK" : "DENIED",
              resp.message,
              resp.balance_after);

    write(res_wfd, &resp, sizeof(BankResponse));
}

/* ── ipc_server_thread ───────────────────────────────────── */
static void *ipc_server_thread(void *arg) {
    (void)arg;
    log_event("IPC SERVER STARTED | monitoring %d customer pipes",
              g_num_customers);

    BankMessage msg;
    int active = g_num_customers;

    while (active > 0) {
        for (int i = 0; i < g_num_customers; i++) {
            int rfd = g_customers[i].req_pipe[0];
            int wfd = g_customers[i].res_pipe[1];
            if (rfd < 0) continue;

            int flags = fcntl(rfd, F_GETFL, 0);
            fcntl(rfd, F_SETFL, flags | O_NONBLOCK);

            ssize_t n = read(rfd, &msg, sizeof(BankMessage));
            if (n == (ssize_t)sizeof(BankMessage)) {
                ipc_dispatch(&msg, wfd);
            } else if (n == 0) {
                close(rfd);
                close(wfd);
                g_customers[i].req_pipe[0] = -1;
                g_customers[i].res_pipe[1] = -1;
                active--;
                log_event("IPC SERVER | cust=%d pipe closed (active=%d)",
                          g_customers[i].id, active);
            }
        }
        usleep(1000);
    }

    log_event("IPC SERVER DONE | all customer pipes drained");
    return NULL;
}

/* ── ipc_server_start ────────────────────────────────────── */
void ipc_server_start(void) {
    pthread_t tid;
    pthread_create(&tid, NULL, ipc_server_thread, NULL);
    pthread_detach(tid);
    log_event("IPC SERVER THREAD | detached and running");
}

/* ── ipc_send_request ────────────────────────────────────── */
void ipc_send_request(int wfd, BankMessage *msg) {
    ssize_t w = write(wfd, msg, sizeof(BankMessage));
    if (w != (ssize_t)sizeof(BankMessage))
        perror("[IPC] ipc_send_request: write failed");
}

/* ── ipc_recv_response ───────────────────────────────────── */
int ipc_recv_response(int rfd, BankResponse *resp) {
    ssize_t n = read(rfd, resp, sizeof(BankResponse));
    return (n == (ssize_t)sizeof(BankResponse)) ? 1 : 0;
}