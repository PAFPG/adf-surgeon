#include "file_database.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "adf_file_matching.h"
#include "common.h"
#include "entities/mem_buffer.h"
#include "../hashes/crc32.h"
#include "utils-file.h"
#include "xml.h"

#define FILE_DATABASE_BUCKETS 65536u

typedef struct
{
    FileIdentification* entries;
    size_t              size;
    size_t              capacity;
    uint32_t*           offsets;
    int                 initialized;
    int                 indexed;
} FileDatabase;

typedef struct
{
    unsigned long id;
    char          value[FILE_ID_DESCRIPTION_MAX];
} FileDatabaseReference;

static FileDatabase database = {0};

static const FileIdentification* find_unsorted(uint32_t crc32);

static int is_icon_name(const char* name) {
    size_t length;
    if (!name) return 0;
    length = strlen(name);
    return (length >= 5 && strcmpi(name + length - 5, ".info") == 0) ||
           (length >= 7 && strcmpi(name + length - 7, ".noinfo") == 0);
}

static int has_extension(const char* name, const char* extension) {
    size_t name_length;
    size_t extension_length;
    if (!name || !extension) return 0;
    name_length = strlen(name);
    extension_length = strlen(extension);
    return name_length >= extension_length &&
           strcmpi(name + name_length - extension_length, extension) == 0;
}

static int is_documentation_name(const char* name) {
    const char* basename;
    if (!name) return 0;
    basename = strrchr(name, '/');
    basename = basename ? basename + 1 : name;
    return has_extension(basename, ".doc") ||
           has_extension(basename, ".dok") ||
           has_extension(basename, ".help") ||
           has_extension(basename, ".guide") ||
           has_extension(basename, ".txt") ||
           has_extension(basename, ".readme") ||
           strcmpi(basename, "readme") == 0 ||
           strcmpi(basename, "documentation") == 0;
}

static int has_path_prefix(const char* path, const char* prefix) {
    size_t length;
    if (!path || !prefix) return 0;
    length = strlen(prefix);
    return _strnicmp(path, prefix, length) == 0 &&
           (path[length] == '\0' || path[length] == '/');
}

static int is_excluded_file(const char* name, const char* path) {
    return is_icon_name(name) ||
           is_documentation_name(name) ||
           has_extension(name, ".crossdos") ||
           (name && strcmpi(name, "wbprefs") == 0) ||
           (name && strcmpi(name, "wbconfig.prefs") == 0) ||
           has_path_prefix(path, "Prefs/Presets") ||
           has_path_prefix(path, "Prefs/Env-Archive") ||
           (path && _strnicmp(path, "Tools/VideoAdjust/", 18) == 0);
}

static void copy_string(char* destination, size_t destination_size,
                        const char* source) {
    if (!destination || destination_size == 0) return;
    if (!source) source = "";
    strncpy(destination, source, destination_size - 1);
    destination[destination_size - 1] = '\0';
}

static int append_entry(const FileIdentification* entry) {
    FileIdentification* resized;
    size_t              capacity;

    if (database.size == database.capacity) {
        capacity = database.capacity ? database.capacity * 2 : 64;
        resized = (FileIdentification*)realloc(
            database.entries, capacity * sizeof(FileIdentification));
        if (!resized) return 0;
        database.entries = resized;
        database.capacity = capacity;
    }
    database.entries[database.size++] = *entry;
    database.indexed = 0;
    return 1;
}

static int compare_crc32(const void* left, const void* right) {
    const FileIdentification* a = (const FileIdentification*)left;
    const FileIdentification* b = (const FileIdentification*)right;
    if (a->crc32 < b->crc32) return -1;
    if (a->crc32 > b->crc32) return 1;
    return 0;
}

static int build_index(void) {
    size_t bucket;
    size_t entry = 0;

    if (database.offsets) free(database.offsets);
    database.offsets = NULL;
    if (database.size > 1) {
        qsort(database.entries, database.size, sizeof(FileIdentification), compare_crc32);
    }
    database.offsets = (uint32_t*)calloc(FILE_DATABASE_BUCKETS + 1,
                                         sizeof(uint32_t));
    if (!database.offsets) return 0;
    for (bucket = 0; bucket < FILE_DATABASE_BUCKETS; ++bucket) {
        database.offsets[bucket] = (uint32_t)entry;
        while (entry < database.size &&
               (database.entries[entry].crc32 >> 16) == bucket) {
            ++entry;
        }
    }
    database.offsets[FILE_DATABASE_BUCKETS] = (uint32_t)entry;
    database.indexed = 1;
    return 1;
}

