/*
 * Main source code file for lsh shell program
 *
 * You are free to add functions to this file.
 * If you want to add functions in a separate file(s)
 * you will need to modify the CMakeLists.txt to compile
 * your additional file(s).
 *
 * Add appropriate comments in your code to make it
 * easier for us while grading your assignment.
 *
 * Using assert statements in your code is a great way to catch errors early and make debugging easier.
 * Think of them as mini self-checks that ensure your program behaves as expected.
 * By setting up these guardrails, you're creating a more robust and maintainable solution.
 * So go ahead, sprinkle some asserts in your code; they're your friends in disguise!
 *
 * All the best!
 */

#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <sys/wait.h>
#include <readline/readline.h>
#include <readline/history.h>

// The <unistd.h> header is your gateway to the OS's process management facilities.
#include <unistd.h>

#include "parse.h"

static void print_cmd(Command *cmd);
static void print_pgm(Pgm *p);
void stripwhite(char *);

// // ---- stripwhite ----
// static void stripwhite(char *s) {
//     if (!s) return;
//     char *p = s;
//     while (*p && (*p == ' ' || *p == '\t' || *p == '\n')) p++;
//     if (p != s) memmove(s, p, strlen(p) + 1);
//     size_t len = strlen(s);
//     while (len && (s[len-1] == ' ' || s[len-1] == '\t' || s[len-1] == '\n')) {
//         s[--len] = '\0';
//     }
// }

// // ================ Ctrl-C & zombies ================
// static void sigchld_handler(int signo) {
//     (void)signo;
//     int saved = errno;
//     // recycle all the child process wihout block
//     while (waitpid(-1, NULL, WNOHANG) > 0) { /* loop */ }
//     errno = saved;
// }

// static void install_shell_signal_handlers(void) {
//     // ignore Ctrl-C for parent process in shell 
//     struct sigaction sa_int = {0};
//     sa_int.sa_handler = SIG_IGN;
//     sigemptyset(&sa_int.sa_mask);
//     sa_int.sa_flags = 0;
//     sigaction(SIGINT, &sa_int, NULL);

//     // SIGCHLD: avoid zombies
//     struct sigaction sa_chld = {0};
//     sa_chld.sa_handler = sigchld_handler;
//     sigemptyset(&sa_chld.sa_mask);
//     sa_chld.sa_flags = SA_RESTART | SA_NOCLDSTOP;
//     sigaction(SIGCHLD, &sa_chld, NULL);
// }

// ================ Build-in ================
static int is_builtin(char **argv) {
    if (!argv || !argv[0]) return 0;
    return (!strcmp(argv[0], "cd") || !strcmp(argv[0], "exit"));
}

static int run_builtin(char **argv) {
    if (!argv || !argv[0]) return 0;
    // build-in: cd
    if (!strcmp(argv[0], "cd")) {
        const char *dir = argv[1] ? argv[1] : getenv("HOME");
        if (!dir) dir = ".";
        if (chdir(dir) < 0) {
            perror("cd");
            return -1;
        }
        return 0;
    }
    // build-in: eixt
    if (!strcmp(argv[0], "exit")) {
        exit(0);
    }

    return 0;
}

// Pgmlist -> Pipe
static int collect_pipeline(Pgm *head, Pgm **out, int maxn) {
    // head is the last command
    Pgm *cur = head;
    int n = 0;
    while (cur && n < maxn) { out[n++] = cur; cur = cur->next; }
    // reverse, left->right
    for (int i = 0, j = n - 1; i < j; ++i, --j) {
        Pgm *tmp = out[i]; out[i] = out[j]; out[j] = tmp;
    }
    return n;
}

// ================ Redirection ================
static int apply_redirections(const Command *cmd, int is_first, int is_last) {
    // input redirection for the first command
    if (is_first && cmd->rstdin) {
        int fd = open(cmd->rstdin, O_RDONLY);
        if (fd < 0) { perror("open <"); return -1; }
        if (dup2(fd, STDIN_FILENO) < 0) { perror("dup2 <"); close(fd); return -1; }
        close(fd);
    }
    // output redirection for the last command
    if (is_last && cmd->rstdout) {
        int fd = open(cmd->rstdout, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd < 0) { perror("open >"); return -1; }
        if (dup2(fd, STDOUT_FILENO) < 0) { perror("dup2 >"); close(fd); return -1; }
        close(fd);
    }
    return 0;
}

// singla command: build-in, redirection, basic commands, background execution.
static void run_single(const Command *cmd) {
    char **argv = cmd->pgm->pgmlist;
    if (!argv || !argv[0]) return;

    // Build-in commands executed in parent process: cd/exit 
    if (is_builtin(argv)) {
        run_builtin(argv);
        return;
    }

    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return; }

    if (pid == 0) {
        // set Ctrl-C back to its default behavior, terminate the child process
        signal(SIGINT, SIG_DFL);

        // redirection
        if (apply_redirections(cmd, 1, 1) < 0) _exit(1);

        // Basic Commands: Execute simple commands like `ls`, `date`, and `who`.
        execvp(argv[0], argv);
        perror("execvp");
        _exit(127);
    } else {
        // background Execution
        if (!cmd->background) {
            int status;
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) { /* retry */ }
        } else {
            printf("[bg pid %d]\n", pid);
        }
    }
}

