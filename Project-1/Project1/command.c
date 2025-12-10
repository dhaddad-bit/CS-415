#include <string.h>
#include <unistd.h>
#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <fcntl.h>
#include <libgen.h>
#include "command.h"

static int output_stream = STDOUT_FILENO;
void set_output_descriptor(int fd) {
    output_stream = fd;
}

void showCurrentDir() {
    char pwd_buffer[1024];
    if (getcwd(pwd_buffer, sizeof(pwd_buffer)) != NULL) {
        write(output_stream, pwd_buffer, strlen(pwd_buffer));

        write(output_stream, "\n", 1);
    }
    else {
        perror("getcwd() error");
    }
}

void listDir() {
    DIR *curr_dir = opendir(".");
    if (curr_dir == NULL) {
        perror("opendir() error");
        return;
    }
    struct dirent *entry;
    while ((entry = readdir(curr_dir)) != NULL) {
        char *name = entry->d_name;

        write(output_stream, name, strlen(name));
        write(output_stream, " ", 1);
    }
    write(output_stream, "\n", 1);
    closedir(curr_dir);

}

void makeDir(char *dirName) {
    if (mkdir(dirName, 0700) == -1) {
        // Report error with directory already..
        perror("mkdir error");
    }
    // Else, mkdir executed successfully and created directory dirName
}

void changeDir(char *dirName) {
    // Attempt to change the current working directory.
    if (chdir(dirName) == -1) {
        // If it fails, chdir returns -1...
        // perror for error handling
        perror("chdir error");
    }
    // else it was successful and directory changed to dirName
}

void deleteFile(char *fileName) {
    // Attempt to delete file
    if (remove(fileName) == -1) {
        // If remove(2) fails it returns -1
        // perror for error handling
        perror("remove error");
    }
    // else successful, the file is deleted, no output
}

void displayFile(char *fileName) {
    // Attempt to open file
    int file_descriptor = open(fileName, O_RDONLY /*flag for read only (manpage)*/);
    if (file_descriptor == -1) {
        perror("open error");
        return;
    }

    // Create buffer for file lines
    char line[1024];
    ssize_t line_bytes;

    // Loop through as long as read() is successful i.e., line_bytes > 0
    while ((line_bytes = read(file_descriptor, line, sizeof(line))) > 0) {
        if (write(output_stream, line, line_bytes) != line_bytes) {
            perror("write error");
            break;
        }
    }

    // Read error handling upon early exit of loop read() returns -1
    if (line_bytes == -1) {
        perror("read error");
    }
    // Close file
    close(file_descriptor);
}

void copyFile(char* sourceFile, char* destFile) {
    // Subdirectories/directories aren't working!!!! Add logic here: (had to get help here)
    // gemini.google.com "{current code} What system calls would help me deal with directories/subdirectories being called in this function"
    struct stat path_status;
    char* finalDest;
    int used_malloc = 0; // FLAG for freeing memory

    if (stat(destFile, &path_status) == 0 && S_ISDIR(path_status.st_mode)) {
        used_malloc = 1;

        // MEMORY LEAKS STILL???
        char* source_copy = strdup(sourceFile);
        char* source_basename = basename(source_copy);

        // Allocate memory for new path to destFile
        finalDest = malloc(strlen(destFile) + strlen(source_basename) + 2);

        // Use string library to manipulate path
        strcpy(finalDest, destFile);  // "dest"
        strcat(finalDest, "/");       // "dest/"
        strcat(finalDest, source_basename); // "dest/basename".  ### this part confused me a lot ### TODO 
        
        free(source_copy);
    } else {
        // Yay! the simple case I thought of first, just a file name
        finalDest = destFile;
    }
    // Like cat, but write to destination file instead of STDOUT_FILENO
    int source_descriptor = open(sourceFile, O_RDONLY);
    if (source_descriptor == -1) {
        perror("open (source) error");
        if (used_malloc) { free (finalDest); } // Memory leak in my code using valgrind
        return;
    }
    // Open destination file two cases for handling (file exists) (file doesn't exist)
    // !!! USE finalDest as destination now !!!
    int dest_descriptor = open(finalDest, O_WRONLY | O_CREAT | O_TRUNC, 0666); // gemini.google.com ("How do I check for cases of file existence in open(2)")
    if (dest_descriptor == -1) {
        perror("open (destination) error");
        close(source_descriptor); // Fixed leak when using single if statement
        if (used_malloc) { free(finalDest); }
        return;
    }
    // Create buffer read/write (same as cat)
    char line[1024];
    ssize_t line_bytes;
    while ((line_bytes = read(source_descriptor, line, sizeof(line))) > 0) {
        if (write(dest_descriptor, line, line_bytes) != line_bytes) {
            perror("write error");
            break;
        }
    }
    // Read error handling upon early exit of loop read() returns -1
    if (line_bytes == -1) {
        perror("read error");
    }
    // Close files
    close(source_descriptor);
    close(dest_descriptor);
    if (used_malloc) { 
        free(finalDest); 
    }
}

void moveFile(char *sourceFile, char *destFile) {
    // Copy the file from the source to the destination
    copyFile(sourceFile, destFile);
    // Delete original source file
    deleteFile(sourceFile);
}