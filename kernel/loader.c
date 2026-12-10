#include "kernel/loader.h"
#include <stddef.h>
#include <stdint.h>
#include "kernel/task.h"
#include "kernel/kprintf.h"
#include "elf.h"

/* IMG1 is a read-only image in flash containing ELF files and a directory.
 * Listing programs needs only the directory. Running one also checks its ELF,
 * loads it into a RAM slot, adjusts its addresses, and registers a task. */
#define IMG1_HEADER_SIZE 20U
#define IMG1_ENTRY_SIZE 24U
#define IMG1_NAME_SIZE 16U
#define IMG1_MAX_COUNT 32U

/* Programs use the lower part of each slot. Reserve the top for the stack. */
#define MAX_PROGRAM_SIZE ( PROGRAM_SLOT_SIZE - PROGRAM_STACK_SIZE )

extern uint32_t __program_slots_start[];

_Static_assert( sizeof( struct img1_header ) == IMG1_HEADER_SIZE, "IMG1 header layout" );
_Static_assert( sizeof( struct img1_directory_entry ) == IMG1_ENTRY_SIZE, "IMG1 directory layout" );

/* Decode little-endian fields one byte at a time so an unaligned image
 * buffer is safe to read during validation. */
static uint32_t read_u32( const uint8_t *p )
{
  return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

static unsigned int validate_program_name( const uint8_t *name )
{
  if ( name[0] == 0 )
    return 0;

  for ( unsigned int i = 0; i < IMG1_NAME_SIZE; ++i )
  {
    if ( name[i] == 0 )
      return 1;
    if ( ( name[i] >= 'A' && name[i] <= 'Z' ) ||
         ( name[i] >= 'a' && name[i] <= 'z' ) ||
         ( name[i] >= '0' && name[i] <= '9' ) ||
         name[i] == '-' || name[i] == '_' )
      continue;
    return 0;
  }
  return 0;
}

/* Names are bounded and NUL-terminated. Ignore bytes after the NUL. */
static unsigned int same_name( const uint8_t *a, const uint8_t *b )
{
  for ( unsigned int i = 0; i < IMG1_NAME_SIZE; ++i )
  {
    if ( a[i] != b[i] )
      return 0;
    if ( a[i] == 0 )
      return 1;
  }
  return 0;
}

/* Check the IMG1 header and directory against ASSIGNMENT.md section 6.1.
 * A non-NULL image must point to available_size readable bytes. ELF contents
 * are checked when a program is run, so ls can list a file with a bad ELF. */
static unsigned int img1_validate( const void *image, size_t available_size )
{
  if ( image == NULL || available_size < IMG1_HEADER_SIZE )
    return 0;

  const uint8_t *bytes = image;
  if ( bytes[0] != 'I' || bytes[1] != 'M' || bytes[2] != 'G' || bytes[3] != '1' || read_u32( bytes + 4 ) != 1 )
    return 0;

  /* The header gives the whole image size, the number of programs, and
   * the byte offset of their directory from the start of IMG1. */
  uint32_t image_size = read_u32( bytes + 8 );
  uint32_t count = read_u32( bytes + 12 );
  uint32_t directory_offset = read_u32( bytes + 16 );
  if ( image_size < IMG1_HEADER_SIZE || image_size > IMG1_MAX_SIZE || image_size > available_size ||
       count == 0 || count > IMG1_MAX_COUNT )
    return 0;

  /* Subtract only after checking the offset, so neither subtraction nor a
   * hostile offset + length can wrap. The count limit makes count * 24 safe. */
  uint32_t directory_size = count * IMG1_ENTRY_SIZE;
  if ( directory_offset < IMG1_HEADER_SIZE || directory_offset % 4 != 0 ||
       directory_offset > image_size || directory_size > image_size - directory_offset )
    return 0;

  /* Both terms are aligned, so the directory end is already rounded to 4. */
  uint32_t contents_start = directory_offset + directory_size;
  /* Each entry starts with a 16-byte name field, followed by the file's
   * IMG1-relative offset and size. The IMG1 format requires at least 40
   * bytes per file. validate_elf checks the actual ELF header size later. */
  for ( uint32_t i = 0; i < count; ++i )
  {
    const uint8_t *entry = bytes + directory_offset + i * IMG1_ENTRY_SIZE;
    uint32_t offset = read_u32( entry + 16 );
    uint32_t size = read_u32( entry + 20 );
    if ( !validate_program_name( entry ) || offset % 4 != 0 || offset < contents_start ||
         size < 40 || offset > image_size || size > image_size - offset )
      return 0;

    /* Earlier files are already bounded, making both end additions safe.
     * Strict inequalities allow adjacent files; directory order is irrelevant. */
    for ( uint32_t j = 0; j < i; ++j )
    {
      const uint8_t *previous = bytes + directory_offset + j * IMG1_ENTRY_SIZE;
      uint32_t previous_offset = read_u32( previous + 16 );
      uint32_t previous_size = read_u32( previous + 20 );
      if ( same_name( entry, previous ) || ( offset < previous_offset + previous_size && previous_offset < offset + size ) )
        return 0;
    }
  }
  return 1;
}

enum img1_cache_state {
  IMG1_UNCHECKED = 0,
  IMG1_INVALID,
  IMG1_VALID,
};

/* The FLASH image at IMG1 is read-only and never changes after boot.
 * Validate it once on first use and reuse the result for subsequent
 * directory lookups, counts, and program loads. */
static enum img1_cache_state img1_cache = IMG1_UNCHECKED;

static unsigned int img1_flash_valid( void )
{
  if ( img1_cache == IMG1_UNCHECKED )
    img1_cache = img1_validate( IMG1, IMG1_MAX_SIZE ) ? IMG1_VALID : IMG1_INVALID;
  return img1_cache == IMG1_VALID;
}

static int find_free_memory_slot()
{
  for ( uint32_t i = 0; i < PROGRAM_SLOT_COUNT; i++ )
    if ( task_program_slot_free( i ) )
      return i;
  return -1;
}

/* Call after img1_flash_valid(). The fixed flash base and the checked
 * directory offset are word-aligned, so these struct reads are safe. */
static const struct img1_directory_entry *find_directory_by_name( const uint8_t *name )
{
  const struct img1_directory_entry *entries = (const struct img1_directory_entry *) ( (const uint8_t *) IMG1 + IMG1->directory_offset );
  for ( uint32_t i = 0; i < IMG1->count; i++ )
    if ( same_name( name, (const uint8_t *) entries[i].name ) )
      return &entries[i];
  return NULL;
}

/* Check that offset is within the limit before subtracting it. Comparing
 * size with the remaining space avoids an offset + size sum that could
 * wrap around and make an out-of-bounds range appear to fit. */
static unsigned int range_fits( uint32_t offset, uint32_t size, uint32_t limit )
{
  return offset <= limit && size <= limit - offset;
}

/* An ELF (Executable and Linkable Format) file holds code, data, and tables
 * that describe them. Elf32_Ehdr is the file header. It gives the entry
 * point and the locations of the program and section header tables.
 *
 * A program header (Elf32_Phdr) describes a segment. The loader copies a
 * loadable segment as a unit. A section header (Elf32_Shdr) describes one
 * piece the linker works with, such as .data for initialized globals or
 * .bss for zero-initialized globals. One segment can contain both. The
 * loader uses sections to find where relocations may patch loaded bytes. */

/* Check that the segment which supplies this section agrees with its
 * address, file contents, and write/execute requirements. */
static unsigned int section_is_loaded( const Elf32_Shdr *section,
                                       const Elf32_Phdr *phdrs, uint16_t count )
{
  for ( uint16_t i = 0; i < count; ++i )
  {
    const Elf32_Phdr *segment = &phdrs[i];
    if ( segment->p_type != PT_LOAD || section->sh_addr < segment->p_vaddr )
      continue;
    /* sh_addr and p_vaddr are slot-relative addresses. Their difference
     * locates the section within this segment. SHF_WRITE and SHF_EXECINSTR
     * require the segment to allow writes (PF_W) or execution (PF_X). */
    uint32_t offset = section->sh_addr - segment->p_vaddr;
    if ( !range_fits( offset, section->sh_size, segment->p_memsz ) ||
         ( ( section->sh_flags & SHF_WRITE ) && !( segment->p_flags & PF_W ) ) ||
         ( ( section->sh_flags & SHF_EXECINSTR ) && !( segment->p_flags & PF_X ) ) )
      continue;
    /* sh_offset locates the section in the file. It must equal p_offset
     * plus the offset within the segment so relocations check the same
     * file bytes that the segment will copy to sh_addr. */
    if ( section->sh_type != SHT_NOBITS &&
         ( !range_fits( offset, section->sh_size, segment->p_filesz ) ||
           section->sh_offset != segment->p_offset + offset ) )
      continue;
    /* A section with no file bytes, such as .bss, belongs in the zeroed tail. */
    if ( section->sh_type == SHT_NOBITS && section->sh_size > 0 && offset < segment->p_filesz )
      continue;
    return 1;
  }
  return 0;
}

/* Check the file layout, then the RAM layout and relocation records, before
 * copy_data writes anything to the slot. ELF addresses are offsets within
 * the slot because scripts/programs.ld links each program at address zero. */
static unsigned int validate_elf( const Elf32_Ehdr *ehdr, uint32_t file_size, struct elf_image *elf, uint32_t slot_base )
{
  const uint8_t *elf_raw = (const uint8_t *) ehdr;
  if ( file_size < sizeof( Elf32_Ehdr ) )
    return 0;

  /* e_ident starts with the ELF signature, 0x7f followed by 'E', 'L', 'F'.
   * EI_CLASS gives the record layout (32-bit here), EI_DATA the byte order,
   * and EI_VERSION the format version. e_version also records the version.
   * The loader reads little-endian version 1 records and runs ARM code.
   * e_type must be ET_EXEC (executable) and e_machine must be EM_ARM. */
  if ( ehdr->e_ident[EI_MAG0] != ELFMAG0 || ehdr->e_ident[EI_MAG1] != ELFMAG1 ||
       ehdr->e_ident[EI_MAG2] != ELFMAG2 || ehdr->e_ident[EI_MAG3] != ELFMAG3 ||
       ehdr->e_ident[EI_CLASS] != ELFCLASS32 || ehdr->e_ident[EI_DATA] != ELFDATA2LSB ||
       ehdr->e_ident[EI_VERSION] != EV_CURRENT || ehdr->e_version != EV_CURRENT ||
       ehdr->e_type != ET_EXEC || ehdr->e_machine != EM_ARM )
    return 0;

  /* e_ehsize is the file header size. e_phentsize and e_shentsize give
   * the size of one program or section header. They must match the C
   * structs because indexing a C array steps by sizeof its element.
   * e_phoff and e_shoff are byte offsets from the start of the ELF.
   * e_phnum and e_shnum count the records. Require both tables to exist,
   * fit the file in full, and start on a 4-byte boundary for struct reads. */
  if ( ehdr->e_ehsize != sizeof( Elf32_Ehdr ) ||
       ehdr->e_phentsize != sizeof( Elf32_Phdr ) || ehdr->e_shentsize != sizeof( Elf32_Shdr ) ||
       ehdr->e_phnum == 0 || ehdr->e_shnum == 0 ||
       ehdr->e_phoff % 4 != 0 || ehdr->e_shoff % 4 != 0 ||
       !range_fits( ehdr->e_phoff, (uint32_t) ehdr->e_phnum * sizeof( Elf32_Phdr ), file_size ) ||
       !range_fits( ehdr->e_shoff, (uint32_t) ehdr->e_shnum * sizeof( Elf32_Shdr ), file_size ) )
    return 0;

  const Elf32_Phdr *phdrs = (const Elf32_Phdr *) ( elf_raw + ehdr->e_phoff );
  const Elf32_Shdr *shdrs = (const Elf32_Shdr *) ( elf_raw + ehdr->e_shoff );
  /* e_entry is the address of the first instruction (_start in this project).
   * Our Cortex-M3 runs Thumb instructions, which ARM marks with bit 0 set
   * in the function address. Clear that bit to locate the actual bytes and
   * keep it in e_entry for the eventual call. */
  uint32_t entry = ehdr->e_entry & ~1u;
  unsigned int entry_loaded = 0;
  unsigned int starts_at_zero = 0;
  unsigned int code_found = 0;
  uint32_t code_size = 0;

  for ( uint16_t i = 0; i < ehdr->e_phnum; ++i )
  {
    const Elf32_Phdr *segment = &phdrs[i];
    /* p_type tells the loader what the segment is for. PT_DYNAMIC contains
     * dynamic linking information and PT_INTERP names the program that would
     * handle it. This kernel has no dynamic linker. Only PT_LOAD is copied. */
    if ( segment->p_type == PT_DYNAMIC || segment->p_type == PT_INTERP )
      return 0;
    if ( segment->p_type != PT_LOAD )
      continue;

    /* Read p_filesz bytes starting at file offset p_offset. The destination
     * starts at p_vaddr within the slot and takes p_memsz bytes in total.
     * The copied bytes must fit both the file and the destination, and the
     * whole destination must fit below the slot's reserved stack space. */
    if ( !range_fits( segment->p_offset, segment->p_filesz, file_size ) ||
         segment->p_filesz > segment->p_memsz ||
         !range_fits( segment->p_vaddr, segment->p_memsz, MAX_PROGRAM_SIZE ) )
      return 0;
    if ( segment->p_vaddr == 0 && segment->p_memsz != 0 )
      starts_at_zero = 1;

    /* A Thumb instruction starts with a 2-byte unit. Make sure those bytes
     * come from the file and belong to an executable segment (PF_X). */
    if ( ( segment->p_flags & PF_X ) && entry >= segment->p_vaddr &&
         range_fits( entry - segment->p_vaddr, 2, segment->p_filesz ) )
      entry_loaded = 1;

    /* p_flags describes segment permissions. The memory protection unit
     * (MPU) gives a program one read-only code range starting at offset zero.
     * Reject a second code segment or one that asks for write access (PF_W). */
    if ( segment->p_flags & PF_X )
    {
      if ( segment->p_vaddr != 0 ||
           segment->p_flags & PF_W ||
           code_found != 0 )
        return 0;
      code_size = segment->p_memsz;
      code_found = 1;
    }

    /* Copying or zeroing one segment must leave every other segment intact. */
    for ( uint16_t j = 0; j < i; ++j )
      if ( phdrs[j].p_type == PT_LOAD && segment->p_memsz && phdrs[j].p_memsz &&
           segment->p_vaddr < phdrs[j].p_vaddr + phdrs[j].p_memsz &&
           phdrs[j].p_vaddr < segment->p_vaddr + segment->p_memsz )
        return 0;
  }

  if ( !starts_at_zero || !entry_loaded || !( ehdr->e_entry & 1u ) )
    return 0;

  /* The MPU sets permissions in 512-byte chunks. For example, 600 bytes of
   * code take two read-only chunks. Data must start at offset 1024 or later
   * to stay out of those chunks. */
  uint32_t code_end = ( code_size + 511 ) / 512 * 512;
  for ( uint16_t i = 0; i < ehdr->e_phnum; ++i )
  {
    if ( phdrs[i].p_type == PT_LOAD && !( phdrs[i].p_flags & PF_X ) && phdrs[i].p_memsz != 0 )
    {
      if ( phdrs[i].p_vaddr < code_end )
        return 0;
    }
  }

  /* Check every section before following references between sections. */
  for ( uint16_t i = 0; i < ehdr->e_shnum; ++i )
  {
    const Elf32_Shdr *section = &shdrs[i];
    /* sh_type says what the section contains. SHT_DYNAMIC belongs to a
     * dynamic linker. SHT_RELA records carry a separate adjustment value
     * (addend). This loader handles REL records, which have no addend field. */
    if ( section->sh_type == SHT_RELA || section->sh_type == SHT_DYNAMIC )
      return 0;
    /* sh_size is the section's byte size. For SHT_NOBITS, those bytes exist
     * only in memory (for example .bss), so there is no file range to check. */
    if ( section->sh_type != SHT_NOBITS &&
         !range_fits( section->sh_offset, section->sh_size, file_size ) )
      return 0;

    /* SHT_SYMTAB lists symbols such as functions and variables. SHT_REL
     * lists address fixes. The loader reads each table as an array, so
     * sh_offset must be aligned, sh_entsize must match the C record size,
     * and sh_size must be a multiple of that size. A REL section's sh_info
     * must be a valid index because the next pass reads that target header. */
    if ( section->sh_type == SHT_SYMTAB &&
         ( section->sh_entsize != sizeof( Elf32_Sym ) || section->sh_offset % 4 != 0 ||
           section->sh_size % sizeof( Elf32_Sym ) != 0 ) )
      return 0;
    if ( section->sh_type == SHT_REL &&
         ( section->sh_entsize != sizeof( Elf32_Rel ) || section->sh_offset % 4 != 0 ||
           section->sh_size % sizeof( Elf32_Rel ) != 0 || section->sh_info >= ehdr->e_shnum ) )
      return 0;

    /* SHF_ALLOC means the section occupies RAM at sh_addr. Check that the
     * section fits the slot and one loadable segment, and that no two
     * allocated sections claim the same bytes. */
    if ( !( section->sh_flags & SHF_ALLOC ) )
      continue;
    if ( !range_fits( section->sh_addr, section->sh_size, MAX_PROGRAM_SIZE ) ||
         !section_is_loaded( section, phdrs, ehdr->e_phnum ) )
      return 0;
    for ( uint16_t j = 0; j < i; ++j )
      if ( ( shdrs[j].sh_flags & SHF_ALLOC ) && section->sh_size && shdrs[j].sh_size &&
           section->sh_addr < shdrs[j].sh_addr + shdrs[j].sh_size &&
           shdrs[j].sh_addr < section->sh_addr + section->sh_size )
        return 0;
  }

  /* Validate address fixes for sections that go into RAM. Relocations for
   * sections that stay in the file, such as debug information, stop here
   * after the checks on their table and target index above. */
  for ( uint16_t i = 0; i < ehdr->e_shnum; ++i )
  {
    const Elf32_Shdr *section = &shdrs[i];
    if ( section->sh_type != SHT_REL )
      continue;
    const Elf32_Shdr *target = &shdrs[section->sh_info];
    if ( !( target->sh_flags & SHF_ALLOC ) )
      continue;

    /* A REL site needs existing bytes to adjust. The referenced symbol
     * table comes from sh_link, another index into the section headers. */
    if ( target->sh_type == SHT_NOBITS || section->sh_link >= ehdr->e_shnum ||
         shdrs[section->sh_link].sh_type != SHT_SYMTAB )
      return 0;
    const Elf32_Shdr *symbols = &shdrs[section->sh_link];
    const Elf32_Sym *symtable = (const Elf32_Sym *) ( elf_raw + symbols->sh_offset );
    uint32_t symcount = symbols->sh_size / sizeof( Elf32_Sym );
    const Elf32_Rel *rels = (const Elf32_Rel *) ( elf_raw + section->sh_offset );
    uint32_t relcount = section->sh_size / sizeof( Elf32_Rel );
    for ( uint32_t r = 0; r < relcount; ++r )
    {
      /* r_info packs the ARM relocation type in the low byte and the
       * index of the referenced symbol in the remaining bits. */
      uint32_t type = ELF32_R_TYPE( rels[r].r_info );
      uint32_t symbol = ELF32_R_SYM( rels[r].r_info );
      if ( type != R_ARM_ABS32 && type != R_ARM_THM_PC22 && type != R_ARM_THM_JUMP24 )
      {
        kprintf( "loader: unsupported relocation type %u\n", type );
        return 0;
      }

      /* r_offset is the slot-relative address to patch. All three types
       * cover 4 bytes, so check the entire site against the target section.
       * ABS32 needs 4-byte alignment for a word. Thumb branches use two
       * 2-byte instruction units and need only 2-byte alignment.
       * Check the symbol index before reading st_shndx, the index of its
       * defining section. SHN_UNDEF means no definition. SHN_ABS denotes
       * an absolute symbol, which has a value without a section. */
      if ( rels[r].r_offset < target->sh_addr ||
           !range_fits( rels[r].r_offset - target->sh_addr, 4, target->sh_size ) ||
           rels[r].r_offset % ( type == R_ARM_ABS32 ? 4u : 2u ) != 0 ||
           symbol >= symcount || symtable[symbol].st_shndx == SHN_UNDEF ||
           ( symtable[symbol].st_shndx >= ehdr->e_shnum && symtable[symbol].st_shndx != SHN_ABS ) )
        return 0;
      if ( type == R_ARM_ABS32 )
      {
        /* Use sh_offset plus the distance from sh_addr to find the original
         * word in flash. Check that adding the slot base fits in 32 bits
         * before apply_relocations performs that addition in RAM. */
        uint32_t offset_in_section = rels[r].r_offset - target->sh_addr;
        uint32_t file_offset = target->sh_offset + offset_in_section;
        uint32_t original_word = read_u32( elf_raw + file_offset );
        if ( original_word > UINT32_MAX - slot_base )
          return 0;

        /* An ABS32 word must be rebased once, even across REL sections. */
        for ( uint16_t j = 0; j <= i; ++j )
        {
          if ( shdrs[j].sh_type != SHT_REL || !( shdrs[shdrs[j].sh_info].sh_flags & SHF_ALLOC ) )
            continue;
          const Elf32_Rel *previous = (const Elf32_Rel *) ( elf_raw + shdrs[j].sh_offset );
          uint32_t count = j == i ? r : shdrs[j].sh_size / sizeof( Elf32_Rel );
          for ( uint32_t k = 0; k < count; ++k )
            if ( previous[k].r_offset == rels[r].r_offset && ELF32_R_TYPE( previous[k].r_info ) == R_ARM_ABS32 )
              return 0;
        }
      }
    }
  }

  elf->ehdr = ehdr;
  elf->entry_point = ehdr->e_entry;
  elf->phdrs = phdrs;
  elf->ph_count = ehdr->e_phnum;
  elf->shdrs = shdrs;
  elf->sh_count = ehdr->e_shnum;
  elf->code_size = code_size;
  return 1;
}

/* Apply relocations after the validated segments are in RAM. The linker
 * kept these records with --emit-relocs and already filled in the addresses
 * as if the program started at zero. For example, an ABS32 word holding
 * 0x80 becomes 0x20002080 when loaded at 0x20002000. Thumb branch distances
 * stay the same because both the branch and its destination move together. */
static void apply_relocations( const struct elf_image *elf, uintptr_t slot_base )
{
  const uint8_t *elf_bytes = (const uint8_t *) elf->ehdr;

  for ( uint16_t i = 0; i < elf->sh_count; ++i )
  {
    const Elf32_Shdr *section = &elf->shdrs[i];
    if ( section->sh_type != SHT_REL )
      continue;

    const Elf32_Shdr *target = &elf->shdrs[section->sh_info];
    if ( !( target->sh_flags & SHF_ALLOC ) )
      continue;

    const Elf32_Rel *rels = (const Elf32_Rel *) ( elf_bytes + section->sh_offset );
    uint32_t relcount = section->sh_size / section->sh_entsize;
    for ( uint32_t r = 0; r < relcount; ++r )
    {
      if ( ELF32_R_TYPE( rels[r].r_info ) != R_ARM_ABS32 )
        continue;

      uint32_t *site = (uint32_t *) ( slot_base + rels[r].r_offset );
      *site += slot_base;
    }
  }
}

static unsigned int search_elf( const struct img1_directory_entry *directory, struct elf_image *elf, uint32_t slot_base )
{
  if ( !directory )
    return 0;
  /* IMG1 validation checked the file start's alignment and its byte range. */
  const uint8_t *base = (const uint8_t *) IMG1 + directory->offset;
  const Elf32_Ehdr *ehdr = (const Elf32_Ehdr *) base;

  return validate_elf( ehdr, directory->size, elf, slot_base );
}

/* Validate the whole load before writing to RAM. Apply relocations after
 * copying so they can update the words already in the slot. */
static int copy_data( const struct img1_directory_entry *entry, uint32_t ram_base, struct elf_image *elf )
{

  if ( !search_elf( entry, elf, ram_base ) )
    return 0;

  const uint8_t *flash_base = (const uint8_t *) IMG1 + entry->offset;

  uint8_t *ram_ptr = (uint8_t *) ram_base;

  for ( uint16_t i = 0; i < elf->ph_count; i++ )
  {
    const Elf32_Phdr *phdr = &elf->phdrs[i];

    if ( phdr->p_type == PT_LOAD )
    {
      /* For example, p_offset = 0x100 and p_vaddr = 0x200 mean copy from
       * ELF byte 0x100 to RAM byte 0x200 within the slot. With p_filesz = 16
       * and p_memsz = 24, copy 16 bytes and zero the next 8. */
      const uint8_t *src = flash_base + phdr->p_offset;
      uint8_t *dest = ram_ptr + phdr->p_vaddr;

      for ( uint32_t j = 0; j < phdr->p_filesz; j++ )
        dest[j] = src[j];

      /* p_memsz includes bytes with no contents in the file, such as .bss.
       * Clear that tail so uninitialized globals start at zero. */
      for ( uint32_t j = phdr->p_filesz; j < phdr->p_memsz; j++ )
        dest[j] = 0;
    }
  }
  apply_relocations( elf, ram_base );

  return 1;
}

int load_program( const char *name )
{

  if ( !img1_flash_valid() )
    return -1;

  const struct img1_directory_entry *entry = find_directory_by_name( (const uint8_t *) name );
  if ( !entry )
    return -2;

  const int free_slot = find_free_memory_slot();
  if ( free_slot < 0 )
    return -3;

  uint32_t slot_base = (uint32_t) __program_slots_start + free_slot * PROGRAM_SLOT_SIZE;
  struct elf_image elf;
  if ( !copy_data( entry, slot_base, &elf ) )
    return -4;

  /* Start at the end of the slot because the ARM stack grows downward. */
  uint32_t *stack_top = (uint32_t *) ( slot_base + PROGRAM_SLOT_SIZE );

  /* Turn the ELF entry offset into a Thumb address. The scheduler can mark
   * the task ready now that its code, data, and entry address are in place. */
  int task_id = task_program_create( free_slot,
                                     name,
                                     ( void ( * )( void ) )( slot_base + elf.entry_point ),
                                     stack_top,
                                     0,
                                     elf.code_size );

  return task_id;
}

/* Directory entry `index` of the FLASH image, or NULL when the image is
 * invalid or the index is outside the directory. The name is the first
 * IMG1_NAME_SIZE bytes. index is checked before the offset multiply, and
 * validation has already bounded that multiply by the image size. */
static const uint8_t *img1_entry_at( unsigned index )
{
  if ( !img1_flash_valid() )
    return NULL;
  const uint8_t *bytes = (const uint8_t *) IMG1;
  uint32_t count = read_u32( bytes + 12 );
  if ( index >= count )
    return NULL;
  uint32_t directory_offset = read_u32( bytes + 16 );
  return bytes + directory_offset + (uint32_t) index * IMG1_ENTRY_SIZE;
}

int img1_count( void )
{
  if ( !img1_flash_valid() )
    return -1;
  return (int) read_u32( (const uint8_t *) IMG1 + 12 );
}

int img1_name( unsigned index, char *name, unsigned capacity )
{
  /* capacity 0 has no room for the required NUL. A larger capacity is not
   * a directory field, so refuse it before any store. */
  if ( name == NULL || capacity < 1 || capacity > IMG1_NAME_SIZE )
    return -1;
  const uint8_t *entry = img1_entry_at( index );
  if ( entry == NULL )
    return -1;
  unsigned int length = 0;
  while ( length < IMG1_NAME_SIZE && entry[length] != 0 )
    ++length;
  /* A valid directory name always contains a NUL inside the field. */
  if ( length == 0 || length == IMG1_NAME_SIZE )
    return -1;
  /* length + 1 counts the NUL. It fits in the field, so the add cannot wrap. */
  unsigned int stored = length + 1;
  if ( stored > capacity )
    stored = capacity;
  for ( unsigned int i = 0; i + 1 < stored; ++i )
    name[i] = (char) entry[i];
  name[stored - 1] = 0;
  if ( stored != length + 1 )
    return -1;
  return 0;
}