// Pipe command: 
static void run_pipeline(const Command *cmd) {
    const int MAXCMDS = 19;               // keep consistent with parse
    Pgm *plist[MAXCMDS];
    int n = collect_pipeline(cmd->pgm, plist, MAXCMDS);
    if (n <= 0) return;
    if (n == 1) { run_single(cmd); return; }

    int pipes[MAXCMDS - 1][2];
    for (int i = 0; i < n - 1; ++i) {
        if (pipe(pipes[i]) < 0) { perror("pipe"); return; }
    }

    pid_t pids[MAXCMDS] = {0};

    for (int i = 0; i < n; ++i) {
        char **argv = plist[i]->pgmlist;
        if (!argv || !argv[0]) {
            fprintf(stderr, "empty argv in pipeline\n");
            return;
        }

        // ignore the build-in 'cd' commands in pipe
        if (is_builtin(argv)) {
            if (!strcmp(argv[0], "cd")) {
                fprintf(stderr, "warning: 'cd' ignored in pipeline segment\n");
            }
        }

        pid_t pid = fork();
        if (pid < 0) { perror("fork"); continue; }
        if (pid == 0) {
            signal(SIGINT, SIG_DFL);

            // pipe flow
            if (i > 0) { 
                // not the first command: stdin is from the prior
                if (dup2(pipes[i-1][0], STDIN_FILENO) < 0) { perror("dup2 stdin"); _exit(1); }
            }
            if (i < n - 1) { 
                // not the last command: stdout is for the next
                if (dup2(pipes[i][1], STDOUT_FILENO) < 0) { perror("dup2 stdout"); _exit(1); }
            }

            // close pipe fd to avoid blocking and leaks
            for (int k = 0; k < n - 1; ++k) {
                close(pipes[k][0]);
                close(pipes[k][1]);
            }

            // redirection for the first and last command
            if (apply_redirections(cmd, i == 0, i == n - 1) < 0) _exit(1);

            // basic commands
            execvp(argv[0], argv);
            perror("execvp");
            _exit(127);
        } else {
            pids[i] = pid;
        }
    }

    // parent process, close pipe fd to avoid blocking and leaks
    for (int i = 0; i < n - 1; ++i) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }

    if (!cmd->background) {
        // background Execution
        for (int i = 0; i < n; ++i) {
            if (pids[i] > 0) {
                int status;
                while (waitpid(pids[i], &status, 0) < 0 && errno == EINTR) { /* retry */ }
            }
        }
    } else {
        printf("[bg pipeline pids");
        for (int i = 0; i < n; ++i) if (pids[i] > 0) printf(" %d", pids[i]);
        printf(" ]\n");
    }
}

// Judge run_single / run_pipeline for the original command
static void execute_command(Command *cmd) {
    if (!cmd || !cmd->pgm) return;

    // // build-in commands, cd/exit
    // if (!cmd->pgm->next && is_builtin(cmd->pgm->pgmlist)) {
    //     run_builtin(cmd->pgm->pgmlist);
    //     return;
    // }

    if (cmd->pgm->next) {
        run_pipeline(cmd);
    } else {
        run_single(cmd);
    }
}

// ================ main function ================
int main(void) {
    // install_shell_signal_handlers();
    // Ctrl-C Handling: parent process won't be killed, the foreground child process will be killed.
    signal(SIGINT, SIG_IGN);

    // Recycle the background child process when exits to avoid zombies
    signal(SIGCHLD, SIG_IGN);

    for (;;) {
        char *line = readline("> ");
        // Ctrl-D (EOF) break the loop
        if (!line) {
            // Ctrl-D (EOF)
            printf("exit\n");
            break;
        }

        // Remove leading and trailing whitespace from the line
        stripwhite(line);

        if (*line) {
            // The user can then press the up-arrow key in the terminal to retrieve previously entered commands.
            add_history(line);

            Command cmd;
            if (parse(line, &cmd) == 1) {
                // Just prints cmd
                print_cmd(&cmd);
                // define a function to do execution
                execute_command(&cmd);
            } else {
                printf("Parse ERROR\n");
            }
        }

        // Clear memory
        free(line);
    }

    return 0;
}

/*
 * Print a Command structure as returned by parse on stdout.
 *
 * Helper function, no need to change. Might be useful to study as inspiration.
 */
static void print_cmd(Command *cmd_list)
{
  printf("------------------------------\n");
  printf("Parse OK\n");
  printf("stdin:      %s\n", cmd_list->rstdin ? cmd_list->rstdin : "<none>");
  printf("stdout:     %s\n", cmd_list->rstdout ? cmd_list->rstdout : "<none>");
  printf("background: %s\n", cmd_list->background ? "true" : "false");
  printf("Pgms:\n");
  print_pgm(cmd_list->pgm);
  printf("------------------------------\n");
}

/* Print a (linked) list of Pgm:s.
 *
 * Helper function, no need to change. Might be useful to study as inpsiration.
 */
static void print_pgm(Pgm *p)
{
  if (p == NULL)
  {
    return;
  }
  else
  {
    char **pl = p->pgmlist;

    /* The list is in reversed order so print
     * it reversed to get right
     */
    print_pgm(p->next);
    printf("            * [ ");
    while (*pl)
    {
      printf("%s ", *pl++);
    }
    printf("]\n");
  }
}


/* Strip whitespace from the start and end of a string.
 *
 * Helper function, no need to change.
 */
void stripwhite(char *string)
{
  size_t i = 0;

  while (isspace(string[i]))
  {
    i++;
  }

  if (i)
  {
    memmove(string, string + i, strlen(string + i) + 1);
  }

  i = strlen(string) - 1;
  while (i > 0 && isspace(string[i]))
  {
    i--;
  }

  string[++i] = '\0';
}
