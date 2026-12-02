#ifndef COMMAND_GROUPS_H
#define COMMAND_GROUPS_H

#include "command.h"

extern void command_groups_print_available(Command* commands[], bool help, bool help2);
extern void command_groups_print_aliases(void);
extern void command_groups_print_help(const char* exe_name, const char* group_name, Command* commands[], bool help,
                                      bool help2);
extern int  command_groups_normalize_argv(int* params_count, char* params[], Command* commands[], bool help,
                                          bool help2, bool* grouped_command);

#endif  // COMMAND_GROUPS_H