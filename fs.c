#include "fs.h"
#include <stdlib.h>
#include <errno.h>


static int image_file = -1;  // the disk image - integer file descriptor
static superblock sb;  // superblock saved in memory    
static char block_bitmap[BLOCK_SIZE];
static char inode_table_buffer[8*BLOCK_SIZE];  // inode table (8 blocks)      
static inode* inode_table = (inode*) inode_table_buffer;  // pointer to the inode table in memory


// my helper function - read a block from disk
static int read_block(int block_num, void* buffer) {
    if ((image_file < 0) || (block_num < 0) || block_num >= MAX_BLOCKS) {
        return -1;
    }
    
    off_t offset = (off_t) block_num*BLOCK_SIZE;
    if  (lseek(image_file, offset, SEEK_SET) !=offset) {
        return -1;
    }
    
    if (read(image_file, buffer, BLOCK_SIZE) !=BLOCK_SIZE) {
        return -1;
    }
    
    return 0;
}

// my helper function - write a block to disk
static int write_block(int block_num, const void* buffer) {
    if ((image_file < 0) || (block_num < 0) || block_num >= MAX_BLOCKS) {
        return -1;
    }
    
    off_t offset = (off_t) block_num*BLOCK_SIZE;

    if  (lseek(image_file, offset, SEEK_SET) !=offset) {
        return -1;
    }
    
    if (write(image_file, buffer, BLOCK_SIZE) !=BLOCK_SIZE) {
        return -1;
    }
    
    return 0;
}




// Find an inode by filename
static inode* find_inode(const char* filename) {
    if (!filename) {
        return NULL;
    }
    for (int i = 0; i < MAX_FILES; i++) {
        // look for a used inode with the same fileename as the input
        if (inode_table[i].used &&  strcmp(inode_table[i].name,filename) == 0) {
            return &(inode_table[i]);
        }
    }
    return NULL;
}

// Find a free inode
static inode* find_free_inode() {
    for (int i = 0; i < MAX_FILES; i++) {
        // return the first inode that isn't used
        if (!inode_table[i].used) {
            return &(inode_table[i]);
        }
    }
    return NULL;
}

// Find a free block
static int find_free_block() {
    for (int i = 10; i < MAX_BLOCKS; i++) {  // start from 10 - this is the first data blovk
        if (block_bitmap[i] == 0) {
            return i;
        }
    }
    return -1;
}

// Mark a block as used
void mark_block_used(int block_num) {
    if ((block_num < 0) || (block_num >= MAX_BLOCKS)) {
        return;
    }
    block_bitmap[block_num] = 1;
    sb.free_blocks--;
}

// Mark a block as free
void mark_block_free(int block_num) {
    if ((block_num < 10) || (block_num >= MAX_BLOCKS)) {  // the first 10 blocks are metadata only
        return;
    }
    block_bitmap[block_num] = 0;
    sb.free_blocks++;
}


// Read an inode from disk
void read_inode(int inode_num, inode* target) {
    if (!target || (inode_num < 0) || (inode_num >= MAX_FILES)) {
        // the inode number is invalid, or the output is NULL
        return;
    }
    
    int inodes_per_block = BLOCK_SIZE/sizeof(inode);
    int block_num = 2 + (inode_num/inodes_per_block);  // add 2 for the first 2 blocks - superblock and bitmpa
    int offset = (inode_num%inodes_per_block) * sizeof(inode);
    
    // read the block containing the inode
    char block_buffer[BLOCK_SIZE];
    if (read_block(block_num, block_buffer) == 0) {
        memcpy(target, block_buffer + offset, sizeof(inode));
    }
}

// Write an inode to disk
void write_inode(int inode_num, const inode* source) {
    if (!source || (inode_num < 0) || (inode_num >= MAX_FILES)) {
        // the inode number is invalid, or the source is NULL
        return;
    }
    
    int inodes_per_block = BLOCK_SIZE/sizeof(inode);
    int block_num = 2 + (inode_num/inodes_per_block);  // add 2 for the first 2 blocks - superblock and bitmpa
    int offset = (inode_num%inodes_per_block) * sizeof(inode);
    
    
    char block_buffer[BLOCK_SIZE];
    // read the block
    if (read_block(block_num, block_buffer) == 0) {
        // modify the buffer and write back from the buffer to the memory
        memcpy(block_buffer + offset, source, sizeof(inode));
        write_block(block_num, block_buffer);
    }
    
    // update the "in memory" inode table too
    memcpy(&inode_table[inode_num], source, sizeof(inode));
}


// my helper function - allocate a block
static int allocate_block() {
    int block_num = find_free_block();
    if (block_num != -1) {
        mark_block_used(block_num);
    }
    return block_num;
}


