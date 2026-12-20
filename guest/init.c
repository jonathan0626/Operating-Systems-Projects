// Minimal PID 1 for the disposable RV64 test image. No shell or root disk.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

static _Noreturn void finish(int success)
{
    puts(success ? "OSLAB PASS" : "OSLAB FAIL");
    reboot(RB_POWER_OFF);
    reboot(RB_AUTOBOOT);
    for (;;)
        pause();
}

static void check(int result, const char *what)
{
    if (result < 0) {
        perror(what);
        finish(0);
    }
}

static void run(char *const argv[])
{
    int status;
    pid_t pid = fork();
    check(pid, "fork");
    if (pid == 0) {
        execv(argv[0], argv);
        perror(argv[0]);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR)
            check(-1, "waitpid");
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status)) {
        fprintf(stderr, "%s failed (wait status %d)\n", argv[0], status);
        finish(0);
    }
}

static void trace(const char *name, char *policies, char *priorities)
{
    printf("BEGIN %s\n", name);
    run((char *[]){"/sched_demo", "-n", "3", "-t", "0.025",
                  "-s", policies, "-p", priorities, "--trace", "-", NULL});
    printf("END %s\n", name);
}

int main(void)
{
    struct utsname info;
    setbuf(stdout, NULL);
    if (getpid() != 1 || uname(&info) || strcmp(info.machine, "riscv64") ||
        strcmp(info.release, "6.1.0-oslab")) {
        fputs("Requires PID 1 in the RV64 test guest.\n", stderr);
        return EXIT_FAILURE;
    }

    printf("OSLAB %s %s\n", info.release, info.machine);
    check(mount("devtmpfs", "/dev", "devtmpfs", 0, NULL), "devtmpfs");
    check(mount("proc", "/proc", "proc", 0, NULL), "proc");
    check(mount("sysfs", "/sys", "sysfs", 0, NULL), "sysfs");
    check(sethostname("rv64-lab", strlen("rv64-lab")), "sethostname");

    run((char *[]){"/syscall_test", NULL});

    int fd = open("/kfetch_mod.ko", O_RDONLY | O_CLOEXEC);
    check(fd, "open module");
    check(syscall(SYS_finit_module, fd, "", 0), "load kfetch");
    close(fd);
    run((char *[]){"/kfetch_test", NULL});
    run((char *[]){"/kfetch_cli", NULL});
    check(syscall(SYS_delete_module, "kfetch_mod", O_NONBLOCK), "unload kfetch");
    puts("PASS module lifecycle");

    trace("normal", "NORMAL,NORMAL,NORMAL", "-1,-1,-1");
    trace("mixed", "NORMAL,FIFO,FIFO", "-1,10,20");
    finish(1);
}