static int append_reference(FileDatabaseReference** references, size_t* count,
                            size_t* capacity, unsigned long id,
                            const char* value) {
    FileDatabaseReference* resized;
    size_t                 new_capacity;

    if (*count == *capacity) {
        new_capacity = *capacity ? *capacity * 2 : 32;
        resized = (FileDatabaseReference*)realloc(
            *references, new_capacity * sizeof(FileDatabaseReference));
        if (!resized) return 0;
        *references = resized;
        *capacity = new_capacity;
    }
    (*references)[*count].id = id;
    copy_string((*references)[*count].value,
                sizeof((*references)[*count].value), value);
    ++*count;
    return 1;
}

static void load_references(const char* xml, const char* tag,
                            const char*             value_attribute,
                            FileDatabaseReference** references,
                            size_t*                 count) {
    xml_parser_t parser = xml_parser_init(xml);
    size_t       capacity = 0;

    while (xml_find_opening_tag(&parser, tag)) {
        char        id_text[16] = {0};
        char        value[FILE_ID_DESCRIPTION_MAX] = {0};
        const char* tag_end;

        if (xml_extract_attribute(&parser, "id", id_text, sizeof(id_text)) &&
            xml_extract_attribute(&parser, value_attribute, value,
                                  sizeof(value))) {
            xml_decode_entities(value);
            if (!append_reference(references, count, &capacity,
                                  strtoul(id_text, NULL, 10), value)) {
                break;
            }
        }
        tag_end = strchr(parser.xml + parser.pos, '>');
        if (!tag_end) break;
        parser.pos = (size_t)(tag_end - parser.xml) + 1;
    }
}

static const char* find_reference(const FileDatabaseReference* references,
                                  size_t count, const char* id_text) {
    unsigned long id;
    char*         end;
    size_t        index;

    if (!id_text || !*id_text) return NULL;
    id = strtoul(id_text, &end, 10);
    if (*end != '\0') return NULL;
    for (index = 0; index < count; ++index) {
        if (references[index].id == id) return references[index].value;
    }
    return NULL;
}

static void load_database(void) {
    char                   path[_MAX_PATH];
    mem_buffer_t           xml;
    mem_buffer_t           terminated;
    xml_parser_t           parser;
    FileDatabaseReference* sources = NULL;
    FileDatabaseReference* descriptions = NULL;
    size_t                 source_count = 0;
    size_t                 description_count = 0;

    if (database.initialized) return;
    database.initialized = 1;
    if (!join_path(path, sizeof(path), get_exe_directory(), "databases/files.xml", '/') ||
        !file_exists(path)) return;
    xml = file_read_binary(path);
    if (!xml.data || xml.size == 0) {
        mem_buffer_free(&xml);
        build_index();
        return;
    }
    terminated = mem_buffer_alloc(xml.size + 1);
    if (!terminated.data) {
        mem_buffer_free(&xml);
        build_index();
        return;
    }
    memcpy(terminated.data, xml.data, xml.size);
    terminated.data[xml.size] = '\0';
    load_references((const char*)terminated.data, "Disk", "name", &sources,
                    &source_count);
    load_references((const char*)terminated.data, "Text", "value",
                    &descriptions, &description_count);
    parser = xml_parser_init((const char*)terminated.data);

    while (xml_find_opening_tag(&parser, "File")) {
        FileIdentification item = {0};
        char               crc[16] = {0};
        char               source[FILE_ID_SOURCE_MAX] = {0};
        char               description[FILE_ID_DESCRIPTION_MAX] = {0};
        const char*        referenced;
        const char*        slash;
        const char*        tag_end;

        if (xml_extract_attribute(&parser, "crc32", crc, sizeof(crc)) &&
            xml_extract_attribute(&parser, "path", item.path, sizeof(item.path)) &&
            xml_extract_attribute(&parser, "source", source, sizeof(source))) {
            xml_extract_attribute(&parser, "name", item.name, sizeof(item.name));
            xml_extract_attribute(&parser, "description", description,
                                  sizeof(description));
            item.crc32 = (uint32_t)strtoul(crc, NULL, 16);
            xml_decode_entities(item.path);
            xml_decode_entities(item.name);
            xml_decode_entities(source);
            xml_decode_entities(description);
            if (!item.name[0]) {
                slash = strrchr(item.path, '/');
                copy_string(item.name, sizeof(item.name),
                            slash ? slash + 1 : item.path);
            }
            referenced = find_reference(sources, source_count, source);
            copy_string(item.source, sizeof(item.source),
                        referenced ? referenced : source);
            referenced = find_reference(descriptions, description_count,
                                        description);
            copy_string(item.description, sizeof(item.description),
                        referenced ? referenced : description);
            if (!is_excluded_file(item.name, item.path) &&
                !find_unsorted(item.crc32)) append_entry(&item);
        }
        tag_end = strchr(parser.xml + parser.pos, '>');
        if (!tag_end) break;
        parser.pos = (size_t)(tag_end - parser.xml) + 1;
    }
    if (descriptions) free(descriptions);
    if (sources) free(sources);
    mem_buffer_free(&terminated);
    mem_buffer_free(&xml);
    build_index();
}

