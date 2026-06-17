/* ============================================================
 * accounts.c — Thread-safe bank account operations
 *
 * Each account owns a pthread_mutex_t.  All balance mutations
 * acquire that mutex before reading or writing, preventing race
 * conditions when multiple customer threads operate concurrently.
 *
 * Deposits ALSO acquire the global semaphore g_deposit_sem,
 * which caps simultaneous deposit threads at MAX_DEPOSIT_THREADS.
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include "../include/banking.h"

/* Global account array (extern declared in banking.h) */
Account g_accounts[MAX_ACCOUNTS];

/* ── account_init ──────────────────────────────────────────
 * Initialise account `id` with an opening balance.
 * Must be called once before any threads are spawned.
 */
void account_init(int id, double balance) {
    if (id < 0 || id >= MAX_ACCOUNTS) return;
    g_accounts[id].id      = id;
    g_accounts[id].balance = balance;
    pthread_mutex_init(&g_accounts[id].lock, NULL);
    log_event("ACCOUNT INIT | id=%d balance=%.2f", id, balance);
}

/* ── account_deposit ───────────────────────────────────────
 * Semaphore + mutex-protected deposit.
 *   1. Acquire semaphore  → limits concurrency to MAX_DEPOSIT_THREADS
 *   2. Acquire mutex      → exclusive balance update
 *   3. Update + log
 *   4. Release both
 * Returns 0 on success, -1 on invalid args.
 */
int account_deposit(int id, double amt) {
    if (id < 0 || id >= MAX_ACCOUNTS || amt <= 0) {
        log_event("DEPOSIT FAILED | id=%d invalid args", id);
        return -1;
    }

    /* Step 1: throttle concurrent deposits */
    sem_wait(&g_deposit_sem);

    /* Step 2: exclusive balance mutation */
    pthread_mutex_lock(&g_accounts[id].lock);

    double before = g_accounts[id].balance;
    g_accounts[id].balance += amt;
    double after  = g_accounts[id].balance;

    log_event("DEPOSIT OK    | acct=%d  +%.2f  (%.2f → %.2f)",
              id, amt, before, after);

    pthread_mutex_unlock(&g_accounts[id].lock);

    /* Step 4: release slot for next deposit thread */
    sem_post(&g_deposit_sem);
    return 0;
}

/* ── account_withdraw ──────────────────────────────────────
 * Mutex-protected withdrawal with insufficient-funds guard.
 * Returns 0 on success, -1 on failure.
 */
int account_withdraw(int id, double amt) {
    if (id < 0 || id >= MAX_ACCOUNTS || amt <= 0) {
        log_event("WITHDRAW FAILED | id=%d invalid args", id);
        return -1;
    }

    pthread_mutex_lock(&g_accounts[id].lock);

    int result = 0;
    double before = g_accounts[id].balance;

    if (before < amt) {
        log_event("WITHDRAW DENIED | acct=%d  need=%.2f  have=%.2f",
                  id, amt, before);
        result = -1;
    } else {
        g_accounts[id].balance -= amt;
        log_event("WITHDRAW OK   | acct=%d  -%.2f  (%.2f → %.2f)",
                  id, amt, before, g_accounts[id].balance);
    }

    pthread_mutex_unlock(&g_accounts[id].lock);
    return result;
}

/* ── account_balance ───────────────────────────────────────
 * Read-only balance query (still needs lock for consistency).
 */
double account_balance(int id) {
    if (id < 0 || id >= MAX_ACCOUNTS) return -1.0;

    pthread_mutex_lock(&g_accounts[id].lock);
    double bal = g_accounts[id].balance;
    pthread_mutex_unlock(&g_accounts[id].lock);

    log_event("BALANCE QUERY | acct=%d  balance=%.2f", id, bal);
    return bal;
}

/* ── account_transfer ──────────────────────────────────────
 * Atomic two-account transfer.
 * Locks are acquired in ascending id order to prevent deadlock
 * (classic two-lock ordering solution).
 */
int account_transfer(int from, int to, double amt) {
    if (from == to || amt <= 0 ||
        from < 0 || from >= MAX_ACCOUNTS ||
        to   < 0 || to   >= MAX_ACCOUNTS) {
        log_event("TRANSFER FAILED | from=%d to=%d invalid args", from, to);
        return -1;
    }

    /* Always lock lower id first → prevents deadlock */
    int first  = (from < to) ? from : to;
    int second = (from < to) ? to   : from;

    pthread_mutex_lock(&g_accounts[first].lock);
    pthread_mutex_lock(&g_accounts[second].lock);

    int result = 0;
    if (g_accounts[from].balance < amt) {
        log_event("TRANSFER DENIED | from=%d to=%d  need=%.2f  have=%.2f",
                  from, to, amt, g_accounts[from].balance);
        result = -1;
    } else {
        g_accounts[from].balance -= amt;
        g_accounts[to].balance   += amt;
        log_event("TRANSFER OK   | from=%d to=%d  amt=%.2f  "
                  "bal_from=%.2f bal_to=%.2f",
                  from, to, amt,
                  g_accounts[from].balance,
                  g_accounts[to].balance);
    }

    pthread_mutex_unlock(&g_accounts[second].lock);
    pthread_mutex_unlock(&g_accounts[first].lock);
    return result;
}
