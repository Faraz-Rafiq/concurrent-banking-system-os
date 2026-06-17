/* ============================================================
 * banker.c — Banker's Algorithm (Deadlock Avoidance)
 *
 * Models a fixed pool of bank credit across MAX_RESOURCES types
 * (e.g., short-term credit, mortgage credit, personal loan, etc.).
 *
 * Loan Applicants submit a resource request vector.
 * Before granting, we run the Safety Algorithm to verify that
 * the resulting state is still safe (no circular wait).
 * If unsafe, the request is denied and the customer must retry.
 *
 * Data structures (per Silberschatz textbook):
 *   available[j]         — currently free units of resource j
 *   maximum[i][j]        — max customer i may ever need of j
 *   allocation[i][j]     — currently allocated to customer i
 *   need[i][j]           — maximum[i][j] - allocation[i][j]
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/banking.h"

/* Global Banker state (extern declared in banking.h) */
BankerState g_banker;

/* ── banker_init ─────────────────────────────────────────── */
void banker_init(int num_customers, int num_resources,
                 int available[], int maximum[][MAX_RESOURCES]) {
    g_banker.num_customers = num_customers;
    g_banker.num_resources = num_resources;
    pthread_mutex_init(&g_banker.lock, NULL);

    for (int j = 0; j < num_resources; j++)
        g_banker.available[j] = available[j];

    for (int i = 0; i < num_customers; i++) {
        for (int j = 0; j < num_resources; j++) {
            g_banker.maximum[i][j]    = maximum[i][j];
            g_banker.allocation[i][j] = 0;          /* nothing allocated yet */
            g_banker.need[i][j]       = maximum[i][j];
        }
    }

    log_event("BANKER INIT | customers=%d resources=%d available=%d,%d,%d,%d,%d",
              num_customers, num_resources,
              available[0], available[1], available[2],
              available[3], available[4]);
}

/* ── banker_is_safe (internal) ───────────────────────────── */
/*
 * Safety Algorithm — O(n²·r)
 * Simulates allocating all "need" amounts and checks whether
 * a safe sequence exists where every process can eventually finish.
 * Returns 1 if safe, 0 if unsafe.
 *
 * Caller MUST hold g_banker.lock before calling this.
 */
int banker_is_safe(void) {
    int n = g_banker.num_customers;
    int r = g_banker.num_resources;

    int work[MAX_RESOURCES];
    int finish[MAX_CUSTOMERS];

    memcpy(work, g_banker.available, r * sizeof(int));
    memset(finish, 0, n * sizeof(int));

    int safe_seq[MAX_CUSTOMERS];
    int seq_idx = 0;

    int found;
    do {
        found = 0;
        for (int i = 0; i < n; i++) {
            if (finish[i]) continue;

            /* Check if need[i] ≤ work */
            int feasible = 1;
            for (int j = 0; j < r; j++) {
                if (g_banker.need[i][j] > work[j]) {
                    feasible = 0;
                    break;
                }
            }

            if (feasible) {
                /* Simulate customer i finishing: release resources */
                for (int j = 0; j < r; j++)
                    work[j] += g_banker.allocation[i][j];
                finish[i]           = 1;
                safe_seq[seq_idx++] = i;
                found               = 1;
            }
        }
    } while (found);

    /* All customers finish → safe state */
    for (int i = 0; i < n; i++)
        if (!finish[i]) return 0;

    /* Log the safe sequence */
    char seq_buf[256] = {0};
    for (int k = 0; k < seq_idx; k++) {
        char tmp[16];
        snprintf(tmp, sizeof(tmp), "P%d ", safe_seq[k]);
        strncat(seq_buf, tmp, sizeof(seq_buf) - strlen(seq_buf) - 1);
    }
    log_event("BANKER SAFE SEQ | %s", seq_buf);
    return 1;
}

/* ── banker_request ──────────────────────────────────────── */
/*
 * Resource-Request Algorithm (per Silberschatz §8.6.3)
 *   1. Verify request ≤ need[cust_id]
 *   2. Verify request ≤ available
 *   3. Tentatively allocate and run safety check
 *   4. Grant if safe, else roll back and deny
 * Returns 0 on grant, -1 on denial.
 */
int banker_request(int cust_id, int request[]) {
    int r = g_banker.num_resources;

    pthread_mutex_lock(&g_banker.lock);

    /* Step 1: request must not exceed declared need */
    for (int j = 0; j < r; j++) {
        if (request[j] > g_banker.need[cust_id][j]) {
            log_event("BANKER DENIED | cust=%d: request > need on res %d", cust_id, j);
            pthread_mutex_unlock(&g_banker.lock);
            return -1;
        }
    }

    /* Step 2: request must not exceed available */
    for (int j = 0; j < r; j++) {
        if (request[j] > g_banker.available[j]) {
            log_event("BANKER WAIT   | cust=%d: request > available on res %d "
                      "(req=%d avail=%d)",
                      cust_id, j, request[j], g_banker.available[j]);
            pthread_mutex_unlock(&g_banker.lock);
            return -1;
        }
    }

    /* Step 3: Tentative allocation */
    for (int j = 0; j < r; j++) {
        g_banker.available[j]         -= request[j];
        g_banker.allocation[cust_id][j]+= request[j];
        g_banker.need[cust_id][j]     -= request[j];
    }

    /* Step 4: Safety check */
    if (banker_is_safe()) {
        log_event("BANKER GRANTED | cust=%d resources granted", cust_id);
        pthread_mutex_unlock(&g_banker.lock);
        return 0;   /* ✓ safe — keep allocation */
    }

    /* Rollback */
    for (int j = 0; j < r; j++) {
        g_banker.available[j]         += request[j];
        g_banker.allocation[cust_id][j]-= request[j];
        g_banker.need[cust_id][j]     += request[j];
    }

    log_event("BANKER DENIED | cust=%d: would create UNSAFE state — rolled back",
              cust_id);
    pthread_mutex_unlock(&g_banker.lock);
    return -1;
}

/* ── banker_release ──────────────────────────────────────── */
void banker_release(int cust_id, int release[]) {
    int r = g_banker.num_resources;
    pthread_mutex_lock(&g_banker.lock);

    for (int j = 0; j < r; j++) {
        if (release[j] > g_banker.allocation[cust_id][j]) {
            log_event("BANKER ERROR  | cust=%d releasing more than allocated", cust_id);
            continue;
        }
        g_banker.available[j]          += release[j];
        g_banker.allocation[cust_id][j]-= release[j];
        g_banker.need[cust_id][j]      += release[j];
    }

    log_event("BANKER RELEASE | cust=%d resources released", cust_id);
    pthread_mutex_unlock(&g_banker.lock);
}