const FileIdentification* file_database_lookup(uint32_t crc32) {
    uint32_t left;
    uint32_t right;

    load_database();
    if (!database.indexed && !build_index()) return NULL;
    left = database.offsets[crc32 >> 16];
    right = database.offsets[(crc32 >> 16) + 1];
    while (left < right) {
        uint32_t middle = left + (right - left) / 2;
        if (database.entries[middle].crc32 < crc32) {
            left = middle + 1;
        } else {
            right = middle;
        }
    }
    if (left < database.size && database.entries[left].crc32 == crc32) {
        return &database.entries[left];
    }
    return NULL;
}

size_t file_database_entry_count(void) {
    load_database();
    return database.size;
}

void file_database_cleanup(void) {
    if (database.offsets) free(database.offsets);
    if (database.entries) free(database.entries);
    memset(&database, 0, sizeof(database));
}

static const FileIdentification* find_unsorted(uint32_t crc32) {
    size_t index;
    for (index = 0; index < database.size; ++index) {
        if (database.entries[index].crc32 == crc32) return &database.entries[index];
    }
    return NULL;
}

typedef struct
{
    const char* name;
    const char* description;
} FileDescription;

/* Concise summaries based on the AmigaOS command reference and library
 * AutoDocs at developer.amigaos3.net. */
