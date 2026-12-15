/* CSE 3033 - Programming Assignment #2 : a simple shell */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>

#define MAX_LINE 128
#define MAX_ARGS 32
#define BUF 1024
#define MAX_LIST 100

char alias_name[MAX_LIST][BUF];     /* alias names */
char alias_cmd[MAX_LIST][BUF];      /* their commands */
pid_t jobs[MAX_LIST];               /* background processes, 0 = empty */

/* Changes curly quotes copied from the PDF into a normal " */
void fix_quotes(char *s)
{
    char *d = s;
    while (*s) {
        if (!strncmp(s, "\u201C", 3) || !strncmp(s, "\u201D", 3)) {
            *d++ = '"';
            s += 3;
        } else
            *d++ = *s++;
    }
    *d = '\0';
}

/* Splits the line into words. "quoted text" counts as one word. */
int split(char *p, char *args[])
{
    int n = 0;
    while (1) {
        p += strspn(p, " \t");              /* skip blanks */
        if (*p == '\0') break;
        if (n == MAX_ARGS) {
            fprintf(stderr, "myshell: too many arguments\n");
            return -1;
        }
        if (*p == '"') {
            args[n++] = ++p;
            p += strcspn(p, "\"");
            if (*p == '\0') {
                fprintf(stderr, "myshell: missing closing quote\n");
                return -1;
            }
        } else {
            args[n++] = p;
            p += strcspn(p, " \t");
        }
        if (*p) *p++ = '\0';                /* end the word */
    }
    args[n] = NULL;
    return n;
}

/* Returns the position of an alias, or -1 */
int find_alias(const char *name)
{
    for (int i = 0; i < MAX_LIST; i++)
        if (alias_name[i][0] && strcmp(alias_name[i], name) == 0) return i;
    return -1;
}

void do_alias(char *args[], int n)
{
    if (n == 2 && strcmp(args[1], "-l") == 0) {         /* list */
        for (int i = 0; i < MAX_LIST; i++)
            if (alias_name[i][0]) printf("\t%s \"%s\"\n", alias_name[i], alias_cmd[i]);
        return;
    }
    if (n != 3) {
        fprintf(stderr, "usage: alias \"command\" name  |  alias -l\n");
        return;
    }
    int i = find_alias(args[2]);
    if (i < 0)                                          /* find an empty slot */
        for (i = 0; i < MAX_LIST && alias_name[i][0]; i++) ;
    if (i == MAX_LIST) {
        fprintf(stderr, "alias: list is full\n");
        return;
    }
    strcpy(alias_cmd[i], args[1]);
    strcpy(alias_name[i], args[2]);
}

/* Handles < > >> 2> (runs in the child) */
void redirect(char *args[])
{
    int k = 0;
    for (int i = 0; args[i]; i++) {
        int fd, target;
        int flags = O_WRONLY | O_CREAT | O_TRUNC;

        if (strcmp(args[i], ">") == 0)       target = 1;
        else if (strcmp(args[i], "2>") == 0) target = 2;
        else if (strcmp(args[i], ">>") == 0) { target = 1; flags = O_WRONLY | O_CREAT | O_APPEND; }
        else if (strcmp(args[i], "<") == 0)  { target = 0; flags = O_RDONLY; }
        else { args[k++] = args[i]; continue; }         /* normal word */

        if (args[i + 1] == NULL) {
            fprintf(stderr, "myshell: file name missing\n");
            exit(1);
        }
        fd = open(args[++i], flags, 0644);
        if (fd < 0) { perror(args[i]); exit(1); }
        dup2(fd, target);                   /* put the file in place of 0, 1 or 2 */
        close(fd);
    }
    args[k] = NULL;
}

/* Tries every directory in PATH with execv() */
void run_program(char *args[])
{
    int error = ENOENT;                     /* why it failed */
    if (strchr(args[0], '/')) {
        execv(args[0], args);
        error = errno;
    } else if (getenv("PATH")) {
        char path[4096], full[4096];
        snprintf(path, sizeof path, "%s", getenv("PATH"));
        for (char *dir = strtok(path, ":"); dir; dir = strtok(NULL, ":")) {
            snprintf(full, sizeof full, "%s/%s", dir, args[0]);
            execv(full, args);              /* returns only if it fails */
            if (errno != ENOENT && errno != ENOTDIR) error = errno;
        }
    }
    if (error == ENOENT && !strchr(args[0], '/'))
        fprintf(stderr, "myshell: %s: command not found\n", args[0]);
    else
        fprintf(stderr, "myshell: %s: %s\n", args[0], strerror(error));
    exit(127);
}

