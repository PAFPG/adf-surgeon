// commands.h
#ifndef COMMANDS_H
#define COMMANDS_H

#include "command.h"

// Declare external commands
extern Command command_eight_svx;
extern Command command_archive;
extern Command command_bam;
extern Command command_clone_dates;
extern Command command_comment;
extern Command command_compare;
extern Command command_convert;
extern Command command_copy;
extern Command command_create;
extern Command command_date;
#ifdef DEBUG
extern Command command_db_add;
#endif
extern Command command_delete;
extern Command command_dir;
extern Command command_dir_compare;
extern Command command_disk_time;
extern Command command_entry;
extern Command command_export;
extern Command command_extract_adf;
extern Command command_extract_file;
extern Command command_extract_orphans;
extern Command command_fill;
extern Command command_find_duplicated;
extern Command command_find_refs;
extern Command command_fingerprint;
extern Command command_font;
extern Command command_fix_bads;
extern Command command_fix_checksum;
extern Command command_fix_dates;
extern Command command_fix_saddam;
extern Command command_format;
#ifdef DEBUG
extern Command command_hash;
#endif
extern Command command_hashchain;
extern Command command_hex_dump;
extern Command command_icon;
extern Command command_keymap;
extern Command command_identify;
extern Command command_import;
extern Command command_import_file;
extern Command command_install_bb;
extern Command command_label;
extern Command command_list_bads;
extern Command command_list_blocks;
extern Command command_make_adf;
extern Command command_mkdir;
extern Command command_patch;
extern Command command_protect;
extern Command command_rename;
extern Command command_replace_file;
extern Command command_report;
extern Command command_repair;
extern Command command_salvage;
extern Command command_search;
extern Command command_search_and_wipe;
extern Command command_show;
extern Command command_system_configuration;
extern Command command_type;
extern Command command_undelete;
extern Command command_version;
extern Command command_wipe;
extern Command command_wipe_deleted;
#ifdef DEBUG
extern Command command_wipe_by_header_key;
#endif
extern Command command_wipe_orphans;

#endif  // COMMANDS_H