static const FileDescription known_descriptions[] = {
  {"AntiClick", "Suppresses the periodic clicking of empty Amiga floppy drives."},
  {"arp.library", "Provides AmigaDOS Replacement Project path, requester, and command-line support routines."},
  {"CDTVpatch", "Applies system compatibility patches required by CDTV hardware and software."},
  {"decrunch.library", "Provides shared decompression routines for crunched files and executables."},
  {"DJMount", "Mounts Amiga hard-disk partitions hosted by an A1060 Sidecar or Bridgeboard."},
  {"DPFormat", "Formats an Amiga partition hosted on an A1060 Sidecar or Bridgeboard hard disk."},
  {"drive definitions", "Stores hard-disk geometry definitions used by the installation tools."},
  {"explode.library", "Provides the Explode data-decompression algorithm to applications."},
  {"input.prefs", "Stores saved mouse speed, key-repeat, and keyboard input preferences."},
  {"IP", "Applies the early Workbench input-preferences settings during startup."},
  {"jdisk.device", "Provides Amiga access to hard-disk partitions managed by Janus Bridgeboard software."},
  {"keyboard", "Stores the selected keyboard layout preference."},
  {"locale.prefs", "Stores saved language, country, time-zone, and locale preferences."},
  {"MSDOSFileSystem", "Provides AmigaDOS access to FAT-formatted MS-DOS disks."},
  {"muchmore", "Displays text files in a scrollable screen-oriented viewer."},
  {"NClick", "Suppresses the periodic clicking of empty Amiga floppy drives."},
  {"net", "Starts or mounts the NET: filesystem used for a ParNet connection."},
  {"NETPNET-HANDLER", "Implements remote filesystem access over a ParNet parallel-port link."},
  {"NETPNET-SERVER", "Serves local AmigaDOS devices to another Amiga over ParNet."},
  {"Overscan.pre", "Contains a reusable preset for display overscan boundaries."},
  {"overscan.prefs", "Stores saved text and graphics overscan boundaries for display modes."},
  {"palette.ilbm", "Stores the saved Workbench screen palette as an ILBM image."},
  {"PARNET.DEVICE", "Transfers ParNet network packets through the Amiga parallel port."},
  {"Pointer.prefs", "Stores the saved Workbench mouse-pointer image and hotspot."},
  {"PowerData.prefs", "Stores saved preferences for the PowerData application."},
  {"powerpacker.library", "Decompresses files packed with PowerPacker for applications such as PPMore."},
  {"ppmore", "Displays plain or PowerPacker-compressed text files in a scrollable viewer."},
  {"Prefs-handler", "Provides filesystem-style access to Workbench preference data."},
  {"Prep", "Prepares and configures a hard disk for an Amiga 3000 installation."},
  {"printer.prefs", "Stores the selected printer driver, port, paper, pitch, and spacing settings."},
  {"printergfx.prefs", "Stores saved scaling, dithering, density, and color settings for graphics printing."},
  {"printerps.prefs", "Stores saved PostScript printer and output options."},
  {"req.library", "Provides the third-party Req file and message requester interface."},
  {"reqtools.library", "Provides configurable file, font, screen-mode, and message requesters."},
  {"runback", "Starts a command as a detached background process."},
  {"screenfont.prefs", "Stores the font selected for text on application screens."},
  {"screenmode.prefs", "Stores the selected Workbench display mode, dimensions, and color depth."},
  {"serial.prefs", "Stores saved baud rate, framing, handshaking, and serial-buffer settings."},
  {"SetCPU", "Configures processor caches, MMU options, and compatibility settings."},
  {"sound.prefs", "Stores the selected display-beep sound and its playback settings."},
  {"sound1.prefs", "Stores an alternate saved display-beep sound configuration."},
  {"static.device", "Provides a fixed memory-backed block device for persistent in-session storage."},
  {"TDPatch13", "Applies Workbench 1.3 compatibility fixes to trackdisk.device behavior."},
  {"Terminal", "Provides a serial terminal emulator for communicating with remote systems."},
  {"Update1.3", "Installs or updates the Amiga 3000 Workbench 1.3 compatibility environment."},
  {"wb.pat", "Stores the saved Workbench backdrop pattern."},
  {"WBConfig", "Configures Workbench display and interaction options."},
  {"wbfont.prefs", "Stores the font selected for Workbench icon labels."},
  {"win.pat", "Stores the saved Workbench window backdrop pattern."},
  {"workbench.library", "Provides the Workbench API for icons, AppWindows, AppIcons, and AppMenus."},
  {"AddMonitor", "Adds display monitor drivers to the system display database."},
  {"Aux-Handler", "Implements the AUX: serial console used to run a Shell through a serial terminal."},
  {"BindMonitor", "Binds monitor driver modes and their names into the system display database."},
  {"BRU", "Creates, verifies, and restores full or incremental filesystem backups."},
  {"CDFileSystem", "Provides access to ISO 9660 filesystems on CD-ROM media."},
  {"Check2090", "Detects whether a Commodore A2090 hard-disk controller is installed."},
  {"clipboard.device", "Manages IFF clipboard data used for cut-and-paste operations."},
  {"ClockPtr", "Turns the Workbench pointer into a digital clock, timer, or date display."},
  {"Colors", "Displays and changes the color registers of an Intuition screen."},
  {"CopyPrefs", "Copies DEVS:system-configuration to the Workbench boot disk in DF0:."},
  {"CrossDOSFileSystem", "Provides AmigaDOS access to FAT-formatted PC disks through CrossDOS."},
  {"Disk-Validator", "Validates a writable Amiga filesystem and repairs its free-block bitmap."},
  {"ExtractKickstart", "Extracts a Kickstart ROM image for use as an Amiga 3000 soft-kick file."},
  {"FastFileSystem", "Implements the Amiga Fast File System used by mounted disk volumes."},
  {"Fed", "Creates and edits Amiga bitmap fonts and their character glyphs."},
  {"FreeMap", "Displays a graphical map of free and allocated chip memory."},
  {"GuessBootDev", "Determines the current boot device for the Workbench installation scripts."},
  {"IconPos", "Changes the stored Workbench position of an icon."},
  {"IHelp", "Provides keyboard shortcuts for operating Intuition windows and gadgets."},
  {"KeyToy", "Displays keyboard key positions and the key codes they generate."},
  {"KeyToy2000", "Displays the Amiga 2000 keyboard layout and generated key codes."},
  {"MagTape", "Reads, writes, and controls magnetic-tape units through an Amiga device driver."},
  {"MakeFiles", "Builds Amiga 3000 soft-kick files from a SuperKickstart disk image."},
  {"mfm.device", "Provides low-level MFM disk access used by CrossDOS for PC-formatted media."},
  {"narrator.device", "Converts phonemes into synthesized Amiga speech audio."},
  {"Newcon-Handler", "Implements NEWCON: Shell windows with command-line editing and history."},
  {"parallel.device", "Provides input and output through the Amiga parallel port."},
  {"Pipe-Handler", "Provides buffered PIPE: streams for transferring data between programs."},
  {"PM", "Graphs processor activity and memory use as a real-time performance monitor."},
  {"port-handler", "Implements the SER:, PAR:, and PRT: AmigaDOS stream interfaces."},
  {"printer.device", "Translates device-independent printer commands through the selected printer driver."},
  {"Prod_Prep", "Partitions, formats, verifies, and prepares hard disks non-interactively from a script."},
  {"queue-handler", "Implements the buffered streams used by AmigaDOS Shell pipelines."},
  {"Ram-Handler", "Implements the volatile RAM: filesystem whose contents are lost on reset."},
  {"ramdrive.device", "Implements the recoverable RAD: RAM disk that can survive a warm reset."},
  {"ReselectOff", "Disables SCSI target disconnect and reselection on supported controllers."},
  {"ReselectOn", "Enables SCSI target disconnect and reselection on supported controllers."},
  {"serial.device", "Provides asynchronous input and output through the Amiga serial port."},
  {"Shell-Seg", "Contains the loadable AmigaDOS Shell code shared by Shell processes."},
  {"Speak-Handler", "Implements SPEAK: output that reads text through the speech synthesizer."},
  {"Update2.x", "Guides installation of a Workbench 2.x update onto a hard disk."},
  {"UpdateWBFiles", "Copies the required Workbench files from installation media to a hard disk."},
  {"68040.library", "Installs operating-system support and patches for Motorola 68040 CPUs."},
  {"amigaguide.library", "Displays and controls AmigaGuide hypertext and context-sensitive help."},
  {"asl.library", "Provides standard file, font, and screen-mode requesters."},
  {"bullet.library", "Provides the CompuGraphic Intellifont outline-font engine."},
  {"commodities.library", "Provides broker, message, and filter functions for Commodities Exchange programs."},
  {"datatypes.library", "Provides object-oriented access to files through installed DataTypes."},
  {"diskfont.library", "Finds and loads bitmap and outline fonts from disk."},
  {"icon.library", "Loads, saves, creates, and manipulates Workbench icon DiskObjects."},
  {"iffparse.library", "Parses and writes generic IFF chunk structures."},
  {"info.library", "Provides support routines used by the Workbench Info tool."},
  {"locale.library", "Provides locale-aware formatting, catalogs, and language support."},
  {"lowlevel.library", "Provides low-level game-oriented input, timer, and system-control functions."},
  {"mathieeedoubbas.library", "Provides basic double-precision IEEE arithmetic operations."},
  {"mathieeedoubtrans.library", "Provides double-precision IEEE transcendental math functions."},
  {"mathieeesingtrans.library", "Provides single-precision IEEE transcendental math functions."},
  {"mathtrans.library", "Provides transcendental math functions for Fast Floating Point values."},
  {"nonvolatile.library", "Manages application data stored in nonvolatile memory."},
  {"realtime.library", "Synchronizes real-time multimedia events such as music and animation."},
  {"rexxsupport.library", "Adds file, list, string, and system utility functions to ARexx."},
  {"rexxsyslib.library", "Implements the core ARexx interpreter and message interface."},
  {"translator.library", "Converts English text into phonemes for the speech synthesizer."},
  {"version.library", "Contains the current Workbench software version and revision information."},
  {"AddBuffers", "Adds cache buffers to a filesystem device."},
  {"AddDataTypes", "Builds the system list of available datatypes."},
  {"Ask", "Gets a yes-or-no answer during script execution."},
  {"Assign", "Creates, removes, or lists logical device assignments."},
  {"Avail", "Reports installed and available system memory."},
  {"BindDrivers", "Binds expansion-device drivers to detected hardware."},
  {"Break", "Sends Ctrl-C through Ctrl-F attention signals to a process."},
  {"CD", "Changes or displays the current directory."},
  {"ChangeTaskPri", "Changes the priority of the current process."},
  {"ConClip", "Provides clipboard support for console windows."},
  {"Copy", "Copies files and directories."},
  {"CPU", "Reports or changes processor cache and compatibility settings."},
  {"Date", "Displays or sets the system date and time."},
  {"Delete", "Deletes files and directories."},
  {"Dir", "Lists directory contents."},
  {"DiskChange", "Notifies the system that removable media has changed."},
  {"DiskCopy", "Copies an entire floppy disk."},
  {"DiskDoctor", "Attempts to diagnose and repair damaged filesystems."},
  {"Echo", "Writes text or script variables to the output."},
  {"Ed", "Edits text files with the standard screen editor."},
  {"Edit", "Edits text files with the line-oriented editor."},
  {"Else", "Selects the alternative branch of a script IF block."},
  {"EndCLI", "Closes the current CLI process."},
  {"Eval", "Evaluates an integer arithmetic expression."},
  {"Execute", "Executes an AmigaDOS script file."},
  {"FailAt", "Sets the script return-code failure threshold."},
  {"Fault", "Explains one or more AmigaDOS error codes."},
  {"FF", "Advances a printer to the next page."},
  {"FileNote", "Sets or clears a filesystem comment."},
  {"FindResident", "Locates a resident module by name."},
  {"Format", "Initializes and names a filesystem volume."},
  {"GetEnv", "Reads a local or global environment variable."},
  {"IconX", "Runs a script from its Workbench project icon."},
  {"If", "Starts a conditional block in an AmigaDOS script."},
  {"Info", "Reports mounted volumes and their free space."},
  {"Install", "Installs or removes a boot block on a floppy."},
  {"IPrefs", "Applies Workbench preference settings during startup."},
  {"Join", "Concatenates files into one output file."},
  {"Lab", "Defines a label used by Skip in a script."},
  {"List", "Lists detailed information about files and directories."},
  {"LoadResource", "Loads a named system resource into memory."},
  {"LoadWB", "Starts the Workbench graphical desktop."},
  {"Lock", "Controls write protection of a filesystem volume."},
  {"MakeDir", "Creates one or more directories."},
  {"MakeLink", "Creates a hard or soft filesystem link."},
  {"Mount", "Mounts a device using a DOSDriver description."},
  {"NewCLI", "Opens a new command-line window."},
  {"NewShell", "Opens a new Shell window."},
  {"Path", "Displays or changes the Shell command search path."},
  {"Prompt", "Changes the Shell prompt string."},
  {"Protect", "Displays or changes filesystem protection flags."},
  {"Quit", "Exits a script with an optional return code."},
  {"Reboot", "Restarts the computer."},
  {"Relabel", "Changes a filesystem volume name."},
  {"RemRAD", "Removes the recoverable RAM disk device."},
  {"Rename", "Renames or moves a file or directory."},
  {"RequestChoice", "Displays a requester with user-defined choices."},
  {"RequestFile", "Displays an ASL file requester for scripts."},
  {"Resident", "Loads, removes, or lists resident commands."},
  {"Run", "Starts a command as a background process."},
  {"Search", "Searches files for matching text."},
  {"SetClock", "Transfers time between the system and hardware clock."},
  {"SetDate", "Changes the date of files or directories."},
  {"SetEnv", "Creates or removes environment variables."},
  {"SetFont", "Changes the default console font."},
  {"SetKeyboard", "Selects the keyboard layout."},
  {"SetMap", "Selects a keyboard map."},
  {"SetPatch", "Applies ROM updates and initializes system components."},
  {"Skip", "Jumps to a Lab label in an AmigaDOS script."},
  {"Sort", "Sorts lines from a text file."},
  {"Stack", "Displays or changes the Shell stack size."},
  {"Status", "Lists Shell processes or changes their status."},
  {"Type", "Displays the contents of a file."},
  {"Version", "Reports versions of system components or files."},
  {"Wait", "Waits for a duration or until a specified time."},
  {"Which", "Locates the command that the Shell would execute."},
  {"Why", "Explains why the preceding command failed."},
  {"CLI", "Opens an AmigaDOS command-line interface."},
  {"FastMemFirst", "Places fast memory before chip memory in the allocation list."},
  {"FixFonts", "Repairs font directory metadata."},
  {"Fountain", "Creates and manages outline fonts."},
  {"GraphicDump", "Prints the current screen as a graphics dump."},
  {"IconEd", "Edits Workbench icons."},
  {"IconEdit", "Edits Workbench icons."},
  {"Initialize", "Initializes a disk volume."},
  {"InitPrinter", "Initializes the configured printer driver."},
  {"Intellifont", "Installs and configures outline fonts."},
  {"MergeMem", "Merges adjacent compatible memory regions."},
  {"NoFastMem", "Disables use of fast memory for compatibility."},
  {"RexxMast", "Starts the ARexx message broker."},
  {"Say", "Speaks text using the speech synthesizer."},
  {"SlowMemLast", "Moves slow expansion memory later in the allocation list."},
  {"Calculator", "Provides a graphical calculator."},
  {"Clock", "Displays a graphical clock."},
  {"CMD", "Redirects printer output to a file or command."},
  {"Display", "Displays supported picture files."},
  {"Exchange", "Controls running Commodities programs."},
  {"InstallPrinter", "Installs a printer driver."},
  {"More", "Displays text files one screen at a time."},
  {"MultiView", "Views files through the AmigaOS datatype system."},
  {"Notepad", "Edits plain text files."},
  {"PrintFiles", "Prints one or more files."},
  {"AutoPoint", "Activates the window under the mouse pointer."},
  {"Blanker", "Blanks the display after a period of inactivity."},
  {"ClickToFront", "Brings a window to front after double-clicking it."},
  {"CrossDOS", "Configures access to PC-formatted disks."},
  {"Enforcer", "Detects illegal memory accesses during debugging."},
  {"FKey", "Assigns commands to function keys."},
  {"HDBackup", "Backs up and restores hard-disk data."},
  {"HDToolbox", "Partitions and configures hard disks."},
  {"IconMerge", "Combines imagery and metadata from Workbench icons."},
  {"KeyShow", "Displays keyboard input and key mappings."},
  {"Lacer", "Toggles interlaced display behavior."},
  {"MEmacs", "Edits text using the MicroEMACS editor."},
  {"MicroEmacs", "Edits text using the MicroEMACS editor."},
  {"MouseBlanker", "Hides the mouse pointer while it is idle."},
  {"NoCapsLock", "Disables Caps Lock behavior."},
  {"PerfMon", "Displays system performance information."},
  {"PrepCard", "Prepares a PCMCIA memory card for use."},
  {"ShowConfig", "Reports detected hardware configuration."},
  {"Font", "Configures Workbench fonts."},
  {"IControl", "Configures Workbench interaction and display behavior."},
  {"Input", "Configures keyboard and mouse input."},
  {"Locale", "Configures language, country, and regional settings."},
  {"Overscan", "Configures display overscan boundaries."},
  {"Palette", "Configures Workbench screen colors."},
  {"Pointer", "Configures the Workbench mouse pointer."},
  {"Preferences", "Configures Workbench system preferences."},
  {"Printer", "Configures the printer driver and port."},
  {"PrinterGfx", "Configures graphics printing options."},
  {"PrinterPS", "Configures PostScript printing options."},
  {"ScreenMode", "Selects the Workbench display mode."},
  {"Serial", "Configures the serial port."},
  {"Sound", "Configures system alert sounds."},
  {"Time", "Sets the system date and time."},
  {"WBPattern", "Configures Workbench backdrop patterns."}};

