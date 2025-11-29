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

int main(int argc, char *argv[]){
    if(argc != 2) {
        printf("Invalid arg count");
        return 1;
    }
    FILE *fp = fopen(argv[1], "r");
    if (!fp){
        perror("Error opening disk img");
        return 1;
    }

    struct Superblock super_b;
    size_t read_bytes = fread(&super_b, 1, sizeof(super_b), fp);

    if (read_bytes != sizeof(super_b)){
        printf("Error: Invald superblock size");
        fclose(fp);
        return 1;
    }

    uint16_t block_size = ntohs(super_b.block_size);
    uint32_t fs_size = ntohl(super_b.fs_size);
    uint32_t FAT_start = ntohl(super_b.FAT_start);
    uint32_t FAT_size = ntohl(super_b.FAT_size);
    uint32_t root_start = ntohl(super_b.root_start);
    uint32_t root_size = ntohl(super_b.root_size);

    printf("Super block information:\n");
    printf("Block size: %u\n", block_size);
    printf("Block count: %u\n", fs_size);
    printf("FAT starts: %u\n", FAT_start);
    printf("FAT blocks: %u\n", FAT_size);
    printf("Root directory start: %u\n", root_start);
    printf("Root directory blocks: %u\n", root_size);

    printf("\n");
    
    /* FAT info */
    uint32_t FAT_entries = FAT_size * (block_size / 4);

    uint32_t free_count = 0;
    uint32_t reserved_count = 0;
    uint32_t allocated_count = 0;

    fseek(fp, FAT_start * block_size, SEEK_SET);

    for (uint32_t i = 0; i < FAT_entries; i++) {
        uint32_t entry;
        fread(&entry, 4, 1, fp);
        entry = ntohl(entry);

        if (entry == 0x00000000)
            free_count++;
        else if(entry ==0x00000001){
            reserved_count++;
        }
        else
            allocated_count++;
    }
    
    // print FAT info
    printf("FAT information:\n");
    printf("Free Blocks: %u\n", free_count);
    printf("Reserved Blocks: %u\n", reserved_count);
    printf("Allocated Blocks: %u\n", allocated_count);

    fclose(fp);
    return 0;
}
 
