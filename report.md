
# structure
lsh is an user application, it receive the command from user, then interact with OS by the system call. Then OS will excete the command based on the system call.


# System Calls

To be able to carry out the lab successfully, you will have to study the manual pages for various system calls like
`fork(), exec(), wait(), stat(), signal(), pipe(), dup()`.

For some of them, e.g. `exec()`, several **variants** exist.
You need to figure out which one suits you better; sometimes, there is more than one that is suitable.

# Specifications

To pass the lab, your shell, `lsh`, needs to:

1. **Ctrl-D Handling**: Respond to Ctrl-D (EOF) to exit.
Ctrl-D (EOF) is NULL. So we can break the main loop when receive the NULL which ends the shell.
The shell detects Ctrl-D by checking if readline() returns NULL, and then prints exit before breaking out of its main loop, thereby terminating the shell.
readline("> ")

    Prints the prompt (> ).

    Waits for the user to type a line of input.

    If the user presses Enter, it returns a dynamically allocated string containing what was typed.

    If the user presses Ctrl-D (end-of-file, EOF), it returns NULL.

2. **Basic Commands**: Execute simple commands like `ls`, `date`, and `who`. It should also recognize the `PATH` environment variable to locate commands.
'ls, date, who, grep, wc, etc.' is a regular user program or external command. when type the command in shell, the shell build a child process,  then uses the system call execvp() which using the PATH environment variable to locate the executable file.
execv() requires you to give the full path (e.g., /bin/ls).
execvp() will search the PATH environment variable for you.
    execvp(argv[0], argv);
    argv[0] = program name (e.g., "ls").
    argv = argument vector (like {"ls","-l",NULL}).
    If execvp() succeeds, the current process is replaced — it never returns.The next instructions are never executed.
    If execvp() failed, print the return value (error message), then exit(1) as fialure. 
Example: The 'ls' implementation process should be:

    Calls fork() to create a new child process.

    In the child process, calls execve("/bin/ls", argv, envp) to replace the child process image with the 'ls' program.

        This is the critical system call: 'execve' loads the ls binary into memory and starts its execution.

    After that, the 'ls' program itself will make further system calls to do its job, for example:

        open() → to open the current directory.

        getdents() (or readdir() in libc, which calls getdents() internally) → to read directory entries.

        stat() → to get metadata like permissions, size, timestamps.

        write() → to print results to standard output.


3. **Background Execution**: Allow running commands in the background, e.g., `sleep 30 &`.
background child process: a new prompt will be presented immidiately to the user after receiving the command.
Parent process doesn't need block and wait the child process, no waitpid(). 

4. **Piping**: Support one or more pipes between commands, e.g., `ls | grep out | wc -w`.

5. **I/O Redirection**: Enable standard input and output redirection to files, e.g., `wc -l < /etc/passwd > accounts`.
open() and dup2() are essential system calls used in Unix/Linux shells to implement I/O redirection.
open(), Purpose: Opens a file and returns a file descriptor (FD) (an integer index into the process's open file table).
dup2(), Purpose: Duplicates a file descriptor. Makes new fd be a copy of old fd.

O_RDONLY: open file which is already exist for read-only access.
O_WRONLY | O_CREAT | O_TRUNC: open file for write-only. Create the file if it does not exist, Requires a mode parameter(0644, everyone can read, only owner can write). If the file already exists, truncate it to length 0.

STDIN_FILENO = 0: the standard input file descriptor (by default connected to the keyboard). Make file descriptor 0 (stdin) point to the file fd, then all reads from stdin will come from the file.
STDOUT_FILENO = 1: the standard output file descriptor (by default connected to the terminal screen). Make file descriptor 1 (stdout) point to the file fd, then all standard output will go into the file instead of the terminal.
STDERR_FILENO = 2: the standard error file descriptor (also connected to the terminal screen by default).

6. **Built-ins**: Provide `cd` and `exit` as built-in functions.
'cd' should be executed by the parent process instead of child process by fork(). The reason is that If you call chdir() in a child process, the parent process will still be in the original directory once the child process ends.
'exit' in a shell is a built-in command, not an external command like ls, and not directly a system call. Internally, it invokes the C library function exit(), which eventually calls the system call _exit() to terminate the shell process.
When your shell runs an external command like ls, it uses the system calls fork() and execve() (plus waitpid() in the parent). it's how the shell delegates execution to the operating system kernel.


7. **Ctrl-C Handling**: Ctrl-C should terminate the current foreground process but not the shell itself.
                        Ctrl-C should not affect background jobs.
Ctrl-C sends the SIGINT(signal interrupt) signal to the foreground process group of the terminal. Ctrl-C delivers a SIGINT signal to the foreground process, terminating it but leaving the shell itself running.
    Pressing Ctrl-C will terminate the currently running foreground job (e.g., sleep 100),

    but the shell itself survives and gives you a new prompt.

    Background jobs are unaffected.
signal(SIGINT, SIG_IGN);
SIGINT is the interrupt signal (triggered by Ctrl-C). The C function signal(int signum, void (*handler)(int)) installs a handler for a given signal, where the handler can be the ignore action (SIG_IGN).
Using signal(SIGINT, SIG_IGN); demonstrates that processes (parent and children) can override the default terminal behavior. Foreground processes that normally stop with Ctrl+C can continue running, while background processes are unaffected in either case.

signal(SIGINT, SIG_DFL);
This sets the action for the interrupt signal (SIGINT) back to its default behavior.

Signal Handling in Parent and Child Processes

When a parent process installs a signal handler (e.g., SIG_IGN for SIGINT), the setting is inherited by child processes created with fork().

However, most shells (like bash) reset signal dispositions for foreground jobs, so the child may behave differently depending on whether it’s run in the foreground or background.

Foreground Processes

By default, the terminal sends SIGINT (Ctrl+C) to all processes in the foreground process group.

If the parent has SIGINT ignored and the child inherits this, pressing Ctrl+C will not stop the child either — it will also ignore the signal.

Unless explicitly changed, both parent and child keep running.

Background Processes

Background processes generally do not receive terminal-generated signals like SIGINT from Ctrl+C.

That means even if SIGINT were not ignored, background jobs are unaffected by Ctrl+C.

To terminate a background process, you typically use kill with its PID.


8. **No Zombies**: Your shell should not leave any zombie processes behind.
foreground child process: parent process should block and wait the child process, a new prompt will be presented to the user after the execution.
waitpid(pid, &status, 0): Blocks until a specific child (the one with process ID = pid) terminates.
The shell uses waitpid(pid, &status, 0) to wait for a specific child process (the one just forked for the foreground command). In this way, when the child process exits, the parent process (shell) will correctly reclaim resources, no zombie process will be generated.
This prevents interference with other child processes, such as background jobs, and ensures correct synchronization between the shell and the command it launched.
background child process: a new prompt will be presented immidiately to the user after receiving the command.
signal(SIGCHLD, SIG_IGN); when the child process exits, its state does not need to be preserved; it should be reclaimed directly.

If you use signal(SIGCHLD, SIG_IGN) for all children, the result of foreground processes would present after the new prompt and the shell would not wait for them, breaking the expected behavior. Therefore, shells use waitpid() for foreground jobs and ignore or reap SIGCHLD for background jobs to prevent zombies.

**Important:** Your shell has to be completely independent, and it is not allowed to delegate the command execution to other available shells.
**It is not allowed to use a system call system() to invoke `sh`, `bash` or any other system shell.**


# Test mannual
compile the files in linux: 
    mkdir build
    cd build
    cmake ..
    make
run './lsh' after succeeded to compile