static const char* lookup_description(const char* name) {
    size_t index;
    for (index = 0; index < sizeof(known_descriptions) / sizeof(known_descriptions[0]); ++index) {
        if (strcmpi(name, known_descriptions[index].name) == 0) {
            return known_descriptions[index].description;
        }
    }
    return NULL;
}

static void default_description(const char* name, const char* path,
                                char* description, size_t description_size) {
    const char* known = lookup_description(name);
    size_t      name_length = strlen(name);
    if (known) {
        copy_string(description, description_size, known);
    } else if (name_length > 5 && strcmpi(name + name_length - 5, ".info") == 0) {
        snprintf(description, description_size, "Workbench icon metadata for %.*s.",
                 (int)(name_length - 5), name);
    } else if (strncmp(path, "C/", 2) == 0 || strncmp(path, "c/", 2) == 0) {
        copy_string(description, description_size, "AmigaDOS command.");
    } else if (strncmp(path, "System/", 7) == 0 || strncmp(path, "system/", 7) == 0) {
        copy_string(description, description_size, "AmigaOS system utility.");
    } else if (strncmp(path, "Utilities/", 10) == 0 || strncmp(path, "utilities/", 10) == 0) {
        copy_string(description, description_size, "AmigaOS utility.");
    } else if (strncmp(path, "L/", 2) == 0 || strncmp(path, "l/", 2) == 0) {
        copy_string(description, description_size, "AmigaDOS handler or filesystem component.");
    } else if (strncmp(path, "Devs/", 5) == 0 || strncmp(path, "devs/", 5) == 0) {
        copy_string(description, description_size, "AmigaOS device driver.");
    } else if (strncmp(path, "Libs/", 5) == 0 || strncmp(path, "libs/", 5) == 0) {
        copy_string(description, description_size, "AmigaOS shared library.");
    } else {
        copy_string(description, description_size, "AmigaOS system file.");
    }
}

