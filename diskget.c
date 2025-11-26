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

/* Get FAT in a buffer*/
uint32_t *load_fat(FILE *fp, struct Superblock *sb){
    uint32_t fat_bytes = sb->FAT_size * sb->block_size;
    uint32_t *FAT = malloc(fat_bytes);
    if(!FAT){
        fprintf(stderr, "Error loading fat");
        return NULL;
    }
    if(fseek(fp,sb->FAT_start * sb->block_size, SEEK_SET) != 0){
        perror("Error in FAT fseek");
        free(FAT);
        return NULL;
    }
    if (fread(FAT, 1, fat_bytes, fp) != fat_bytes){
        perror("fread FAT");
        free(FAT);
        return NULL;
    }
    uint32_t entries = fat_bytes / 4;
    for (uint32_t i = 0; i < entries; i++)
        FAT[i] = ntohl(FAT[i]);

    return FAT;

}

/* Read superblock from fs into struct */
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

/* tokenize directory path to be readable*/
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

/* Find entry in fs and copy to struct */
int find(FILE *fp, uint32_t start_block, uint32_t dir_blocks, uint16_t block_size,
        const char *name, struct Directory *next)
{
    uint32_t offset = start_block * block_size;
    uint32_t total_entries = (dir_blocks * block_size) / sizeof(struct Directory);

    if (fseek(fp, offset, SEEK_SET) != 0){
        return 1;
    }    

    for (uint32_t i = 0; i < total_entries; i++) {
        struct Directory d;
        if (fread(&d, 1, sizeof(d), fp) != sizeof(d)){
            return 1;
        }

        d.filename[30] = '\0';
        
        if (strcmp(d.filename, name) == 0) {
            next->status = d.status;
            strcpy(next->filename, d.filename);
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

int main(int argc, char *argv[]) {
    // Check for valid arguments and fs
    if(argc != 4){
        fprintf(stderr, "Invalid argument count");
        return 1;
    }

    char *disk_image = argv[1];
    char *output = argv[3];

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

    uint32_t current_start = sb.root_start;
    uint32_t current_size = sb.root_size;
    
    // tokenize pathname on "/"
    int path_elements = 0;
    char **split_path = tokenize_path(argv[2], &path_elements);

    struct Directory target;
    
    // Check if single entry found in root directory
    if (path_elements == 1){
        if((find(fp, current_start, current_size,
sb.block_size, split_path[path_elements - 1], &target) != 0)){
                fprintf(stderr, "Requested file %s not found in /\n", split_path[path_elements - 1]);
           
                for (int j = 0; j < path_elements; j++){
                    free(split_path[j]);
                }
                free(split_path);

            fclose(fp);
            return 1;
            }
    }
    
    // check if directory valid but file not in directory
    for(int i = 0; i < path_elements; i++){
        if(i == path_elements - 1){
            if((find(fp, current_start, current_size,
sb.block_size, split_path[i], &target) != 0)){
                fprintf(stderr, "Requested file %s not found in ", split_path[path_elements - 1]);
                for (int i = 0; i < path_elements - 1; i++) {
                    fprintf(stderr, "%s", split_path[i]);
                    if (i < path_elements - 2){
                        fprintf(stderr, "/");
                    }
                }

                fprintf(stderr, "\n");
                for (int j = 0; j < path_elements; j++){
                    free(split_path[j]);
                }
                free(split_path);

            fclose(fp);
            return 1;
            }
        }
        
        // Check if path is incomplete midway through 
        if((find(fp, current_start, current_size,
sb.block_size, split_path[i], &target) != 0)){
            fprintf(stderr, "Requested file %s not found in ", split_path[path_elements - 1]);
            for (int i = 0; i < path_elements - 1; i++) {
                fprintf(stderr, "%s", split_path[i]);
                if (i < path_elements - 2){
                    fprintf(stderr, "/");
                }
                }

                fprintf(stderr, "\n");
                for (int j = 0; j < path_elements; j++){
                    free(split_path[j]);
                }
                free(split_path);

            fclose(fp);
            return 1;
        }
        
        // Check if last element in path is invalid
        if(i < path_elements - 1){
            if((find(fp, current_start, current_size,
sb.block_size, split_path[i], &target) != 0)){
                fprintf(stderr, "Requested file %s not found in ", split_path[path_elements - 1]);
                for (int i = 0; i < path_elements - 1; i++) {
                    fprintf(stderr, "%s", split_path[i]);
                    if (i < path_elements - 2){
                        fprintf(stderr, "/");
                    }
                }

                fprintf(stderr, "\n");
                for (int j = 0; j < path_elements; j++){
                    free(split_path[j]);
                }
                free(split_path);

                fclose(fp);
                return 1;
        }

        current_start = target.start_block;
        current_size = target.num_blocks;
    }
    }

    // check if last element is a file or directory
    int is_dir = ((target.status & 0b00000100) == 0b00000100);
    int is_file = ((target.status & 0b00000010) == 0b00000010);
    int in_use = ((target.status & 0b00000001) == 0b00000001);
    if((!in_use || !is_file)){
        printf("Path to directory not file");
        return 1;    
    }
    
    // Valid file found in pathname 
    // Read FAT for copying file to host
    uint32_t *FAT = load_fat(fp, &sb);

    FILE *out = fopen(output, "wb");
    if (!out){
        perror("Error opening output file");
    }
    
    uint32_t remaining = target.file_size;
    uint16_t block_size = sb.block_size;

    char *buffer = malloc(block_size);

    // Write to output file
    while (current_start != 0xFFFFFFFF) {
        uint32_t offset = current_start * block_size;

        if (fseek(fp, offset, SEEK_SET) != 0){ 
            break;
        }

        uint32_t read = block_size;
        if (remaining < block_size){
            read = remaining;
        }
        
        fread(buffer, 1, read, fp);
        fwrite(buffer, 1, read, out);

        remaining -= read;
        current_start = FAT[current_start];

        if (remaining == 0){
            break;
        }
    }
    
    // Free buffers
    free(buffer);
    fclose(out);

    for (int j = 0; j < path_elements; j++)
        free(split_path[j]);
    free(split_path);
    
    free(FAT);
    fclose(fp);
    return 0;

    }
