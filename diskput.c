#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <time.h>

/* CSC360FS superblock struct */
struct Superblock {
    char system_identifier[8];
    uint16_t block_size;
    uint32_t fs_size;
    uint32_t FAT_start;
    uint32_t FAT_size;
    uint32_t root_start;
    uint32_t root_size;
} __attribute__((packed));

/* Directory struct */
struct Directory {
    uint8_t status;
    uint32_t start_block;
    uint32_t num_blocks;
    uint32_t file_size;
    uint8_t time_created[7];
    uint8_t last_mod[7];
    char filename[31];
    uint8_t unused[6];
} __attribute__((packed));

/* Get FAT in a buffer*/
uint32_t *load_fat(FILE *fp, struct Superblock *sb){
    uint32_t fat_bytes = sb->FAT_size * sb->block_size;
    uint32_t *FAT = malloc(fat_bytes);
    if (!FAT) {
        fprintf(stderr, "Error loading fat\n");
        return NULL;
    }
    if (fseek(fp, sb->FAT_start * sb->block_size, SEEK_SET) != 0) {
        perror("Error in FAT fseek");
        free(FAT);
        return NULL;
    }
    if (fread(FAT, 1, fat_bytes, fp) != fat_bytes) {
        perror("fread FAT");
        free(FAT);
        return NULL;
    }
    uint32_t entries = fat_bytes / 4;
    for (uint32_t i = 0; i < entries; i++) {
        FAT[i] = ntohl(FAT[i]);
    }
    return FAT;
}

/* Read the superblock of fs */
int read_sb(FILE *fp, struct Superblock *sb){
    if (fseek(fp, 0, SEEK_SET) != 0) {
        return -1;
    }
    if (fread(sb, 1, sizeof(*sb), fp) != sizeof(*sb)) {
        return -1;
    }
    sb->block_size = ntohs(sb->block_size);
    sb->fs_size = ntohl(sb->fs_size);
    sb->FAT_start = ntohl(sb->FAT_start);
    sb->FAT_size = ntohl(sb->FAT_size);
    sb->root_start = ntohl(sb->root_start);
    sb->root_size = ntohl(sb->root_size);
    return 0;
}

/* Tokenize given pathname into readable strings */
char **tokenize_path(char *path, int *count){
    char *temp = strdup(path);
    if (temp == NULL) {
        *count = 0;
        return NULL;
    }

    if (temp[0] == '/') {
        memmove(temp, temp + 1, strlen(temp));
    }
    size_t path_len = strlen(temp);
    if (path_len > 0 && temp[path_len - 1] == '/') {
        temp[path_len - 1] = '\0';
    }

    int capacity = 8;
    char **split_path = malloc(capacity * sizeof(char*));
    if (split_path == NULL) {
        free(temp);
        *count = 0;
        return NULL;
    }
    int size = 0;
    char *tok = strtok(temp, "/");
    while (tok) {
        if (size >= capacity) {
            capacity *= 2;
            char **tmp = realloc(split_path, capacity * sizeof(char*));
            if (!tmp) {
                for (int k = 0; k < size; k++) free(split_path[k]);
                free(split_path);
                free(temp);
                *count = 0;
                return NULL;
            }
            split_path = tmp;
        }
        split_path[size++] = strdup(tok);
        tok = strtok(NULL, "/");
    }
    free(temp);
    *count = size;
    return split_path;
}

/* Find given entry in fs */
int find(FILE *fp, uint32_t start_block, uint32_t dir_blocks, uint16_t block_size,
        const char *name, struct Directory *next)
{
    uint32_t offset = start_block * block_size;
    uint32_t total_entries = (dir_blocks * block_size) / sizeof(struct Directory);

    if (fseek(fp, offset, SEEK_SET) != 0) {
        return 1;
    }

    for (uint32_t i = 0; i < total_entries; i++) {
        struct Directory d;
        if (fread(&d, 1, sizeof(d), fp) != sizeof(d)) {
            return 1;
        }
        d.filename[30] = '\0';
        if (strcmp(d.filename, name) == 0) {
            next->status = d.status;
            strncpy(next->filename, d.filename, 31);
            next->filename[30] = '\0';
            next->start_block = ntohl(d.start_block);
            next->num_blocks = ntohl(d.num_blocks);
            next->file_size = ntohl(d.file_size);
            memcpy(next->time_created, d.time_created, 7);
            memcpy(next->last_mod, d.last_mod, 7);
            return 0;
        }
    }
    return 1;
}

/* get size of host file */
long get_file_size(FILE *fp) {
    long cur = ftell(fp);
    if (cur == -1L) {
        return -1;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        return -1;
    }
    long size = ftell(fp);
    if (size == -1L) {
        return -1;
    }
    if (fseek(fp, cur, SEEK_SET) != 0) {
        return -1;
    }
    return size;
}

