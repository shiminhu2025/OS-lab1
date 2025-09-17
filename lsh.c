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
#include <readline/readline.h>
#include <readline/history.h>

// The <unistd.h> header is your gateway to the OS's process management facilities.
#include <unistd.h>

#include "parse.h"

static void print_cmd(Command *cmd);
static void print_pgm(Pgm *p);
void stripwhite(char *);

void execute_command(Command *cmd);

int main(void)
{
    // Ctrl-C Handling: parent process won't be killed, the foreground child process will be killed.
    signal(SIGINT, SIG_IGN);

    for (;;)
    {
        char *line = readline("> ");
        // Ctrl-D (EOF) break the loop
        if (!line) {
            printf("exit\n");
            break;
        }
        
        // Remove leading and trailing whitespace from the line
        stripwhite(line);

        // If stripped line not blank
        if (*line)
        {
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

// execute code for who, ls, date, redirection, background and build in exit
void execute_command(Command *cmd)
{
    // return directly if the cmd or the pgm is NULL, defensive programming
    if (!cmd || !cmd->pgm) return;

    // extract the commands from the input
    Pgm *p = cmd->pgm;   
    char **argv = p->pgmlist;

    // ensure the command is not NULL, then 'exit'
    if (argv[0] && strcmp(argv[0], "exit") == 0) {
        exit(0);
    }

    // Build the child process
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    
    if (pid == 0) {
        // Input Redirection
        if (cmd->rstdin) {
            int fd = open(cmd->rstdin, O_RDONLY);
            if (fd < 0) { perror("open rstdin"); exit(1); }
            dup2(fd, STDIN_FILENO);
            close(fd);
        }

        // Output Redirection
        if (cmd->rstdout) {
            int fd = open(cmd->rstdout, O_WRONLY | O_CREAT | O_TRUNC, 0666);
            if (fd < 0) { perror("open rstdout"); exit(1); }
            dup2(fd, STDOUT_FILENO);
            close(fd);
        }

        // set Ctrl-C back to its default behavior, terminate the child process
        signal(SIGINT, SIG_DFL);

        // Basic Commands: Execute simple commands like `ls`, `date`, and `who`.
        execvp(argv[0], argv);
        perror("execvp"); 
        exit(1);
    }
    else {
          // background Execution
          if (!cmd->background) {
            int status;
            waitpid(pid, &status, 0);
        } else {
            printf("[background pid %d]\n", pid);
        }
    }
}

// pipe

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
