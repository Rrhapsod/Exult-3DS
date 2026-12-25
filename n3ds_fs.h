/*
 *  n3ds_fs.h - File reading and writing for the Nintendo 3DS port.
 *
 *  Copyright (C) 2026  The Exult Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */

#ifndef N3DS_FS_H
#define N3DS_FS_H

#ifdef __3DS__

#	include <cstdio>
#	include <ios>
#	include <istream>
#	include <memory>
#	include <ostream>
#	include <string>
#	include <vector>

// Reads the whole file into memory and returns a seekable stream over it
// (nullptr if the file cannot be read). The file handle is closed at once.
std::unique_ptr<std::istream> n3ds_open_in(const char* name, std::ios_base::openmode mode);

// A stream that keeps what is written in memory and writes the file in one go
// when it is closed.
std::unique_ptr<std::ostream> n3ds_open_out(const char* name, std::ios_base::openmode mode);

// The same for the zip code, which works with a FILE and jumps back to fill in
// the header of each entry.
struct N3ds_file {
	std::string       name;
	std::vector<char> data;
	size_t            at = 0;
};

N3ds_file* n3ds_append(const char* name);    // At the end of an existing file.
size_t     fwrite(const void* from, size_t size, size_t count, N3ds_file* f);
int        fseek(N3ds_file* f, long off, int whence);
long       ftell(N3ds_file* f);
int        fclose(N3ds_file* f);

// "gamedat" is kept in memory; this writes it to the card if it changed.
void n3ds_flush_gamedat();

// These know about the files that are kept in memory.
bool n3ds_exists(const char* name);
void n3ds_remove(const char* name);

// Log the number of open file handles and the mounted devices.
void n3ds_fs_report(const char* when);

#endif    // __3DS__
#endif    // N3DS_FS_H
