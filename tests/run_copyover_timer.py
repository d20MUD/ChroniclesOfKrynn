#!/usr/bin/env python3
"""Check the copyover watchdog timer across real successful and failed exec calls."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
wizard = (root / "src/act.wizard.c").read_text()
copyover_exec = wizard[wizard.index("static int exec_copyover("):wizard.index("void perform_do_copyover()")]
source = r"""
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#define CIRCLE_UNIX
#define log(...) fprintf(stderr, __VA_ARGS__)
""" + copyover_exec + r"""
static void arm_timer(void)
{
    const struct itimerval timer = {{9, 0}, {5, 0}};
    assert(setitimer(ITIMER_VIRTUAL, &timer, NULL) == 0);
}

static int timer_is_armed(void)
{
    struct itimerval timer;
    assert(getitimer(ITIMER_VIRTUAL, &timer) == 0);
    return timer.it_value.tv_sec != 0 || timer.it_value.tv_usec != 0;
}

static void expect_exec_timer(int use_copyover, int expected_armed)
{
    pid_t pid = fork();
    int status;
    assert(pid >= 0);
    if (pid == 0) {
        arm_timer();
        if (use_copyover)
            exec_copyover("/proc/self/exe", "timer-probe", "0");
        else
            execl("/proc/self/exe", "circle", "timer-probe", "1", (char *)NULL);
        _exit(2);
    }
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == expected_armed);
}

int main(int argc, char **argv)
{
    struct itimerval restored;

    if (argc == 3 && strcmp(argv[1], "timer-probe") == 0)
        return timer_is_armed();

    expect_exec_timer(0, 1); /* A normal exec inherits an armed timer. */
    expect_exec_timer(1, 0); /* Copyover must enter the replacement with it disabled. */

    arm_timer();
    assert(exec_copyover("/proc/self/no-such-executable", "-C3", "4300") == ENOENT);
    assert(getitimer(ITIMER_VIRTUAL, &restored) == 0);
    assert(restored.it_value.tv_sec >= 1 && restored.it_interval.tv_sec == 9);
    puts("PASS: copyover clears the virtual timer before exec and restores it on failure");
    return 0;
}
"""

with tempfile.TemporaryDirectory(prefix="copyover-timer-test-") as tmp:
    src = Path(tmp) / "timer.c"
    binary = Path(tmp) / "timer"
    src.write_text(source)
    subprocess.run(["cc", "-std=gnu90", "-Wall", "-Wextra", "-Werror", str(src), "-o", str(binary)],
                   check=True)
    subprocess.run([str(binary)], check=True)
