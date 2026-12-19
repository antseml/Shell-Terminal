#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <string.h>
#include <sys/wait.h>

static int master;
static void expect(const char *s)
{
    char buf[1024] = {0};
    int used = 0;
    while (!strstr(buf, s)) {
        int n = read(master, buf + used, sizeof buf - used - 1);
        if (n <= 0) exit(1);
        write(1, buf + used, n);
        used += n;
    }
}
static void send_keys(const char *s)
{
    if (write(master, s, strlen(s)) < 0) exit(1);
}
int main(void)
{
    alarm(15);
    master = posix_openpt(O_RDWR | O_NOCTTY);
    if (master < 0 || grantpt(master) || unlockpt(master)) {
        perror("pty");
        return 1;
    }
    pid_t pid = fork();
    if (pid < 0) return 1;
    if (!pid) {
        setsid();
        int slave = open(ptsname(master), O_RDWR);
        if (slave < 0) _exit(1);
        for (int i = 0; i < 3; i++) dup2(slave, i);
        close(slave);
        close(master);
        execl("./shell", "shell", (char *)NULL);
        _exit(1);
    }
    expect("shell$ ");
    send_keys("sleep 30 | cat\n");
    usleep(300000);
    send_keys("\032");
    expect("shell$ ");
    send_keys("jobs\n");
    expect("Stopped");
    send_keys("bg %1\n");
    usleep(200000);
    send_keys("fg 1\n");
    usleep(300000);
    send_keys("\003");
    usleep(200000);
    send_keys("echo $?\n");
    expect("130");
    send_keys("exit 0\n");
    int status;
    if (waitpid(pid, &status, 0) < 0 || status) return 1;
    puts("pty: OK");
    return 0;
}
