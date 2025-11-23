#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <arpa/inet.h>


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

/* get superblock information */
int read_sb(FILE *fp, struct Superblock *sb){
    if (fread(sb, 1, sizeof(*sb), fp) != sizeof(*sb)){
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

/* split pathname into readable strings */
char **tokenize_path(char *path, int *count){
    char *temp = strdup(path);

    /* Remove leading and trailing '/' */
    if(temp[0] == '/'){
        memmove(temp, temp + 1, strlen(temp));
    }
    size_t path_len = strlen(temp);
    if(temp[path_len - 1] == '/') {
        temp[path_len - 1] = '\0';
    }

    int capacity = 8;
    char **split_path = malloc(capacity * sizeof(char*));
    int size = 0;
    char *tok = strtok(temp, "/");
    while (tok) {
        if (size >= capacity) {
            capacity *= 2;
            split_path = realloc(split_path, capacity * sizeof(char*)); }
        split_path[size++] = strdup(tok);
        tok = strtok(NULL, "/");
    }
    free(temp);
    *count = size;
    return split_path;

}

/* list contents of given directory */
int list_directory(FILE *fp, uint32_t start_block, uint32_t dir_blocks, uint16_t block_size)
{
    for (uint32_t b = 0; b < dir_blocks; b++) {

        uint32_t offset = (start_block + b) * block_size;

        if (fseek(fp, offset, SEEK_SET) != 0){
            return 1;
        }
        uint8_t block[4096];
        if (fread(block, 1, block_size, fp) != block_size){
            return 1;
        }
        uint32_t entries = block_size / sizeof(struct Directory);
        struct Directory *dir_entry = (struct Directory *)block;
        
        // check entry types
        for (uint32_t i = 0; i < entries; i++) {
            
            if ((dir_entry[i].status & 0x01) == 0){
                continue;
            }
            char type;
            if (dir_entry[i].status & 0x04){
                type = 'F';
            }else{
                type = 'D';
            }   
            
            // output entry information
            dir_entry[i].filename[30] = '\0';

            uint32_t filesize = ntohl(dir_entry[i].file_size);
            
            uint16_t year = ((uint16_t)dir_entry[i].time_created[0] * 256) +
                            (uint16_t)dir_entry[i].time_created[1];

            char timebuf[32];
            snprintf(timebuf, sizeof(timebuf), "%04u/%02u/%02u %02u:%02u:%02u",year,
                     dir_entry[i].time_created[2],
                     dir_entry[i].time_created[3],
                     dir_entry[i].time_created[4],
                     dir_entry[i].time_created[5],
                     dir_entry[i].time_created[6]);

            printf("%c%11u %-30.30s %s\n", type, filesize, dir_entry[i].filename, timebuf);
        }
    }

    return 0;
}

/* find given pathname in fs */
int find(FILE *fp, uint32_t start_block, uint32_t dir_blocks, uint16_t block_size,
        const char *name, struct Directory *next)
{
    uint32_t offset = start_block * block_size;
    uint32_t total_entries = (dir_blocks * block_size) / sizeof(struct Directory);

    if (fseek(fp, offset, SEEK_SET) != 0){
        return 0;
    }
    for (uint32_t i = 0; i < total_entries; i++) {
        struct Directory d;
        if (fread(&d, 1, sizeof(d), fp) != sizeof(d)) return 0;

        if ((d.status & 0x01) == 0) continue;

        d.filename[30] = '\0';

        if (strcmp(d.filename, name) == 0) {
            next->status = d.status;
            strcpy(next->filename, d.filename);
            next->start_block = ntohl(d.start_block);
            next->num_blocks = ntohl(d.num_blocks);
            next->file_size = ntohl(d.file_size);
            memcpy(next->time_created, d.time_created, 7);
            return 1;
        }
    }

    return 0;
}

int main(int argc, char *argv[]) {
    char *disk_image = argv[1];

    if(argc > 3 || argc == 1){
        fprintf(stderr, "Invalid argument count");
        return 1;
         }

    FILE *fp = fopen(disk_image, "r");
    if(!fp){
        perror("Error opening disk image");
        return 1;
    }

    struct Superblock sb;
    if (read_sb(fp, &sb) != 0){
        fprintf(stderr, "Error reading superblock");
        fclose(fp);
        return 1;
    }
    // list the root directory
    if(argc == 2){
        list_directory(fp, sb.root_start, sb.root_size, sb.block_size);
        fclose(fp);
        return 0;
    }
    else if(strcmp(argv[2], "/") == 0){
        list_directory(fp, sb.root_start, sb.root_size, sb.block_size);
        fclose(fp);
        return 0;
    }
    
    // if pathname given
    uint32_t current_start = sb.root_start;
    uint32_t current_size = sb.root_size;

    int path_elements = 0;
    char **split_path = tokenize_path(argv[2], &path_elements);

    struct Directory target;
    
    // check if path is valid
    for(int i = 0; i < path_elements; i++){
        if(!find(fp, current_start, current_size, sb.block_size, split_path[i], &target)){
            fprintf(stderr, "Pathname not found: %s\n", split_path[i]);
            for (int j = 0; j < path_elements; j++)
                free(split_path[j]);
            free(split_path);

            fclose(fp);
            return 1;

        }
        if (!(target.status & 0x04)) {
            fprintf(stderr, "%s is not a directory\n", split_path[i]);

            for (int j = 0; j < path_elements; j++)
                free(split_path[j]);
            free(split_path);

            fclose(fp);
            return 1;
        }

        current_start = target.start_block;
        current_size = target.num_blocks;
    }
    // print directory info
    list_directory(fp, current_start, current_size, sb.block_size);

    for (int j = 0; j < path_elements; j++)
        free(split_path[j]);
    free(split_path);

    fclose(fp);
    return 0;

    }
