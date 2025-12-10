/*
 * string_parser.c
 *
 *  Created on: Nov 25, 2020
 *      Author: gguan, Monil
 *
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "string_parser.h"

#define _GUN_SOURCE

int count_token(char* buf, const char* delim)
{
	//TODO：
	/*
	*	#1.	Check for NULL string
	*	#2.	iterate through string counting tokens
	*		Cases to watchout for
	*			a.	string start with delimeter
	*			b. 	string end with delimeter
	*			c.	account NULL for the last token
	*	#3. return the number of token (note not number of delimeter)
	*/
	if(buf == NULL || delim == NULL) {
		return 0;
	}

	int count = 0;
	if(buf == NULL || delim == NULL) {
		return 0;
	}

	/*
	 * Count tokens without modifying the input buffer.
	 * Treat any character in `delim` as a separator (like strtok).
	 */
	int in_token = 0;
	char *p = buf;
	while(*p) {
		if(strchr(delim, *p)) {
			in_token = 0;
		}else {
			if (!in_token) {
				count++;
				in_token = 1;
			}
		}
		p++;
	}

	return count;
}

command_line str_filler(char* buf, const char* delim)
{
	//TODO：
	/*
	*	#1.	create command_line variable to be filled and returned
	*	#2.	count the number of tokens with count_token function, set num_token. 
    *           one can use strtok_r to remove the \n at the end of the line.
	*	#3. malloc memory for token array inside command_line variable
	*			based on the number of tokens.
	*	#4.	use function strtok_r to find out the tokens 
    *   #5. malloc each index of the array with the length of tokens,
	*			fill command_list array with tokens, and fill last spot with NULL.
	*	#6. return the variable.
	*/
	command_line cmd;
	char* buf_copy = strdup(buf); // Duplicate buffer for strtok_r (it modifies the buffer)
	if (buf_copy == NULL) {
		cmd.num_token = 0;
		cmd.command_list = NULL;
		return cmd; // Return empty command_line on memory allocation failure (avoid memleak)
	}

	/* Remove trailing newline from the duplicated buffer so tokens don't carry '\n' */
	char *nl = strchr(buf_copy, '\n');
	if (nl) *nl = '\0';

	/* Count tokens using the cleaned duplicate buffer */
	cmd.num_token = count_token(buf_copy, delim);
	cmd.command_list = (char**)malloc((cmd.num_token + 1) * sizeof(char*));
	if (cmd.command_list == NULL) {
		free(buf_copy);
		cmd.num_token = 0;
		return cmd; // Return empty command_line on memory allocation failure (avoid memleak)
	}
	char *saveptr;
	char *token = strtok_r(buf_copy, delim, &saveptr);
	int i = 0;
	while (token != NULL) {
		cmd.command_list[i] = strdup(token); // DONT MODIFY TOKEN DIRECTLY
		if (cmd.command_list[i] == NULL) {
			/* strdup failed: free previously allocated strings and the array, then return cleanly */
			for (int j = 0; j < i; j++) {
				free(cmd.command_list[j]);
			}
			free(cmd.command_list);
			cmd.command_list = NULL;
			cmd.num_token = 0;
			free(buf_copy);
			return cmd;
		}
		i++;
		token = strtok_r(NULL, delim, &saveptr);
	}
	/* Null-terminate the array if allocation succeeded */
	if (cmd.command_list != NULL) {
		cmd.command_list[cmd.num_token] = NULL;
	}

	free(buf_copy); // Free temporary buffer
	return cmd;
}

void free_command_line(command_line* command)
{
	//TODO：
	/*
	*	#1.	free the array base num_token
	*/
	if (command == NULL || command->command_list == NULL) {
		return;
	}
	for (int i = 0; i < command->num_token; i++) {
		free(command->command_list[i]);	
	}
	free(command->command_list);
	command->command_list = NULL; // Standard for something fundamental to projects
	command->num_token = 0;
}