typedef struct
{
    const ADF_File*        adf;
    FileDatabaseAddResult* result;
    int                    failed;
} AddContext;

static int add_file(const ADF_File* adf, const DirectoryEntry* entry,
                    const mem_buffer_t* data, size_t match_index,
                    size_t match_count, void* context_value) {
    AddContext*        context = (AddContext*)context_value;
    FileIdentification item = {0};
    const char*        source;
    const char*        slash;

    (void)adf;
    (void)match_index;
    (void)match_count;
    if (is_excluded_file(entry->filename, entry->path)) return FN_OK;
    ++context->result->matched;
    item.crc32 = calculate_crc32(*data);
    if (find_unsorted(item.crc32)) {
        ++context->result->duplicates;
        return FN_OK;
    }
    slash = strrchr(entry->path, '/');
    copy_string(item.name, sizeof(item.name), slash ? slash + 1 : entry->path);
    copy_string(item.path, sizeof(item.path), entry->path);
    source = strrchr(context->adf->filename, '\\');
    if (!source) source = strrchr(context->adf->filename, '/');
    copy_string(item.source, sizeof(item.source), source ? source + 1 : context->adf->filename);
    default_description(item.name, item.path, item.description, sizeof(item.description));
    if (!append_entry(&item)) {
        context->failed = 1;
        return FN_FAIL;
    }
    ++context->result->added;
    return FN_OK;
}

