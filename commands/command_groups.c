#include "command_groups.h"

#include <stdio.h>

#include "commands.h"
#include "../utils/color.h"
#include "../utils/common.h"

typedef struct
{
    const char* name;
    const char* description;
} CommandGroupDescription;

static void print_usage_group_name(const char* group_name) {
    printf("%s%s%s", C_ENTRY1, group_name, C_RST);
}

static void print_usage_operation_name(const char* operation_name) {
    printf("%s%s%s", C_ENTRY1, operation_name, C_RST);
}

static const CommandGroupDescription group_descriptions[] = {
  {"sector", "Raw sector and disk-position operations."},
  {"image", "Create, format, and update image-level metadata."},
  {"fs", "Files, directories, filesystem metadata, and filesystem repair."},
  {"block", "Inspect and maintain interpreted AmigaDOS block structures."},
  {"recover", "Recover files to the host without modifying the source image."},
  {"clean", "Erase deleted-file or orphan data inside an image."},
  {"show", "Inspect Amiga file formats, locally or inside images."},
  {"dev", "Developer-only diagnostic and database commands."},
  {NULL, NULL}};

typedef struct
{
    const Command* command;
} CommandAlias;

static const CommandAlias command_aliases[] = {
  {&command_dir},
  {NULL}};

static const Command* find_command_alias(const char* alias) {
    for (int i = 0; command_aliases[i].command != NULL; ++i) {
        if (strcmp(command_aliases[i].command->name, alias) == 0) {
            return command_aliases[i].command;
        }
    }
    return NULL;
}

static const char* get_group_description(const char* group_name) {
    for (int i = 0; group_descriptions[i].name != NULL; ++i) {
        if (strcmp(group_descriptions[i].name, group_name) == 0) {
            return group_descriptions[i].description;
        }
    }
    return NULL;
}

static const char* get_command_alias(const Command* command) {
    for (int i = 0; command_aliases[i].command != NULL; ++i) {
        if (command_aliases[i].command == command) {
            return command->name;
        }
    }
    return NULL;
}

static bool has_group(Command* commands[], const char* group_name) {
    for (int i = 0; commands[i] != NULL; ++i) {
        if (commands[i]->group && strcmp(commands[i]->group, group_name) == 0) {
            return true;
        }
    }
    return false;
}

static const char* get_group_operation(const Command* command) {
    return command->group_operation ? command->group_operation : command->name;
}

static const Command* find_group_command(Command* commands[], const char* group_name,
                                         const char* operation_name, int params_count,
                                         char* params[]) {
    for (int i = 0; commands[i] != NULL; ++i) {
        Command* command = commands[i];
        if (!command->group || strcmp(command->group, group_name) != 0 ||
            strcmp(get_group_operation(command), operation_name) != 0) {
            continue;
        }
        if (!command->group_match || command->group_match(params_count, params)) {
            return command;
        }
    }
    return NULL;
}

static bool group_seen_before(Command* commands[], int index) {
    const char* group_name = commands[index]->group;
    for (int i = 0; i < index; ++i) {
        if (commands[i]->group && strcmp(commands[i]->group, group_name) == 0) {
            return true;
        }
    }
    return false;
}

static bool group_operation_seen_before(Command* commands[], int index) {
    const char* group_name = commands[index]->group;
    const char* operation_name = get_group_operation(commands[index]);
    for (int i = 0; i < index; ++i) {
        if (commands[i]->group && strcmp(commands[i]->group, group_name) == 0 &&
            strcmp(get_group_operation(commands[i]), operation_name) == 0) {
            return true;
        }
    }
    return false;
}

static const Command* find_next_group_command(Command* commands[], const char* group_name,
                                              const char* after_operation) {
    const Command* next_command = NULL;
    for (int i = 0; commands[i] != NULL; ++i) {
        const Command* command = commands[i];
        if (!command->group || strcmp(command->group, group_name) != 0 ||
            group_operation_seen_before(commands, i)) {
            continue;
        }

        const char* operation_name = get_group_operation(command);
        if (after_operation && strcmp(operation_name, after_operation) <= 0) {
            continue;
        }
        if (!next_command || strcmp(operation_name, get_group_operation(next_command)) < 0) {
            next_command = command;
        }
    }
    return next_command;
}

static void print_group_operations(Command* commands[], const char* group_name, bool help, bool help2) {
    const char* after_operation = NULL;
    for (;;) {
        const Command* command = find_next_group_command(commands, group_name, after_operation);
        if (!command) {
            break;
        }

        char        full_name[128];
        const char* alias = get_command_alias(command);
        if (alias) {
            snprintf(full_name, sizeof(full_name), "%s %s, %s", group_name, get_group_operation(command), alias);
        } else {
            snprintf(full_name, sizeof(full_name), "%s %s", group_name, get_group_operation(command));
        }
        printf("  %s%-26s%s", C_ENTRY1, full_name, C_RST);
        if (command->desc && help) {
            printf(" - %s", command->desc);
        }
        if (command->params && help2) {
            printf(" ");
            print_usage_text_with_switches(stdout, command->params);
        }
        printf("\n");
        after_operation = get_group_operation(command);
    }
}