// my helper function - sync (flush) the filesystem metadata to disk
static int sync_metadata() {
    // write the superblcok
    char sb_buffer[BLOCK_SIZE];
    for (int i = 0; i < BLOCK_SIZE; i++) {
        sb_buffer[i] = 0;
    }
    
    memcpy(sb_buffer, &sb, sizeof(superblock));
    if (write_block(0, sb_buffer) != 0) {
        return -1;
    }
    
    // write the bitmap
    if (write_block(1, block_bitmap) != 0) {
        return -1;
    }
    
    // write the INode table
    for (int i = 2; i < 10; i++) {  // inode numbers are 2 to 9
        if (write_block(i, inode_table_buffer + (i - 2) * BLOCK_SIZE) != 0) {
            return -1;
        }
    }    
    return 0;
}


// API functions from now!!!!!!!!

int fs_format(const char* disk_path) {
    if (!disk_path) {
        return -1;
    }
    
    // create the disk image file
    int fd = open(disk_path, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        return -1;
    }
    
    // initialize the superblock
    superblock init_sb;

    init_sb.total_blocks = MAX_BLOCKS; 
    init_sb.block_size = BLOCK_SIZE;        
    init_sb.free_blocks = MAX_BLOCKS - 10; // the first 10 blocks are metadata only
    init_sb.total_inodes = MAX_FILES;
    init_sb.free_inodes = MAX_FILES;
    
    // write the superblock to block 0
    if (write(fd, &init_sb, sizeof(superblock))!=sizeof(superblock)) {
        close(fd);
        return -1;
    }
    
    // fiil the superblock with zeros
    char zero_buffer[BLOCK_SIZE];
    for (int i = 0; i < BLOCK_SIZE; i++) {
        zero_buffer[i] = 0;
    }

    if (write(fd, zero_buffer, (BLOCK_SIZE - sizeof(superblock))) != (BLOCK_SIZE - sizeof(superblock))) {
        close(fd);
        return -1;
    }
    
    //initialzie the block bitmap
    char bitmap[BLOCK_SIZE];
    for (int i = 0; i < BLOCK_SIZE; i++) {
        bitmap[i] = 0;
    }

    // mark all of the first 10 metadata blocks as used
    for (int i = 0; i < 10; i++) {
        bitmap[i] = 1;
    }
    
    // write the bitmap to block 1
    if (write(fd, bitmap, BLOCK_SIZE) != BLOCK_SIZE) {
        close(fd);
        return -1;
    }
    
    // initialize the Inode table
    for (int i = 0; i<8; i++) {
        if (write(fd, zero_buffer, BLOCK_SIZE) != BLOCK_SIZE) {
            close(fd);
            return -1;
        }
    }
    
    // initialize the data blocks from 10 until the end of the image
    for (int i = 10; i < MAX_BLOCKS; i++) {
        if (write(fd, zero_buffer, BLOCK_SIZE) != BLOCK_SIZE) {
            close(fd);
            return -1;
        }
    }
    
    close(fd);

    return 0;
}

int fs_mount(const char* disk_path) {
    if (!disk_path) {
        return -1;
    }
    
    // open the disk image
    image_file = open(disk_path, O_RDWR);
    if (image_file < 0) {
        return -1;
    }
    
    // read the superblock
    char temp_buffer[BLOCK_SIZE];
    if (read_block(0, temp_buffer) != 0) {
        close(image_file);
        image_file = -1;
        return -1;
    }
    memcpy(&sb, temp_buffer, sizeof(superblock));
    
    // validate the superblock
    if ((sb.total_blocks != MAX_BLOCKS) || (sb.block_size != BLOCK_SIZE) || (sb.total_inodes != MAX_FILES)) {
        close(image_file);
        image_file = -1;
        return -1;
    }
    
    // read the bitmpa      
    if (read_block(1, block_bitmap) != 0) {
        close(image_file);
        image_file = -1;
        return -1;
    }
    
    // read the inode table
    for (int i = 0; i < MAX_FILES; i++) {
        read_inode(i, & inode_table[i]);
    }
    
    return 0;
}

// unmount the filesystem
void fs_unmount() {
    if (image_file < 0) {
        return;
    }

    sync_metadata();
    fsync(image_file);
    close(image_file);
    image_file = -1;
}

// create a new empty file
int fs_create(const char* filename) {
    if (!filename || (strlen(filename) > MAX_FILENAME) || image_file < 0) {
        return -3;
    }
    
    // check if file alrady exist
    if (find_inode(filename) != NULL) {
        return -1;
    }
    
    // find a free inode
    inode* free_inode = find_free_inode();
    if (!free_inode) {
        return -2;
    }
    
    // initialize the INode
    free_inode->used =1;
    strcpy(free_inode->name, filename);
    free_inode->size = 0;
    for (int i = 0; i < MAX_DIRECT_BLOCKS; i++) {
        free_inode->blocks[i] = -1;
    }
    
    // update the superblock
    sb.free_inodes--;
    
    // write the inode to disk
    int inode_num = (free_inode - inode_table);
    write_inode(inode_num, free_inode);
    
    // sync the superblock and bitmap to disk
    if (sync_metadata() != 0) {
        return -3;
    }
    
    return 0;
}

