# FAT Filesystem Tools

A collection of C utilities for parsing and analyzing FAT-style filesystem images.

## Overview
This project focuses on low-level filesystem concepts such as disk image parsing,
directory entries, and file metadata extraction.

## Features
- Parse FAT filesystem headers
- Read and interpret directory entries
- Extract file metadata from disk images

## Technologies
- C
- Linux
- File I/O

# FAT File System Running Instructions

A set of command-line utilities in C for reading and writing a custom FAT-based file system image: `diskinfo`, `disklist`, `diskget`, and `diskput`.

## Requirements

- GCC
- C11-compatible compiler

## Build

Build all four utilities:

```bash
make
```

Or build a single utility on its own:

```bash
make diskinfo
make disklist
make diskget
make diskput
```

## Clean

Remove all compiled binaries and object files:

```bash
make clean
```

## Usage

**diskinfo** — print superblock and FAT allocation info for a disk image
```bash
./diskinfo <disk_image>
```

**disklist** — list contents of the root directory, or a specific path
```bash
./disklist <disk_image>
./disklist <disk_image> <path>
```

**diskget** — copy a file out of the disk image to the host filesystem
```bash
./diskget <disk_image> <path_on_image> <output_file>
```

**diskput** — copy a file from the host filesystem into the disk image
```bash
./diskput <disk_image> <source_file> <dest_path_on_image>
```

## Example

```bash
make
./diskinfo myfs.img
./disklist myfs.img /docs
./diskget myfs.img /docs/notes.txt notes.txt
./diskput myfs.img notes.txt /docs/backup/notes.txt
```

## Notes

- `diskput` automatically creates any missing intermediate directories along the destination path.
- `disklist` with no path argument (or `/`) lists the root directory.