int file_database_add_from_adf(const ADF_File* adf, const char* path_pattern,
                               FileDatabaseAddResult* result) {
    AddContext context;
    size_t     matched = 0;
    int        status;

    if (!adf || !path_pattern || !result) return FN_FAIL;
    memset(result, 0, sizeof(*result));
    load_database();
    context.adf = adf;
    context.result = result;
    context.failed = 0;
    status = adf_for_each_matching_file(adf, path_pattern, add_file, &context,
                                        &matched);
    if (context.failed) return FN_FAIL;
    result->read_errors = status != FN_OK;
    if (status != FN_OK && result->matched == 0) return FN_FAIL;
    return FN_OK;
}

static int add_unique_string(const char** values, size_t* count,
                             const char* value) {
    size_t index;
    for (index = 0; index < *count; ++index) {
        if (strcmp(values[index], value) == 0) return 1;
    }
    values[(*count)++] = value;
    return 1;
}

static int compare_string_pointers(const void* left, const void* right) {
    const char* a = *(const char* const*)left;
    const char* b = *(const char* const*)right;
    int         result = strcmpi(a, b);
    return result ? result : strcmp(a, b);
}

static int compare_entry_names(const void* left, const void* right) {
    const FileIdentification* a = *(const FileIdentification* const*)left;
    const FileIdentification* b = *(const FileIdentification* const*)right;
    int                       result = strcmpi(a->name, b->name);
    if (!result) result = strcmp(a->name, b->name);
    if (!result) result = strcmpi(a->path, b->path);
    if (!result) result = strcmp(a->path, b->path);
    if (!result && a->crc32 < b->crc32) result = -1;
    if (!result && a->crc32 > b->crc32) result = 1;
    return result;
}

