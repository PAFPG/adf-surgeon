#ifndef ARCHIVE_PROCESSOR_H
#define ARCHIVE_PROCESSOR_H

#include <stdint.h>
#include <stddef.h>

#include "../entities/mem_buffer.h"
#include "../commands/command.h"

/**
 * Callback function type for processing extracted files from archives
 *
 * @param filename - Name of the extracted file
 * @param buffer - Borrowed view of the extracted file data
 * @param depth - Current recursion depth (0 = top level)
 */
typedef void (*ExtractedFileCallback)(void* context, const char* file_path, const char* file_name,
                                      const mem_buffer_t* buffer, int depth);
typedef ArchiveFileExtractionMode (*ArchiveFileExtractionModeCallback)(char* filePath, char* fileName, size_t fileSize);

/**
 * Process an archive from a memory buffer
 *
 * @param archive_data - Archive data in memory
 * @param archive_name - Name/description of the archive (for logging)
 * @param ext_callback - Callback function to process extracted files (can be NULL)
 * @param depth - Starting recursion depth (usually 0)
 * @return 0 on success, -1 on error
 */
int ProcessArchiveBuffer(const char* archive_path, const char* archive_name, const mem_buffer_t* archive_data, ExtractedFileCallback ext_callback, void* callback_context, ArchiveFileExtractionModeCallback get_extraction_mode, CommandStats* command_stats, int depth);

/* Probe an archive buffer without reporting a normal "not an archive" result. */
int ProcessArchiveBufferProbe(const char* archive_path, const char* archive_name, const mem_buffer_t* archive_data, ExtractedFileCallback ext_callback, void* callback_context, ArchiveFileExtractionModeCallback get_extraction_mode, CommandStats* command_stats, int depth);

/**
 * Process an archive from a file path
 * Streams large files and buffers smaller files before processing.
 *
 * @param file_path - Path to the archive file
 * @param ext_callback - Callback function to process extracted files (can be NULL)
 * @param command_stats - Pointer to CommandStats structure for tracking statistics
 * @param depth - Starting recursion depth (usually 0)
 * @return 0 on success, -1 on error
 */
int ProcessArchiveFile(const char* archive_path, ExtractedFileCallback ext_callback, void* callback_context, ArchiveFileExtractionModeCallback get_extraction_mode, CommandStats* command_stats, int depth);

/* Initialize the built-in 7-Zip handlers and external format plugins. */
int Archive7z_Initialize(void);

/* Return whether a 7-Zip handler advertises the given extension. */
int Archive7z_IsExtensionSupported(const char* extension);

/* Return whether a 7-Zip handler should be opened as an archive/container. */
int Archive7z_IsArchiveExtension(const char* extension);

/* Add advertised 7-Zip/plugin extensions to a filesystem filter. */
void Archive7z_AppendSupportedExtensions(string_vector_t* extensions);

/* Print the registered 7-Zip and plug-in format handlers. */
int Archive7z_PrintDiagnostics(void);

/**
 * Cleanup function for the library
 */
extern void cleanup_library(void);

#endif  // ARCHIVE_PROCESSOR_H