/* Waits for the foreground process */
void wait_fg(pid_t pid)
{
    int status;
    tcsetpgrp(0, pid);                      /* give the keyboard to it */
    while (waitpid(pid, &status, WUNTRACED) > 0 && WIFSTOPPED(status))
        kill(-pid, SIGKILL);                /* ^Z: kill the whole group */
    tcsetpgrp(0, getpgrp());                /* take the keyboard back */
}

/* Removes finished background processes; returns how many still run */
int check_jobs(void)
{
    int running = 0;
    for (int i = 0; i < MAX_LIST; i++) {
        if (jobs[i] && waitpid(jobs[i], NULL, WNOHANG) != 0) jobs[i] = 0;
        if (jobs[i]) running++;
    }
    return running;
}

void do_fg(char *args[], int n)
{
    pid_t pid = (n == 2 && args[1][0] == '%') ? atoi(args[1] + 1) : 0;
    check_jobs();
    for (int i = 0; i < MAX_LIST; i++)
        if (pid > 0 && jobs[i] == pid) {
            jobs[i] = 0;
            tcsetpgrp(0, pid);
            kill(-pid, SIGCONT);            /* wake it up if it was stopped */
            wait_fg(pid);
            return;
        }
    fprintf(stderr, "fg: no such background process\n");
}

int main(void)
{
    char line[BUF], full_line[BUF * 2], first[BUF];
    char *args[MAX_ARGS + 1];

    /* the shell must not die or stop with ^C and ^Z */
    signal(SIGINT, SIG_IGN);
    signal(SIGTSTP, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);
    setpgid(0, 0);
    tcsetpgrp(0, getpgrp());
    setvbuf(stdin, NULL, _IONBF, 0);

    while (1) {
        check_jobs();
        printf("myshell: ");
        fflush(stdout);
        if (fgets(line, sizeof line, stdin) == NULL) exit(0);     /* ^D */
        line[strcspn(line, "\n")] = '\0';
        fix_quotes(line);
        if (strlen(line) > MAX_LINE) {
            fprintf(stderr, "myshell: line too long\n");
            continue;
        }

        /* if the first word is an alias, put its command there */
        char *start = line + strspn(line, " \t");
        int len = strcspn(start, " \t&");
        snprintf(first, sizeof first, "%.*s", len, start);
        int a = find_alias(first);
        if (a >= 0) snprintf(full_line, sizeof full_line, "%s%s", alias_cmd[a], start + len);
        else        snprintf(full_line, sizeof full_line, "%s", start);

        /* & at the end means background */
        int background = 0;
        int end = strlen(full_line);
        while (end > 0 && strchr(" \t", full_line[end - 1])) end--;
        if (end > 0 && full_line[end - 1] == '&') { background = 1; end--; }
        full_line[end] = '\0';

        int n = split(full_line, args);
        if (n <= 0) continue;

        /* built-in commands */
        if (strcmp(args[0], "alias") == 0) {
            do_alias(args, n);
        } else if (strcmp(args[0], "unalias") == 0) {
            int i = (n == 2) ? find_alias(args[1]) : -1;
            if (i >= 0) alias_name[i][0] = '\0';
            else fprintf(stderr, "unalias: not found\n");
        } else if (strcmp(args[0], "fg") == 0) {
            do_fg(args, n);
        } else if (strcmp(args[0], "exit") == 0) {
            if (check_jobs() == 0) exit(0);
            fprintf(stderr, "There are background processes still running!\n");
        } else {
            /* other commands: fork + execv */
            int slot = 0;
            while (slot < MAX_LIST && jobs[slot]) slot++;
            if (background && slot == MAX_LIST) {
                fprintf(stderr, "myshell: too many background processes\n");
                continue;
            }
            pid_t pid = fork();
            if (pid < 0) {
                perror("fork");
            } else if (pid == 0) {                      /* child */
                setpgid(0, 0);
                if (!background) tcsetpgrp(0, getpid());
                signal(SIGINT, SIG_DFL);
                signal(SIGTSTP, SIG_DFL);
                signal(SIGTTOU, SIG_DFL);
                redirect(args);
                if (args[0]) run_program(args);
                exit(0);
            } else {                                    /* parent */
                setpgid(pid, pid);
                if (background) {
                    jobs[slot] = pid;
                    printf("pid %d\n", (int)pid);
                } else
                    wait_fg(pid);
            }
        }
    }
}