void command_groups_print_available(Command* commands[], bool help, bool help2) {
    bool first_group = true;
    for (int i = 0; commands[i] != NULL; ++i) {
        if (!commands[i]->group || group_seen_before(commands, i)) {
            continue;
        }

        const char* group_name = commands[i]->group;
        if (!help && !help2) {
            printf("  ");
            print_usage_group_name(group_name);
            printf(" <");
            bool        first = true;
            const char* after_operation = NULL;
            for (;;) {
                const Command* command = find_next_group_command(commands, group_name, after_operation);
                if (!command) {
                    break;
                }
                if (!first) printf(" | ");
                print_usage_operation_name(get_group_operation(command));
                first = false;
                after_operation = get_group_operation(command);
            }
            printf(">\n");
        } else {
            if (!first_group) {
                printf("\n");
            }
            print_group_operations(commands, group_name, help, help2);
            first_group = false;
        }
    }
}

void command_groups_print_aliases(void) {
    printf("\n%sAliases:%s\n\n", C_HEADER, C_RST);
    for (int i = 0; command_aliases[i].command != NULL; ++i) {
        const Command* command = command_aliases[i].command;
        printf("  %s%s => %s %s%s\n", C_ENTRY1, command->name, command->group, get_group_operation(command), C_RST);
    }
    printf("\n");
}

void command_groups_print_help(const char* exe_name, const char* group_name, Command* commands[], bool help,
                               bool help2) {
    printf("Usage: %s ", exe_name);
    print_usage_group_name(group_name);
    print_usage_text_with_switches(stdout, " <operation> <arguments> [switches]\n\n");

    const char* description = get_group_description(group_name);
    if (description) {
        printf("Description:\n  %s\n\n", description);
    }

    printf("Operations:\n");
    print_group_operations(commands, group_name, help || !help2, help2);
    printf("\nRun '%s %s <operation> --help' for operation-specific parameters.\n", exe_name, group_name);
}

int command_groups_normalize_argv(int* params_count, char* params[], Command* commands[], bool help, bool help2,
                                  bool* grouped_command) {
    *grouped_command = false;
    command_set_usage_name(NULL);
    if (*params_count >= 2) {
        const Command* alias_command = find_command_alias(params[1]);
        if (alias_command) {
            if (help || help2) {
                char command_name[128];
                snprintf(command_name, sizeof(command_name), "%s %s, %s", alias_command->group,
                         get_group_operation(alias_command), alias_command->name);
                command_set_usage_name(command_name);
                print_command_usage_full(params[0], alias_command->name, alias_command->params,
                                         alias_command->params_values, alias_command->desc, alias_command->example);
                return ERRORLEVEL_BAD_PARAMS;
            }
            *grouped_command = true;
            return ERRORLEVEL_OK;
        }
    }
    if (*params_count < 2 || !has_group(commands, params[1])) {
        return ERRORLEVEL_OK;
    }

    if (*params_count < 3) {
        command_groups_print_help(params[0], params[1], commands, help, help2);
        return ERRORLEVEL_BAD_PARAMS;
    }

    const char*    group_name = params[1];
    const char*    operation_name = params[2];
    const Command* command = find_group_command(commands, group_name, operation_name, *params_count, params);
    if (!command) {
        fprintf(stderr, "Unknown %s operation: %s\n\n", group_name, operation_name);
        command_groups_print_help(params[0], group_name, commands, help, help2);
        return ERRORLEVEL_BAD_COMMAND;
    }

    char command_name[128];
    snprintf(command_name, sizeof(command_name), "%s %s", group_name, get_group_operation(command));
    command_set_usage_name(command_name);

    if (help || help2) {
        print_command_usage_full(params[0], command_name, command->params, command->params_values,
                                 command->desc, command->example);
        return ERRORLEVEL_BAD_PARAMS;
    }

    char* normalized_name = strdup(command->name);
    if (!normalized_name) {
        return ERRORLEVEL_COMMAND_ERROR;
    }

    free(params[1]);
    free(params[2]);
    params[1] = normalized_name;
    for (int i = 2; i < *params_count - 1; ++i) {
        params[i] = params[i + 1];
    }
    --(*params_count);
    params[*params_count] = NULL;

    if (command->group_normalize) {
        int normalize_result = command->group_normalize(params_count, params);
        if (normalize_result != ERRORLEVEL_OK) {
            return normalize_result;
        }
    }

    *grouped_command = true;
    return ERRORLEVEL_OK;
}