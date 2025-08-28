# OnlyFiles – A Simple Filesystem in C

This project implements a simplified block-based filesystem in C, fully contained within a single disk-image file (10MB).  
The goal is to gain hands-on experience with core concepts of operating systems, low-level I/O, and filesystem design.

## Features
- Format, mount and unmount a virtual disk
- Create, delete, read, and write files
- Block-based allocation with superblock, bitmap, inodes, and data blocks
- Error handling for invalid operations and insufficient space

## Technical Details
- Implemented in C, compiled with GCC (C17 standard)
- No dynamic memory allocation (malloc/calloc) – static structures only
- Works on Ubuntu 24.04 with x86_64
- Uses system calls: `open`, `read`, `write`, `lseek`, `close`

## Disk Layout
- **Superblock** – global filesystem metadata  
- **Block Bitmap** – free/used block tracking  
- **Inode Table** – file metadata (name, size, pointers)  
- **Data Blocks** – file contents  

## How to Run
```bash
# Compile
./build.sh

# Run
./run.sh
```

## Example
```c
fs_format("disk.img");
fs_mount("disk.img");
fs_create("file1.txt");
fs_write("file1.txt", "Hello World!", 12);
char buffer[20];
fs_read("file1.txt", buffer, 20);
printf("%s\n", buffer); // Output: Hello World!
fs_unmount();
```

## Learning Outcomes
- Low-level file I/O and block management
- Inode-based filesystem structures
- System-level programming in C
