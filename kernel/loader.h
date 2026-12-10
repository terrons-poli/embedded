#ifndef LOADER_H
#define LOADER_H

#include <stdint.h>
#include <elf.h>

#define IMG1_MAX_SIZE ( 1UL << 21 )
/* QEMU places build/fs.img at this fixed, read-only flash address. */
#define IMG1 ( (const struct img1_header *) 0x00200000 )
#define IMG1_NAME_SIZE 16U

/* Directory and file offsets are byte offsets from the start of IMG1. */
struct img1_header {
  char magic[4];
  uint32_t version;
  uint32_t image_size;
  uint32_t count;
  uint32_t directory_offset;
};

struct img1_directory_entry {
  char name[16];
  uint32_t offset;
  uint32_t size;
};

/* Validated ELF metadata. The header pointers refer to the file in flash. */
struct elf_image {
  const Elf32_Ehdr *ehdr;
  const Elf32_Phdr *phdrs;
  uint16_t ph_count;
  const Elf32_Shdr *shdrs;
  uint16_t sh_count;
  uint32_t entry_point; /* Slot-relative e_entry, including the Thumb bit. */
  uint32_t code_size;   /* Bytes in the executable segment before MPU rounding. */
};

/* Load the named ELF into a free RAM slot and register it with the scheduler.
 * SVC 13 checks caller memory and passes a readable, NUL-terminated name of
 * 1 to 15 characters. Other callers must meet the same precondition.
 * Returns a task ID on success. Returns -1 for invalid IMG1 or failed task
 * registration, -2 for no match, -3 for no free slot, or -4 for invalid ELF. */
int load_program( const char *name );
/* Number of directory entries in the FLASH image at IMG1.
 * Returns 1..32, or -1 when the image breaks assignment section 6.1.
 * The image is read in place: nothing is copied and nothing is printed. */
int img1_count( void );
/* Copy directory entry `index` into `name`, for SVC 12.
 * Returns 0 after copying the whole name and its NUL. Returns -1 without
 * writing when `capacity` is not 1..IMG1_NAME_SIZE, `name` is NULL, the
 * image is invalid, or `index` is not an entry. When the name does not fit,
 * copies the leading characters that do, terminates them with NUL, and
 * returns -1. The caller must already have checked that the whole destination
 * lies in the caller's RAM partition. FLASH is not a valid destination. */
int img1_name( unsigned index, char *name, unsigned capacity );

#endif // LOADER_H
