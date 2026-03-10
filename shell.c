#include <stdio.h>
#include <stdlib.h> //for free(line)
#include <string.h>
#include <unistd.h> // for fork() and other functions
#include <sys/wait.h> // for waitpid()
#include <fcntl.h> // defines constants, data types, and functions for file control operations.

int main(void){
    //declaring variables
    char *line = NULL;
    size_t len = 0; //It tells getline how much memory is currently available, like if getline allocates 128 bytes then len = 128.
    ssize_t nread; //creating signed integer (can store -ve values). nread stores the number of characters actually read from input.

    //infinite loop
    while(1) {
        printf("myshell> "); //print prompt
        fflush(stdout); //pushes anything in memory straight to the output window
        nread = getline(&line, &len, stdin);
        if (nread == -1) { //accounting for error
            printf("\n");
            break;
        }

        if (nread > 0 && line[nread-1] == '\n') {
            line[nread-1] = '\0';
        }

        char *argv[64];
        int i = 0;
        char *token = strtok(line, " \t");
        while(token != NULL && i<63) { //makes sure to keep tokenizing until encountering NULL. i is less than 63 because remember indexing starts from 0 and we need the 64th spot (having index 63) to contain NULL.
            argv[i] = token;
            i++; //you could've rewritten these two lines compactly with arg[i++] = token; but thats chill.
            token = strtok(NULL, " \t"); //syntax dictates that first argument must be NULL so that the function continues tokenizing from where it left off, else it will restart from the start of the string
        }

        argv[i] = NULL;

        if(argv[0] == NULL) {
            continue;
        }
        
        if(strcmp(argv[0], "exit") == 0) {
            int code = 0;

            if(argv[1] != NULL) {
                code = atoi(argv[1]);
            }

            printf("Terminated with status code %d\n", code);
            break; //actually escapes the conditional block and frees memory etc. 
        }

        //dealing with change directory (cd) process inputted from the user, which has to be dealt with in the parent. because if the child deals with it, it changes directories and dies (as it's supposed to) so there is no real change. 
        if(strcmp(argv[0], "cd") == 0) {
            char *path;

            if (argv[1] == NULL) {
                path = getenv("HOME"); //if user inputs just cd and nothing after then it changes dir to home
            }
            else {
                path = argv[1]; //the dir gets changed to wtv the user inputted after cd 
            }
            if (chdir(path) != 0) { //attempting directory change
                perror("cd"); //print error if it fails
            }
            continue;
        }
        
        // feature for overwrite (>) and append (>>)

        char *out_file = NULL;
        int append_mode = 0;

        for(int k = 0; argv[k] != NULL; k++) { //keeps iterating until it finds a NULL and breaks the loop
            if(strcmp(argv[k], ">") == 0) {
                append_mode = 0;

                if(argv[k+1] == NULL) { //missing filename check
                    printf("redirection: missing output file\n");
                    argv[0] = NULL; //ensures the command will not execute later
                    break;
                }

                out_file = argv[k+1];
                argv[k] = NULL;
                break;
            }
            else if(strcmp(argv[k], ">>") == 0) {
                append_mode = 1; 

                if(argv[k+1] == NULL) { //missing filename check
                    printf("redirection: missing output file\n");
                    argv[0] = NULL; //ensures the command will not execute later
                    break;
                }

                out_file = argv[k+1];
                argv[k] = NULL;
                break;
            }
        }

        if (argv[0] == NULL) {
            continue;
        }

        //feature for input redirection (<)
        char *in_file = NULL;
        for(int k = 0; argv[k] != NULL; k++) { //keeps iterating until it finds a NULL and breaks the loop
            if(strcmp(argv[k], "<") == 0) {
                if(argv[k+1] == NULL) { //missing filename check
                    printf("redirection: missing input file\n");
                    argv[0] = NULL; //ensures the command will not execute later
                    break;
                }
                in_file = argv[k+1];
                argv[k] = NULL;
                break;
            }
        }
        if (argv[0] == NULL) {
            continue;
        }

        char **right_argv; 
        int pipe_index = -1; 
        for (int k = 0; argv[k] != NULL; k++) {
            if(strcmp(argv[k], "|") == 0) {
                if(argv[k+1] == NULL) {
                    printf("error: missing followup command\n");
                    argv[0] = NULL;
                    break;
                }
                //else (when everything functions smoothly)
                pipe_index = k;
                break;
            }
        }

        if(pipe_index != -1) {
            argv[pipe_index] = NULL;
            right_argv = &argv[pipe_index+1];

            int pipefd[2]; //creates an array of two integers; we reserve space for pipefd[0] (read end) and pipefd[1] (write end).

            //error check:
            if (pipe(pipefd) < 0) {
                perror("pipe");
                continue;
            }

            //calling the first child process:

            pid_t pid1 = fork();
            if(pid1 < 0) { //checking if fork failed 
                perror("fork");
                continue; 
            }

            if(pid1 == 0) { //this means we are inside the first child process. this block is the code for the child that will run the left command
                dup2(pipefd[1], STDOUT_FILENO); //MAKE STDOUT POINT TO THE PIPE'S WRITE END (note: stdout is literally what pops up to the terminal)
                close(pipefd[0]); //this child process doesn't need the read end of the pipe, it only writes 
                close(pipefd[1]); //after dup2, the write end of the pipe isnt needed either 
                execvp(argv[0], argv); //since stdout was redirected to the pipe, the output of argv[0] (can be smn like ls, or whatever process) gets redirected into the pipe.

                //if execvp fails
                perror("execvp");
                _exit(1); 

            }

            pid_t pid2 = fork();
            if(pid2 < 0) { //checking if fork failed 
                perror("fork");
                continue; 
            }

            if(pid2 == 0) {
                dup2(pipefd[0], STDIN_FILENO); //making STDIN point to the read end of the pipe.
                close(pipefd[1]);
                close(pipefd[0]);
                execvp(right_argv[0], right_argv);
                
                //if error happens the following will print
                perror("execvp");
                _exit(1);

            }

            close(pipefd[0]);
            close(pipefd[1]);

            waitpid(pid1, NULL, 0);
            waitpid(pid2, NULL, 0);
            continue;
        }

        pid_t pid = fork();
        if (pid < 0) {
            perror("fork"); //if fork fails
            continue;
        }
        else if(pid == 0) { 

            if (in_file != NULL) { //input redirection
                int fd2;
                fd2 = open(in_file, O_RDONLY);

                if(fd2 < 0) {
                    perror("open");
                    _exit(1);
                }
                else if (dup2(fd2, STDIN_FILENO) < 0) {
                    perror("dup2");
                    _exit(1);
                }

                close(fd2);

            }

            if(out_file != NULL) { //output redirection
                int fd; 
                if (append_mode == 0) {
                    fd = open(out_file,  O_WRONLY | O_CREAT | O_TRUNC, 0644); //open file for writing only | create file if it doesn't exist | erase file contents if they already exist, 0644 is the file permission mode used only when the file is created (its some general number)
                }
                else {
                    fd = open(out_file, O_WRONLY | O_CREAT | O_APPEND, 0644); //O_APPEND is the only difference between the overwrite and append commands
                }

                if (fd < 0) {
                    perror("open");
                    _exit(1);
                }
                else {
                    if (dup2(fd, STDOUT_FILENO) < 0) {
                        perror("dup2");
                        _exit(1);
                    }

                    close(fd);
                }

            }
            
            execvp(argv[0], argv); //argv[0] points to original filename. the other argv is an array of pointers that represents the argument list for the new program, and it ends with null like how the above ends with null too.
            perror("execvp"); //error if execvp fails. this won't always run cos if execvp succeeds, then the whole shell code gets replaced by the ls process. 
            _exit(1); //underscore means immediate process termination, no buffer flushing and no cleanup (cos remember we have a parent function too, buffer flushing can cause double printing etc to happen. so _exit immediately just exits everything)



        
        }
        else {
            int status;
            waitpid(pid, &status, 0);
        }

    }  // closes while loop

    free(line); //free memory
    return(0);

}  // closes main