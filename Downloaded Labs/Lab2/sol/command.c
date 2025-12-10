#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <dirent.h>

int is_txt_file(char *name) {
    char *ext = strrchr(name, '.');
    return ext && strcmp(ext, ".txt") == 0;
}

int is_py_file(char *name) {
    char *ext = strrchr(name, '.');
    return ext && strcmp(ext, ".py") == 0;
}

void lfcat(){
/* High level functionality you need to implement: */

	/* Get the current directory with getcwd() */
	char cwd[1024];
	if (getcwd(cwd, sizeof(cwd)) == NULL) {
        perror("getcwd failed");
        exit(EXIT_FAILURE);
    }

	/* Open the dir using opendir() */
	DIR *dir = opendir(cwd);
    if (!dir) {
        perror("opendir failed");
        exit(EXIT_FAILURE);
    }

	/* use a while loop to read the dir with readdir()*/
	struct dirent *entry;
	while((entry = readdir(dir)) != NULL){
		/* You can debug by printing out the filenames here */
		char *name = entry->d_name;

		/* Option: use an if statement to skip any names that are not readable files (e.g. ".", "..", "main.c", "lab2.exe", "output.txt" */
		if((is_txt_file(name) || is_py_file(name)) && (strcmp(name, "output.txt")!=0) && (strcmp(name, "output_ans.txt")!=0)){
			// printf("File: %s\n", name);
			
			/* Open the file */
			if (freopen("output.txt", "a", stdout) == NULL) {
				perror("freopen failed");
				return;
			}
			FILE *stream = fopen(name, "r");
			if (stream == NULL) {
				perror("fopen");
               	exit(EXIT_FAILURE);
			}

			/* write the file name */
			char buf[128];
			strcpy(buf, "File: ");
			strcat(buf, name);
			strcat(buf, "\n");
			write(STDOUT_FILENO, buf, strlen(buf));

			char *line = NULL;
			size_t len = 0;
			ssize_t size;
			
			/* Read in each line using getline() */
			while ((size = getline(&line, &len, stream)) != -1) {
				/* Write the line to stdout */
				write(STDOUT_FILENO, line, size);
			}
			
			/* write 80 "-" characters to stdout */
			const char *sep = "\n--------------------------------------------------------------------------------\n";
			write(STDOUT_FILENO, sep, strlen(sep));

			free(line);
			fclose(stream);
			freopen("/dev/tty", "w", stdout); 
		}
	}

	/*close the directory you were reading from using closedir() */
	closedir(dir);
}
