#include<stdio.h>
#include <sys/types.h>
#include<stdlib.h>
#include<unistd.h>
#include<sys/wait.h>

void script_print (pid_t* pid_ary, int size);

int main(int argc,char*argv[])
{
	if (argc != 2)
	{
		printf ("Wrong number of arguments\n");
		printf("Input: ./lab4 <num_processes>\n");
		exit (0);
	}
 	//get processes from cmd argument
	int num_processes = atoi(argv[1]);
	//	#1	declare child process pool
	pid_t *process_pool = malloc(sizeof(pid_t) * num_processes);
	
	//spawn n new processes
	for(int i = 0; i < num_processes; i++){
		//spawn a new process with fork
        pid_t pid = fork();
		if (pid ==0){ //this is a child process
			char *program = "./iobound";
			//I use 5 seconds here because 10 felt a bit long.
            char *args[] = {program, "-seconds", "5", NULL};
            
            // have the child process run the iobound program 
            execvp(program, args);

            // If exec fails
            perror("execvp failed");
            exit(EXIT_FAILURE);
		}
		
		else if (pid > 0) {
            // Parent process: store child PID
            process_pool[i] = pid;
        } else {
            perror("fork failed");
            free(process_pool);
            exit(EXIT_FAILURE);
        }
        if(process_pool[i] < 0 ){
            perror("Fork error!");
        }

	}
	// #3 Call script_print            	
	//the purpose of script_print is to see the pids of other running processes running top	
	//this function doesnt really work on ix-dev and will probably throw an error, but this is fine.
	script_print(process_pool,num_processes);

	// #4 Wait for child processes to finish
    for (int i = 0; i < num_processes; i++) {
        waitpid(process_pool[i], NULL, 0);
    }
	
	//	#5	free any dynamic memory
	free(process_pool);	

	return 0;
}


void script_print (pid_t* pid_ary, int size)
//this script does not really work on ixdev
//instead ssh with a new terminal and run top
{

	FILE* fout;
	fout = fopen ("top_script.sh", "w");
	fprintf(fout, "#!/bin/bash\ntop");
	for (int i = 0; i < size; i++)
	{
		fprintf(fout, " -p %d", (int)(pid_ary[i]));
	}
	fprintf(fout, "\n");
	fclose (fout);
	
	char* top_arg[] = {"gnome-terminal", "--", "bash", "top_script.sh", NULL};
	
	pid_t top_pid;

	top_pid = fork();
	{
		if (top_pid == 0)
		{
			if(execvp(top_arg[0], top_arg) == -1)
			{
				perror ("top command: ");
			}
			exit(0);
		}
	}
}