// delete a file from the file-system
int fs_delete(const char* filename) {
    if (!filename || (image_file < 0)) {
        return -2;
    }
    
    // find the inode matching the file's name  
    inode* file_inode = find_inode(filename);
    if (!file_inode) {
        return -1;  // file doesnt exist - error = -1
    }
    
    // free all of the blocks allocated to the file
    for (int i = 0; i < MAX_DIRECT_BLOCKS; i++) {
        if (file_inode->blocks[i] != -1) {
            mark_block_free(file_inode->blocks[i]);
            file_inode->blocks[i] = -1;
        }
    }
    
    // mark the inode as unused
    file_inode->used = 0;
    file_inode->name[0] = '\0';  // this should be the end character oif null terminated string
    file_inode->size = 0;
    
    // update the superblock
    sb.free_inodes++;
    
    // write the INOde to disk
    int inode_num = file_inode - inode_table;
    write_inode(inode_num, file_inode);
    
    // snyc the superblock and bitmap to the image on the disk
    if (sync_metadata() != 0) {
        return -2;
    }
    
    return 0;
}

// list all of the files in the filesystem  
int fs_list(char filenames[][MAX_FILENAME], int max_files) {
    if (!filenames || max_files <= 0 || image_file < 0) {
        return -1;
    }
    
    int count = 0;
    int i = 0;
    while (i < MAX_FILES && count < max_files) {
        if (inode_table[i].used) {
            strcpy(filenames[count], inode_table[i].name);
            count++;
        }
        i++;
    }
    
    return count;
}

// write data to a file
int fs_write(const char* filename, const void* data, int size) {
    if (!filename || !data || (size < 0) ||(image_file < 0)) {
        return -3;
    }
    
    // find the inode matching the file's name
    inode* file_inode = find_inode(filename);
    if (!file_inode) {
        return -1;
    }
    
    // calcluate the number of blocks needed
    int blocks_needed = (size + BLOCK_SIZE - 1) / BLOCK_SIZE;
    if ((blocks_needed > MAX_DIRECT_BLOCKS) || (blocks_needed > sb.free_blocks)) {
        return -2;  // according to question@279 on piazza, this is the required error code
    }   
    
    // free the file'sexisting blocks
    for (int i = 0; i < MAX_DIRECT_BLOCKS; i++) {
        if (file_inode->blocks[i] != -1) {
            mark_block_free(file_inode->blocks[i]);
            file_inode->blocks[i] = -1;
        }
    }
    
    // allocate new blocks for the new file data
    for (int i = 0; i < blocks_needed; i++) {
        int block_num = allocate_block();
        if (block_num == -1) {
            return -3;  // we already checked that there are enough free blocks, so this shouldnt happen - returning -3 for "other error"
        }
        file_inode->blocks[i] = block_num;
    }
    
    // write the data to the file blocks
    const char* data_ptr = (const char*) data;
    int remaining = size;
    int write_size;
    
    for (int i = 0; i < blocks_needed; i++) {
        char block_buffer[BLOCK_SIZE];
        for (int j = 0; j < BLOCK_SIZE; j++) {
            block_buffer[j] = 0;
        }

        // if the remaining bytes to write are more than the block size, write the entire block, else write what's left from it
        if (remaining > BLOCK_SIZE) {
            write_size = BLOCK_SIZE;
        } else {
            write_size = remaining;
        }
        
        memcpy(block_buffer, data_ptr, write_size);
        
        if (write_block(file_inode->blocks[i], block_buffer) != 0) {
            return -3;
        }
        
        data_ptr += write_size;
        remaining -= write_size;
    }
    
    // update the inode size
    file_inode->size = size;
    
    // write the inode to disk
    int inode_num = file_inode - inode_table;
    write_inode(inode_num, file_inode);
    
    // sync the superblock and bitmap to the image on the disk
    if (sync_metadata() != 0) {
        return -3;
    }
    
    return 0;
}

// read data from a file and write the data to buffer - input parameter
int fs_read(const char* filename, void* buffer, int size) {
    if (!filename || !buffer || (size < 0) || (image_file < 0)) {
        return -3;
    }
    
    // find the Inode matching the file's name
    inode* file_inode = find_inode(filename);
    if (!file_inode) {
        return -1;
    }
    
    // determine how data much to read
    int read_size;
    if (size > file_inode->size) {
        read_size = file_inode->size;
    } else {
        read_size =  size;
    }
    
    // read the data from the file blocks
    char* buffer_ptr = (char*)buffer;    
    char block_buffer[BLOCK_SIZE];
    int remaining = read_size;
    int i = 0;
    int copy_size;

    while (i < MAX_DIRECT_BLOCKS && remaining > 0) {
        if (file_inode->blocks[i] == -1) {
            break;
        }
        
        if (read_block(file_inode->blocks[i], block_buffer) != 0) {
            return -3;
        }
        
        // if the remaining bytes to read are more than the block size, read the entire block, else read what's left from it
        if (remaining > BLOCK_SIZE) {
            copy_size = BLOCK_SIZE;
        } else {
            copy_size = remaining;
        }

        memcpy(buffer_ptr, block_buffer, copy_size);        
        buffer_ptr += copy_size;
        remaining -= copy_size;
        i++;
    }
    
    return read_size;
}    

            