static size_t string_id(const char* const* values, size_t count,
                        const char* value) {
    size_t index;
    for (index = 0; index < count; ++index) {
        if (strcmp(values[index], value) == 0) return index + 1;
    }
    return 0;
}

int file_database_save(const char* new_path) {
    char                 path[_MAX_PATH];
    FILE*                file;
    size_t               index;
    size_t               source_count = 0;
    size_t               description_count = 0;
    const char**         sources;
    const char**         descriptions;
    FileIdentification** entries_by_name;

    load_database();
    if (!database.indexed && !build_index()) return FN_FAIL;
    sources = (const char**)malloc(database.size * sizeof(const char*));
    descriptions = (const char**)malloc(database.size * sizeof(const char*));
    entries_by_name = (FileIdentification**)malloc(
        database.size * sizeof(FileIdentification*));
    if (database.size && (!sources || !descriptions || !entries_by_name)) {
        if (entries_by_name) free(entries_by_name);
        if (descriptions) free(descriptions);
        if (sources) free(sources);
        return FN_FAIL;
    }
    for (index = 0; index < database.size; ++index) {
        FileIdentification* item = &database.entries[index];
        if (strcmp(item->description, "AmigaDOS command.") == 0 ||
            strcmp(item->description, "AmigaOS system utility.") == 0 ||
            strcmp(item->description, "AmigaOS utility.") == 0 ||
            strcmp(item->description, "AmigaDOS handler or filesystem component.") == 0 ||
            strcmp(item->description, "AmigaOS device driver.") == 0 ||
            strcmp(item->description, "AmigaOS shared library.") == 0 ||
            strcmp(item->description, "AmigaOS system file.") == 0) {
            default_description(item->name, item->path, item->description,
                                sizeof(item->description));
        }
        add_unique_string(sources, &source_count, item->source);
        add_unique_string(descriptions, &description_count, item->description);
        entries_by_name[index] = item;
    }
    qsort(sources, source_count, sizeof(const char*), compare_string_pointers);
    qsort(descriptions, description_count, sizeof(const char*),
          compare_string_pointers);
    qsort(entries_by_name, database.size, sizeof(FileIdentification*),
          compare_entry_names);
    if (new_path) {
        file = fopen(new_path, "wbx");
    } else {
        file = join_path(path, sizeof(path), get_exe_directory(), "databases/files.xml", '/')
                   ? fopen(path, "wb") : NULL;
    }
    if (!file) {
        free(entries_by_name);
        free(descriptions);
        free(sources);
        return FN_FAIL;
    }
    fputs(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<KnownFiles description-source=\"https://wiki.amigaos.net/wiki/AmigaOS_Manual%3A_AmigaDOS_Command_Reference\" library-description-source=\"https://developer.amigaos3.net/autodocs/\">\n",
        file);
    fputs("  <Sources>\n", file);
    for (index = 0; index < source_count; ++index) {
        fprintf(file, "    <Disk id=\"%lu\" name=\"", (unsigned long)(index + 1));
        xml_write_escaped(file, sources[index]);
        fputs("\" />\n", file);
    }
    fputs("  </Sources>\n  <Descriptions>\n", file);
    for (index = 0; index < description_count; ++index) {
        fprintf(file, "    <Text id=\"%lu\" value=\"", (unsigned long)(index + 1));
        xml_write_escaped(file, descriptions[index]);
        fputs("\" />\n", file);
    }
    fputs("  </Descriptions>\n  <Entries>\n", file);
    for (index = 0; index < database.size; ++index) {
        FileIdentification* item = entries_by_name[index];
        fprintf(file, "    <File crc32=\"%08lx\" path=\"",
                (unsigned long)item->crc32);
        xml_write_escaped(file, item->path);
        fprintf(file, "\" source=\"%lu\" description=\"%lu\" />\n",
                (unsigned long)string_id(sources, source_count, item->source),
                (unsigned long)string_id(descriptions, description_count,
                                         item->description));
    }
    fputs("  </Entries>\n</KnownFiles>\n", file);
    free(entries_by_name);
    free(descriptions);
    free(sources);
    int failed = ferror(file);
    if (fclose(file) != 0 || failed) {
        if (new_path) remove(new_path);
        return FN_FAIL;
    }
    return FN_OK;
}