/* Write FAT to disk image */
int write_fat(FILE *fp, struct Superblock *sb, uint32_t *FAT) {
    uint32_t fat_bytes = sb->FAT_size * sb->block_size;
    uint32_t entries = fat_bytes / 4;

    if (fseek(fp, sb->FAT_start * sb->block_size, SEEK_SET) != 0) {
        return 1;
    }

    for (uint32_t i = 0; i < entries; i++) {
        uint32_t big_end = htonl(FAT[i]);
        if (fwrite(&big_end , 1, 4, fp) != 4) {
            return 1;
        }
    }
    return 0;
}

/* Find free block in FAT starting at 1 */
uint32_t find_free_block(uint32_t *FAT, uint32_t fat_entries) {
    for (uint32_t i = 1; i < fat_entries; i++) {
        if (FAT[i] == 0) {
            return i;
        }
    }
    return 0xFFFFFFFF;
}

/* Write directory entry */
int write_dir_entry(FILE *fp, uint32_t start_block, uint32_t dir_blocks,
                    uint16_t block_size, struct Directory *entry)
{
    uint32_t offset = start_block * block_size;
    uint32_t total_entries = (dir_blocks * block_size) / sizeof(struct Directory);

    if (fseek(fp, offset, SEEK_SET) != 0) {
        return 1;
    }

    struct Directory temp;
    for (uint32_t i = 0; i < total_entries; i++) {
        if (fread(&temp, 1, sizeof(temp), fp) != sizeof(temp)) {
            return 1;
        }

        if (temp.status == 0x00) {
            if (fseek(fp, offset + i * sizeof(temp), SEEK_SET) != 0) {
                return 1;
            }
            struct Directory out;
            memset(&out, 0, sizeof(out));
            out.status = entry->status;
            strncpy(out.filename, entry->filename, 30);
            out.filename[30] = '\0';

            out.start_block = htonl(entry->start_block);
            out.num_blocks  = htonl(entry->num_blocks);
            out.file_size   = htonl(entry->file_size);

            memcpy(out.time_created, entry->time_created, 7);
            memcpy(out.last_mod, entry->last_mod, 7);

            for (int k = 0; k < 6; k++) {
                out.unused[k] = 0xFF;
            }

            if (fwrite(&out, 1, sizeof(out), fp) != sizeof(out)) {
                return 1;
            }
            return 0;
        }
    }
    return 1;
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Invalid argument count\n");
        return 1;
    }

    char *disk_image = argv[1];
    char *source_file = argv[2];
    char *dest_path = argv[3];

    FILE *src = fopen(source_file, "rb");
    if (!src) {
        printf("Source file %s not found.\n", source_file);
        return 1;
    }

    long host_size = get_file_size(src);
    if (host_size < 0) {
        perror("Error getting host file size");
        fclose(src);
        return 1;
    }

    FILE *fp = fopen(disk_image, "r+b");
    if (!fp) {
        perror("Error opening disk image");
        fclose(src);
        return 1;
    }

    struct Superblock sb;
    if (read_sb(fp, &sb) != 0) {
        fprintf(stderr, "Error reading superblock\n");
        fclose(src);
        fclose(fp);
        return 1;
    }

    uint32_t fat_entries = (sb.FAT_size * sb.block_size) / 4;
    uint32_t *FAT = load_fat(fp, &sb);
    if (!FAT) {
        fclose(src);
        fclose(fp);
        return 1;
    }

    int path_elements = 0;
    char **split_path = tokenize_path(dest_path, &path_elements);
    if (!split_path && path_elements != 0) {
        free(FAT);
        fclose(src);
        fclose(fp);
        fprintf(stderr, "Invalid path\n");
        return 1;
    }

    uint32_t current_start = sb.root_start;
    uint32_t current_size  = sb.root_size;
    struct Directory target;

    for (int i = 0; i < path_elements - 1; i++) {
        if (find(fp, current_start, current_size, sb.block_size, split_path[i], &target) != 0) {
            uint32_t free_block = find_free_block(FAT, fat_entries);
            if (free_block == 0xFFFFFFFF) {
                fprintf(stderr, "Disk full while creating directory\n");
                goto error_handling;
            }
            FAT[free_block] = 0xFFFFFFFF;

            char *zeros = calloc(1, sb.block_size);
            if (zeros == NULL) {
                fprintf(stderr, "Out of memory\n");
                goto error_handling;
            }
            if (fseek(fp, (long)free_block * sb.block_size, SEEK_SET) != 0) {
                free(zeros);
                goto error_handling;
            }
            if (fwrite(zeros, 1, sb.block_size, fp) != sb.block_size) {
                free(zeros);
                goto error_handling;
            }
            free(zeros);

            struct Directory newd;
            memset(&newd, 0, sizeof(newd));
            newd.status = 0b00000101;
            strncpy(newd.filename, split_path[i], 30);
            newd.filename[30] = '\0';
            newd.start_block = free_block;
            newd.num_blocks  = 1;
            newd.file_size   = 0;

            time_t t = time(NULL);
            struct tm tm_now = *localtime(&t);
            int year = tm_now.tm_year + 1900;
            newd.time_created[0] = (year / 256) & 0xFF;
            newd.time_created[1] = (year % 256) & 0xFF;
            newd.time_created[2] = (tm_now.tm_mon + 1) & 0xFF;
            newd.time_created[3] = tm_now.tm_mday & 0xFF;
            newd.time_created[4] = tm_now.tm_hour & 0xFF;
            newd.time_created[5] = tm_now.tm_min & 0xFF;
            newd.time_created[6] = tm_now.tm_sec & 0xFF;
            memcpy(newd.last_mod, newd.time_created, 7);

            if (write_dir_entry(fp, current_start, current_size, sb.block_size, &newd) != 0) {
                fprintf(stderr, "Error adding directory entry\n");
                goto error_handling;
            }

            current_start = free_block;
            current_size  = 1;
        } else {
            current_start = target.start_block;
            current_size  = target.num_blocks;
        }
    }

    char *final_name = NULL;
    if (path_elements > 0) {
        final_name = split_path[path_elements - 1];
    } else {
        fprintf(stderr, "Invalid destination path\n");
        goto error_handling;
    }

    uint32_t blocks_needed = (uint32_t)((host_size + sb.block_size - 1) / sb.block_size);
    if (blocks_needed == 0) {
        blocks_needed = 1;
    }

    uint32_t first_block = 0xFFFFFFFF;
    uint32_t prev = 0xFFFFFFFF;

    for (uint32_t i = 0; i < blocks_needed; i++) {
        uint32_t b = find_free_block(FAT, fat_entries);
        if (b == 0xFFFFFFFF) {
            fprintf(stderr, "Disk full\n");
            goto error_handling;
        }
        if (first_block == 0xFFFFFFFF) {
            first_block = b;
        }
        if (prev != 0xFFFFFFFF) {
            FAT[prev] = b;
        }
        prev = b;
        FAT[b] = 0xFFFFFFFF;
    }

    char *buffer = malloc(sb.block_size);
    if (!buffer) {
        goto error_handling;
    }
    if (fseek(src, 0, SEEK_SET) != 0) {
        free(buffer);
        goto error_handling;
    }

    uint32_t block = first_block;
    long remaining = host_size;
    while (block != 0xFFFFFFFF && remaining > 0) {
        memset(buffer, 0, sb.block_size);
        size_t to_read = sb.block_size;
        if ((long)to_read > remaining) {
            to_read = (size_t)remaining;
        }
        size_t r = fread(buffer, 1, to_read, src);
        if (r != to_read) {
            free(buffer);
            goto error_handling;
        }
        if (fseek(fp, (long)block * sb.block_size, SEEK_SET) != 0) {
            free(buffer);
            goto error_handling;
        }
        if (fwrite(buffer, 1, sb.block_size, fp) != sb.block_size) {
            free(buffer);
            goto error_handling;
        }
        remaining -= (long)r;
        block = FAT[block];
    }
    free(buffer);

    struct Directory entry;
    memset(&entry, 0, sizeof(entry));
    entry.status = 0b00000011;
    strncpy(entry.filename, final_name, 30);
    entry.filename[30] = '\0';
    entry.start_block = first_block;
    entry.num_blocks  = blocks_needed;
    entry.file_size   = (uint32_t)host_size;
    
    // Format time
    struct stat st;
    if (stat(source_file, &st) == 0) {
        struct tm tm = *localtime(&st.st_ctime);
        int year = tm.tm_year + 1900;
        entry.time_created[0] = (year / 256) & 0xFF;
        entry.time_created[1] = (year % 256) & 0xFF;
        entry.time_created[2] = (tm.tm_mon + 1) & 0xFF;
        entry.time_created[3] = tm.tm_mday & 0xFF;
        entry.time_created[4] = tm.tm_hour & 0xFF;
        entry.time_created[5] = tm.tm_min & 0xFF;
        entry.time_created[6] = tm.tm_sec & 0xFF;
        memcpy(entry.last_mod, entry.time_created, 7);
    }
    for (int k = 0; k < 6; k++) {
        entry.unused[k] = 0xFF;
    }

    if (write_dir_entry(fp, current_start, current_size, sb.block_size, &entry) != 0) {
        fprintf(stderr, "Failed to write directory entry\n");
        goto error_handling;
    }

    fflush(fp);

    if (write_fat(fp, &sb, FAT) != 0) {
        fprintf(stderr, "Failed writing FAT\n");
        goto error_handling;
    }

    for (int i = 0; i < path_elements; i++) {
        free(split_path[i]);
    }
    free(split_path);

    free(FAT);
    fclose(src);
    fclose(fp);
    return 0;

// Jump here on error 
error_handling:
    if (FAT) free(FAT);
    if (split_path) {
        for (int i = 0; i < path_elements; i++) {
            if (split_path[i]) free(split_path[i]);
        }
        free(split_path);
    }
    if (src) fclose(src);
    if (fp) fclose(fp);
    fprintf(stderr, "Error while writing file\n");
    return 1;
}
