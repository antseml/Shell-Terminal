#include "shell.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct Job {
    struct Job *next;
    pid_t group, *pids;
    size_t count, live, stopped;
    unsigned char *paused;
    int id, status;
    char *name;
} Job;

static Job *jobs;
static int terminal = -1, next_id;
static volatile sig_atomic_t interrupted;

static void notify(int sig)
{
    if (sig == SIGINT)
        interrupted = 1;
}

static void install(int sig, void (*handler)(int))
{
    struct sigaction action = {0};
    action.sa_handler = handler;
    sigemptyset(&action.sa_mask);
    if (sigaction(sig, &action, NULL) < 0) {
        perror("sigaction");
        exit(1);
    }
}

static void give_terminal(pid_t group)
{
    if (terminal >= 0 && tcsetpgrp(terminal, group) < 0)
        perror("tcsetpgrp");
}

void init_jobs(void)
{
    if (!isatty(STDIN_FILENO) || tcgetpgrp(STDIN_FILENO) < 0)
        return;
    while (tcgetpgrp(STDIN_FILENO) != getpgrp())
        kill(0, SIGTTIN);
    terminal = fcntl(STDIN_FILENO, F_DUPFD_CLOEXEC, 3);
    if (terminal < 0) {
        perror("terminal");
        exit(1);
    }
    install(SIGTTOU, SIG_IGN);
    install(SIGTTIN, SIG_IGN);
    install(SIGTSTP, SIG_IGN);
    install(SIGQUIT, SIG_IGN);
    install(SIGINT, notify);
    install(SIGCHLD, notify);
    if (getpgrp() != getpid() && setpgid(0, 0) < 0) {
        perror("setpgid");
        exit(1);
    }
    give_terminal(getpgrp());
    setvbuf(stdin, NULL, _IONBF, 0);
}

void child_setup(pid_t group)
{
    if (setpgid(0, group) < 0) {
        perror("setpgid");
        _exit(1);
    }
    if (terminal >= 0)
        close(terminal);
    terminal = -1;
    jobs = NULL;
    install(SIGTTOU, SIG_DFL);
    install(SIGTTIN, SIG_DFL);
    install(SIGTSTP, SIG_DFL);
    install(SIGQUIT, SIG_DFL);
    install(SIGINT, SIG_DFL);
    install(SIGCHLD, SIG_DFL);
}

static void discard(Job *job)
{
    Job **link = &jobs;
    while (*link != job)
        link = &(*link)->next;
    *link = job->next;
    free(job->name);
    free(job->paused);
    free(job->pids);
    free(job);
}

void clear_jobs(void)
{
    while (jobs)
        discard(jobs);
    if (terminal >= 0)
        close(terminal);
}

// A job is stopped only when all surviving pipeline stages have stopped.
static void update(Job *job, pid_t pid, int status)
{
    for (size_t i = 0; i < job->count; ++i) {
        if (job->pids[i] != pid)
            continue;
        job->stopped -= job->paused[i];
        job->paused[i] = WIFSTOPPED(status);
        job->stopped += job->paused[i];
        if (WIFEXITED(status) || WIFSIGNALED(status)) {
            job->pids[i] = 0;
            --job->live;
            if (i + 1 == job->count)
                job->status = WIFEXITED(status) ? WEXITSTATUS(status)
                                                : 128 + WTERMSIG(status);
        }
        return;
    }
}

static void collect(void)
{
    for (Job *j = jobs, *next; j; j = next) {
        next = j->next;
        int status;
        pid_t pid;
        while ((pid = waitpid(-j->group, &status, WNOHANG | WUNTRACED | WCONTINUED)) > 0)
            update(j, pid, status);
        if (!j->live)
            discard(j);
    }
}

int prompt(void)
{
    if (terminal < 0) {
        collect();
        return 0;
    }
    // Block signals until pselect atomically starts waiting for input.
    sigset_t block, old;
    sigemptyset(&block);
    sigaddset(&block, SIGCHLD);
    sigaddset(&block, SIGINT);
    sigprocmask(SIG_BLOCK, &block, &old);
    fputs("shell$ ", stderr);
    for (;;) {
        collect();
        if (interrupted) {
            interrupted = 0;
            fputc('\n', stderr);
            sigprocmask(SIG_SETMASK, &old, NULL);
            return 130;
        }
        fd_set input;
        FD_ZERO(&input);
        FD_SET(STDIN_FILENO, &input);
        if (pselect(1, &input, NULL, NULL, NULL, &old) >= 0 || errno != EINTR)
            break;
    }
    sigprocmask(SIG_SETMASK, &old, NULL);
    return 0;
}

static void announce(Job *j)
{
    if (!j->id)
        j->id = ++next_id;
    if (terminal >= 0)
        fprintf(stderr, "[%d] %ld %s\n", j->id, (long)j->group, j->name);
}

static int foreground(Job *j)
{
    int status = 0;
    while (j->live > j->stopped) {
        pid_t pid = waitpid(-j->group, &status, WUNTRACED | WCONTINUED);
        if (pid < 0) {
            if (errno == EINTR)
                continue;
            perror("waitpid");
            give_terminal(getpgrp());
            discard(j);
            return 1;
        }
        update(j, pid, status);
    }
    give_terminal(getpgrp());
    if (j->live) {
        announce(j);
        return 128 + (WIFSTOPPED(status) ? WSTOPSIG(status) : SIGTSTP);
    }
    int result = j->status;
    discard(j);
    return result;
}

int track(pid_t *pids, size_t count, const char *name, int background, int gate)
{
    Job *j = resize(NULL, sizeof *j);
    *j = (Job){.next = jobs, .group = pids[0], .pids = pids,
               .count = count, .live = count, .paused = resize(NULL, count),
               .name = resize(NULL, strlen(name) + 1)};
    memset(j->paused, 0, count);
    strcpy(j->name, name);
    jobs = j;
    if (!background)
        give_terminal(j->group);
    close(gate);
    if (background) {
        announce(j);
        return 0;
    }
    return foreground(j);
}

int job_command(char **argv)
{
    collect();
    if (!strcmp(argv[0], "jobs")) {
        for (Job *j = jobs; j; j = j->next)
            printf("[%d] %s %ld %s\n", j->id,
                   j->live == j->stopped ? "Stopped" : "Running",
                   (long)j->group, j->name);
        return 0;
    }
    int bg = !strcmp(argv[0], "bg");
    Job *j = jobs;
    if (argv[1]) {
        char *s = argv[1] + (argv[1][0] == '%'), *end;
        long id = strtol(s, &end, 10);
        if (argv[2] || s == end || *end || id <= 0) {
            fprintf(stderr, "%s: expected a job number\n", argv[0]);
            return 2;
        }
        while (j && j->id != id)
            j = j->next;
    }
    if (!j) {
        fprintf(stderr, "%s: no such job\n", argv[0]);
        return 1;
    }
    if (!bg)
        give_terminal(j->group);
    if (kill(-j->group, SIGCONT) < 0) {
        perror(argv[0]);
        give_terminal(getpgrp());
        return 1;
    }
    memset(j->paused, 0, j->count);
    j->stopped = 0;
    return bg ? 0 : foreground(j);
}
