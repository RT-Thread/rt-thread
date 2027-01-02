/*
 * Copyright (c) 2006-2024 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author      Notes
 * 2018/08/29     Bernard     first version
 * 2021/04/23     chunyexixiaoyu    distinguish 32-bit and 64-bit
 */

#include "dlmodule.h"
#include "dlelf.h"

#define DBG_TAG    "DLMD"
#define DBG_LVL    DBG_INFO
#include <rtdbg.h>          /* must after of DEBUG_ENABLE or some other options*/

rt_err_t dlmodule_check_rel_target(struct rt_dlmodule *module, rt_ubase_t r_offset, rt_size_t width)
{
    rt_ubase_t offset;

    if (!module || !module->mem_space || module->mem_size == 0)
    {
        LOG_E("Module: invalid module memory space");
        return -RT_ERROR;
    }

    if (r_offset < module->vstart_addr)
    {
        LOG_E("Module: relocation offset 0x%lx underflows vstart_addr 0x%lx",
              (unsigned long)r_offset, (unsigned long)module->vstart_addr);
        return -RT_ERROR;
    }

    offset = r_offset - module->vstart_addr;
    if (width == 0 || width > module->mem_size || offset > module->mem_size - width)
    {
        LOG_E("Module: relocation target out of bounds (offset: 0x%lx, width: %lu, mem_size: 0x%lx)",
              (unsigned long)offset, (unsigned long)width, (unsigned long)module->mem_size);
        return -RT_ERROR;
    }

    return RT_EOK;
}

/**
 * @brief Load a shared object file into memory.
 *
 * @param module A pointer to a rt_dlmodule object for holding the module's information.
 * @param module_ptr A pointer to the raw memory of the ELF file (shared object) that is being loaded.
 * @return rt_err_t On success, it returns RT_EOK. Otherwise, it returns the error code.
 *
 * @note This function loads a shared object (ELF file) into memory, broken down into steps:
 *       1. Initialization and Validation: it begins by validating the module pointer
 *          and checking if the ELF file has been linked by comparing its magic number (RTMMAG).
 *          If matched, the module is considered linked.
 *       2. Calculating the ELF Image Size: it iterates over the ELF program headers to compute the total size of the ELF image
 *          by adding the sizes of loadable segments. It also ensures there are no overlaps or invalid addresses in the segments.
 *       3. Allocating Memory for the Module: After determining the module size, the function allocates memory (module->mem_space) for the ELF image
 *          and initializes it to zero. Then, it copies the relevant program segments from the ELF file into this allocated memory.
 *       4. Setting the Module Entry Point: it sets the entry point address (module->entry_addr) based on the ELF entry point adjusted by the calculated base address.
 *       5. Handling Relocation Sections: It processes each relocation section in the ELF file.
 *          For each relocation entry, it either resolves the symbol from the module's own symbol table
 *          or looks up the symbol in the kernel symbol table if it was not found locally.
 *       6. Building the Module's Symbol Table: it looks for the .dynsym section to extract global function symbols.
 *          It creates a symbol table (module->symtab) and populates it with the function names and addresses for all global symbols of type STT_FUNC.
 *       7. Extracting Additional Parameters: It extracts additional parameters, such as thread priority (dlmodule_thread_priority) and stack size (dlmodule_thread_stacksize),
 *          from the symbol table and assigns them to the module if valid.
 */
rt_err_t dlmodule_load_shared_object(struct rt_dlmodule* module, void *module_ptr)
{
    rt_bool_t linked   = RT_FALSE;
    rt_ubase_t  index, module_size = 0;
    Elf_Addr vstart_addr, vend_addr;
    rt_bool_t has_vstart;

    RT_ASSERT(module_ptr != RT_NULL);

    if (rt_memcmp(elf_module->e_ident, RTMMAG, SELFMAG) == 0)
    {
        /* rtmlinker finished */
        linked = RT_TRUE;
    }

    /* get the ELF image size */
    has_vstart = RT_FALSE;
    vstart_addr = vend_addr = RT_NULL;
    for (index = 0; index < elf_module->e_phnum; index++)
    {
        if (phdr[index].p_type != PT_LOAD)
            continue;

        LOG_D("LOAD segment: %d, 0x%p, 0x%08x", index, phdr[index].p_vaddr, phdr[index].p_memsz);

        if (phdr[index].p_memsz < phdr[index].p_filesz)
        {
            rt_kprintf("invalid elf: segment %d: p_memsz: %d, p_filesz: %d\n",
                       index, phdr[index].p_memsz, phdr[index].p_filesz);
            return RT_NULL;
        }
        if (!has_vstart)
        {
            vstart_addr = phdr[index].p_vaddr;
            vend_addr = phdr[index].p_vaddr + phdr[index].p_memsz;
            has_vstart = RT_TRUE;
            if (vend_addr < vstart_addr)
            {
                LOG_E("invalid elf: segment %d: p_vaddr: %d, p_memsz: %d\n",
                           index, phdr[index].p_vaddr, phdr[index].p_memsz);
                return RT_NULL;
            }
        }
        else
        {
            if (phdr[index].p_vaddr < vend_addr)
            {
                LOG_E("invalid elf: segment should be sorted and not overlapped\n");
                return RT_NULL;
            }
            if (phdr[index].p_vaddr > vend_addr + 16)
            {
                /* There should not be too much padding in the object files. */
                LOG_W("warning: too much padding before segment %d", index);
            }

            vend_addr = phdr[index].p_vaddr + phdr[index].p_memsz;
            if (vend_addr < phdr[index].p_vaddr)
            {
                LOG_E("invalid elf: "
                           "segment %d address overflow\n", index);
                return RT_NULL;
            }
        }
    }

    module_size = vend_addr - vstart_addr;
    LOG_D("module size: %d, vstart_addr: 0x%p", module_size, vstart_addr);
    if (module_size == 0)
    {
        LOG_E("Module: size error\n");
        return -RT_ERROR;
    }

    module->vstart_addr = vstart_addr;
    module->nref = 0;

    /* allocate module space */
    module->mem_space = rt_malloc(module_size);
    if (module->mem_space == RT_NULL)
    {
        LOG_E("Module: allocate space failed.\n");
        return -RT_ERROR;
    }
    module->mem_size = module_size;

    /* zero all space */
    rt_memset(module->mem_space, 0, module_size);
    for (index = 0; index < elf_module->e_phnum; index++)
    {
        if (phdr[index].p_type == PT_LOAD)
        {
            rt_memcpy(module->mem_space + phdr[index].p_vaddr - vstart_addr,
                      (rt_uint8_t *)elf_module + phdr[index].p_offset,
                      phdr[index].p_filesz);
        }
    }

    /* set module entry */
    module->entry_addr = module->mem_space + elf_module->e_entry - vstart_addr;

    /* handle relocation section */
    for (index = 0; index < elf_module->e_shnum; index ++)
    {
        rt_ubase_t i, nr_reloc, nr_sym;
        rt_ubase_t symtab_shndx, strtab_shndx;
        Elf_Sym *symtab;
        Elf_Rel *rel;
        rt_uint8_t *strtab;
        #if (defined(__arm__) || defined(__i386__) || (__riscv_xlen == 32))
        if (!IS_REL(shdr[index]))
            continue;
        #elif (defined(__aarch64__) || defined(__x86_64__) || (__riscv_xlen == 64))
        if (!IS_RELA(shdr[index]))
            continue;
        #endif

        symtab_shndx = shdr[index].sh_link;
        if (symtab_shndx >= elf_module->e_shnum)
        {
            LOG_E("Module: invalid relocation symtab section index %d", symtab_shndx);
            return -RT_ERROR;
        }

        strtab_shndx = shdr[symtab_shndx].sh_link;
        if (strtab_shndx >= elf_module->e_shnum)
        {
            LOG_E("Module: invalid relocation strtab section index %d", strtab_shndx);
            return -RT_ERROR;
        }

        /* get relocate item */
        rel = (Elf_Rel *)((rt_uint8_t *)module_ptr + shdr[index].sh_offset);

        /* locate .rel.plt and .rel.dyn section */
        symtab = (Elf_Sym *)((rt_uint8_t *)module_ptr +
                             shdr[symtab_shndx].sh_offset);
        strtab = (rt_uint8_t *)module_ptr +
                 shdr[strtab_shndx].sh_offset;
        nr_reloc = (rt_ubase_t)(shdr[index].sh_size / sizeof(Elf_Rel));
        nr_sym = (rt_ubase_t)(shdr[symtab_shndx].sh_size / sizeof(Elf_Sym));

        /* relocate every items */
        for (i = 0; i < nr_reloc; i ++)
        {
            #if (defined(__arm__) || defined(__i386__) || (__riscv_xlen == 32))
            rt_ubase_t sym_index = ELF32_R_SYM(rel->r_info);
#elif (defined(__aarch64__) || defined(__x86_64__) || (__riscv_xlen == 64))
            rt_ubase_t sym_index = ELF64_R_SYM(rel->r_info);
#endif
            Elf_Sym *sym;

            if (sym_index >= nr_sym)
            {
                LOG_E("Module: symbol index %lu out of symtab bounds (%lu)",
                      (unsigned long)sym_index, (unsigned long)nr_sym);
                return -RT_ERROR;
            }
            sym = &symtab[sym_index];

            LOG_D("relocate symbol %s shndx %d", strtab + sym->st_name, sym->st_shndx);

            if ((sym->st_shndx != SHT_NULL) ||(ELF_ST_BIND(sym->st_info) == STB_LOCAL))
            {
                Elf_Addr addr;

                addr = (Elf_Addr)(module->mem_space + sym->st_value - vstart_addr);
                if (dlmodule_relocate(module, rel, addr) != 0)
                {
                    LOG_E("Module: relocate failed");
                    return -RT_ERROR;
                }
            }
            else if (!linked)
            {
                Elf_Addr addr;

                /* need to resolve symbol in kernel symbol table */
                addr = dlmodule_symbol_find((const char *)(strtab + sym->st_name));
                if (addr == 0)
                {
                    LOG_E("Module: can't find %s in kernel symbol table", strtab + sym->st_name);
                    return -RT_ERROR;
                }
                else
                {
                    if (dlmodule_relocate(module, rel, addr) != 0)
                    {
                        LOG_E("Module: relocate failed");
                        return -RT_ERROR;
                    }
                }
            }
            rel ++;
        }
    }

    if (elf_module->e_shstrndx >= elf_module->e_shnum)
    {
        LOG_E("Module: invalid e_shstrndx %d", elf_module->e_shstrndx);
        return -RT_ERROR;
    }

    /* construct module symbol table */
    rt_uint8_t *shstrab;
    shstrab = (rt_uint8_t *)module_ptr +
                  shdr[elf_module->e_shstrndx].sh_offset;
    for (index = 0; index < elf_module->e_shnum; index ++)
    {
        /* find .dynsym section */
        if (rt_strcmp((const char *)(shstrab + shdr[index].sh_name), ELF_DYNSYM) == 0)
            break;
    }

    /* found .dynsym section */
    if (index != elf_module->e_shnum)
    {
        rt_ubase_t i, count = 0;
        Elf_Sym  *symtab = RT_NULL;
        rt_uint8_t *strtab = RT_NULL;

        if (shdr[index].sh_link >= elf_module->e_shnum)
        {
            LOG_E("Module: invalid dynsym strtab section index %d", shdr[index].sh_link);
            return -RT_ERROR;
        }

        symtab = (Elf_Sym *)((rt_uint8_t *)module_ptr + shdr[index].sh_offset);
        strtab = (rt_uint8_t *)module_ptr + shdr[shdr[index].sh_link].sh_offset;

        for (i = 0; i < shdr[index].sh_size / sizeof(Elf_Sym); i++)
        {
            if ((ELF_ST_BIND(symtab[i].st_info) == STB_GLOBAL) &&
                (ELF_ST_TYPE(symtab[i].st_info) == STT_FUNC))
                count ++;
        }

        if (count > RT_UINT16_MAX)
        {
            return -RT_ERROR;
        }

        module->nsym = 0;
        if (count > 0)
        {
            module->symtab = rt_calloc(count, sizeof(*module->symtab));
            if (module->symtab == RT_NULL)
            {
                LOG_E("Module: allocate symbol table failed.\n");
                return -RT_ENOMEM;
            }

            for (i = 0; i < shdr[index].sh_size / sizeof(Elf_Sym); i++)
            {
                struct rt_module_symtab *slot;
                rt_size_t length;

                if ((ELF_ST_BIND(symtab[i].st_info) != STB_GLOBAL) ||
                    (ELF_ST_TYPE(symtab[i].st_info) != STT_FUNC))
                {
                    continue;
                }

                length = rt_strlen((const char *)(strtab + symtab[i].st_name)) + 1;

                /* Include the zeroed slot in rollback before allocating its
                 * name. Cancellation may occur even before the copy starts. */
                slot = &module->symtab[module->nsym++];
                slot->addr =
                    (void *)(module->mem_space + symtab[i].st_value - module->vstart_addr);
                slot->name = rt_malloc(length);
                if (slot->name == RT_NULL)
                {
                    LOG_E("Module: allocate symbol name failed.\n");
                    return -RT_ENOMEM;
                }
                rt_memcpy((void *)slot->name, strtab + symtab[i].st_name, length);
            }
        }

        /* get priority & stack size params*/
        rt_uint32_t flag = 0;
        rt_uint16_t priority;
        rt_uint32_t stacksize;
        for (i = 0; i < shdr[index].sh_size / sizeof(Elf_Sym); i++)
        {
            if (((flag & 0x01) == 0) &&
                (rt_strcmp((const char *)(strtab + symtab[i].st_name), "dlmodule_thread_priority") == 0))
            {
                flag |= 0x01;
                priority = *(rt_uint16_t*)(module->mem_space + symtab[i].st_value - module->vstart_addr);
                if (priority < RT_THREAD_PRIORITY_MAX)
                {
                    module->priority = priority;
                }
            }

            if (((flag & 0x02) == 0) &&
                (rt_strcmp((const char *)(strtab + symtab[i].st_name), "dlmodule_thread_stacksize") == 0))
            {
                flag |= 0x02;
                stacksize = *(rt_uint32_t*)(module->mem_space + symtab[i].st_value - module->vstart_addr);
                if ((stacksize < 2048) || (stacksize > 1024 * 32))
                {
                    module->stack_size = stacksize;
                }
            }

            if ((flag & 0x03) == 0x03)
            {
                break;
            }
        }
    }

    return RT_EOK;
}

/**
 * @brief Compute the size of the common block of a symbol table, and
 *        optionally the offset of one specific SHN_COMMON symbol inside it.
 *
 * SHN_COMMON symbols are tentative definitions of uninitialized global
 * variables. The loader must allocate storage for them just like a static
 * linker does: every common symbol is aligned to its st_value alignment
 * requirement and occupies st_size bytes, packed one after another.
 *
 * @param symtab pointer to the symbol table
 * @param nsym   number of symbols in the table
 * @param target symbol whose offset is wanted, or RT_NULL to get the total
 *               size of the common block
 * @return offset of target in the common block, or the total size of the
 *         block when target is RT_NULL
 */
static rt_bool_t _ubase_add_overflow(rt_ubase_t a, rt_ubase_t b, rt_ubase_t *out)
{
    if (b > ((rt_ubase_t)-1) - a)
    {
        return RT_TRUE;
    }

    *out = a + b;
    return RT_FALSE;
}

static rt_bool_t _ubase_align_overflow(rt_ubase_t val, rt_ubase_t align, rt_ubase_t *out)
{
    if (align <= 1)
    {
        *out = val;
        return RT_FALSE;
    }

    if ((align & (align - 1)) != 0 || (align - 1) > ((rt_ubase_t)-1) - val)
    {
        return RT_TRUE;
    }

    *out = RT_ALIGN(val, align);
    return RT_FALSE;
}

static rt_bool_t _elf_range_valid(rt_ubase_t off, rt_ubase_t size, rt_size_t limit)
{
    if (limit == 0)
    {
        return RT_TRUE;
    }

    return (off <= limit && size <= limit - off) ? RT_TRUE : RT_FALSE;
}

static rt_bool_t _elf_strtab_valid(const rt_uint8_t *base,
                                   rt_ubase_t offset,
                                   rt_ubase_t size,
                                   rt_size_t limit)
{
    if (!_elf_range_valid(offset, size, limit))
    {
        return RT_FALSE;
    }

    if (size > 0 && base[offset + size - 1] != '\0')
    {
        return RT_FALSE;
    }

    return RT_TRUE;
}

static rt_ubase_t dlmodule_common_block(Elf_Sym *symtab, rt_ubase_t nsym,
                                        Elf_Sym *target, rt_bool_t *overflow)
{
    rt_ubase_t i, offset = 0;

    if (overflow)
    {
        *overflow = RT_FALSE;
    }

    for (i = 0; i < nsym; i++)
    {
        rt_ubase_t align;

        if (symtab[i].st_shndx != SHN_COMMON)
        {
            continue;
        }

        /* st_value of a SHN_COMMON symbol holds its alignment requirement */
        align = symtab[i].st_value > 1 ? symtab[i].st_value : 1;
        if (_ubase_align_overflow(offset, align, &offset))
        {
            if (overflow)
            {
                *overflow = RT_TRUE;
            }
            return 0;
        }

        if (target == &symtab[i])
        {
            return offset;
        }

        if (_ubase_add_overflow(offset, symtab[i].st_size, &offset))
        {
            if (overflow)
            {
                *overflow = RT_TRUE;
            }
            return 0;
        }
    }

    return offset;
}

/**
 * @brief Load a relocatable file into memory.
 *
 * @param module A pointer to a rt_dlmodule object for holding the module's information.
 * @param module_ptr A pointer to the raw memory of the ELF file (relocatable file) that is being loaded.
 * @return rt_err_t On success, it returns RT_EOK. Otherwise, it returns the error code.
 *
 * @note This function loads a relocatable file (ELF file) into memory, broken down step by step:
 *       1. Calculate Module Size: iterates over the ELF sections (text, data, rodata, and bss) to calculate the total size of the module
 *          and identifies the start address for each section.
 *       2. Allocate Memory: It allocates memory for the module based on the calculated size. If allocation fails, an error is returned.
 *       3. Load Sections into Memory: The function loads the text, rodata, data, and BSS sections into the allocated memory.
 *          The BSS section is zeroed out, while the others are copied from the ELF image.
 *       4. Set Entry Point: The entry point of the module is set by calculating the address relative to the start of the allocated memory.
 *       5. Handle Relocation: It processes the relocation entries, resolving symbol addresses and relocating them as needed.
 *          This includes functions, sections (rodata, bss, data), and external symbols from the kernel symbol table.
 */
rt_err_t dlmodule_load_relocated_object_with_size(struct rt_dlmodule *module,
                                                  void *module_ptr,
                                                  rt_size_t module_len)
{
    rt_ubase_t index, common_addr = 0;
    rt_ubase_t module_addr = 0, module_size = 0, common_align = 1;
    rt_ubase_t *section_load_addr = RT_NULL;
    rt_uint8_t *ptr, *strtab, *shstrab;

    if (module_len > 0)
    {
        if (module_len < sizeof(Elf_Ehdr) ||
            elf_module->e_shnum == 0 ||
            !_elf_range_valid(elf_module->e_shoff,
                              (rt_ubase_t)elf_module->e_shnum * sizeof(Elf_Shdr),
                              module_len))
        {
            LOG_E("Module: invalid ELF section header table.\n");
            return -RT_ERROR;
        }
    }

    /* get the ELF image size */
    for (index = 0; index < elf_module->e_shnum; index ++)
    {
        /* text */
        if (IS_PROG(shdr[index]) && IS_AX(shdr[index]))
        {
            if (!_elf_range_valid(shdr[index].sh_offset, shdr[index].sh_size, module_len) ||
                _ubase_add_overflow(module_size, shdr[index].sh_size, &module_size))
            {
                LOG_E("Module: text section size overflow or out of bounds.\n");
                return -RT_ERROR;
            }
            module_addr = shdr[index].sh_addr;
        }
        /* rodata */
        if (IS_PROG(shdr[index]) && IS_ALLOC(shdr[index]))
        {
            if (!_elf_range_valid(shdr[index].sh_offset, shdr[index].sh_size, module_len) ||
                _ubase_add_overflow(module_size, shdr[index].sh_size, &module_size))
            {
                LOG_E("Module: rodata section size overflow or out of bounds.\n");
                return -RT_ERROR;
            }
        }
        /* data */
        if (IS_PROG(shdr[index]) && IS_AW(shdr[index]))
        {
            if (!_elf_range_valid(shdr[index].sh_offset, shdr[index].sh_size, module_len) ||
                _ubase_add_overflow(module_size, shdr[index].sh_size, &module_size))
            {
                LOG_E("Module: data section size overflow or out of bounds.\n");
                return -RT_ERROR;
            }
        }
        /* bss */
        if (IS_NOPROG(shdr[index]) && IS_AW(shdr[index]))
        {
            if (_ubase_add_overflow(module_size, shdr[index].sh_size, &module_size))
            {
                LOG_E("Module: bss section size overflow.\n");
                return -RT_ERROR;
            }
        }
    }

    /* account for common symbols (uninitialized global variables) */
    for (index = 0; index < elf_module->e_shnum; index++)
    {
        Elf_Sym *symtab;
        rt_ubase_t i, nsym, common_size, aligned_common;
        rt_bool_t overflow = RT_FALSE;

        if (shdr[index].sh_type != SHT_SYMTAB)
        {
            continue;
        }

        if (!_elf_range_valid(shdr[index].sh_offset, shdr[index].sh_size, module_len))
        {
            LOG_E("Module: symbol table out of bounds.\n");
            return -RT_ERROR;
        }

        symtab = (Elf_Sym *)((rt_uint8_t *)elf_module + shdr[index].sh_offset);
        nsym = (rt_ubase_t)(shdr[index].sh_size / sizeof(Elf_Sym));
        for (i = 0; i < nsym; i++)
        {
            if (symtab[i].st_shndx == SHN_COMMON)
            {
                if (symtab[i].st_value > 1 &&
                    (symtab[i].st_value & (symtab[i].st_value - 1)) != 0)
                {
                    LOG_E("Module: invalid common symbol alignment.\n");
                    return -RT_ERROR;
                }
                if (symtab[i].st_value > common_align)
                {
                    common_align = symtab[i].st_value;
                }
            }
        }
        common_size = dlmodule_common_block(symtab, nsym, RT_NULL, &overflow);
        if (overflow ||
            _ubase_align_overflow(common_size, sizeof(rt_ubase_t), &aligned_common) ||
            _ubase_add_overflow(module_size, aligned_common, &module_size))
        {
            LOG_E("Module: common block size overflow.\n");
            return -RT_ERROR;
        }
    }

    /* The actual base is known only after allocation. Reserve the worst-case
     * padding needed to align the common block after all sections are loaded. */
    if (common_align > 1)
    {
        if (_ubase_add_overflow(module_size, common_align - 1, &module_size))
        {
            LOG_E("Module: common alignment padding overflow.\n");
            return -RT_ERROR;
        }
    }

    /* no text, data and bss on image */
    if (module_size == 0)
    {
        return -RT_ERROR;
    }

    module->vstart_addr = 0;

    /* allocate module space */
    module->mem_space = rt_malloc(module_size);
    if (module->mem_space == RT_NULL)
    {
        LOG_E("Module: allocate space failed.\n");
        return -RT_ERROR;
    }
    if ((rt_ubase_t)(rt_uint32_t)module_size != module_size)
    {
        LOG_E("Module: image size exceeds 32-bit mem_size field.\n");
        return -RT_ERROR;
    }
    module->mem_size = (rt_uint32_t)module_size;

    section_load_addr = rt_calloc(elf_module->e_shnum,
                                  sizeof(*section_load_addr));
    if (section_load_addr == RT_NULL)
    {
        LOG_E("Module: allocate section address table failed.\n");
        return -RT_ENOMEM;
    }

    /* zero all space */
    ptr = module->mem_space;
    rt_memset(ptr, 0, module_size);

    /* load text and data section */
    for (index = 0; index < elf_module->e_shnum; index ++)
    {
        /* load text section */
        if (IS_PROG(shdr[index]) && IS_AX(shdr[index]))
        {
            section_load_addr[index] = (rt_ubase_t)ptr;
            rt_memcpy(ptr,
                      (rt_uint8_t *)elf_module + shdr[index].sh_offset,
                      shdr[index].sh_size);
            LOG_D("load text 0x%x, size %d", ptr, shdr[index].sh_size);
            ptr += shdr[index].sh_size;
        }

        /* load rodata section */
        if (IS_PROG(shdr[index]) && IS_ALLOC(shdr[index]))
        {
            section_load_addr[index] = (rt_ubase_t)ptr;
            rt_memcpy(ptr,
                      (rt_uint8_t *)elf_module + shdr[index].sh_offset,
                      shdr[index].sh_size);
            LOG_D("load rodata 0x%x, size %d", ptr, shdr[index].sh_size);
            ptr += shdr[index].sh_size;
        }

        /* load data section */
        if (IS_PROG(shdr[index]) && IS_AW(shdr[index]))
        {
            section_load_addr[index] = (rt_ubase_t)ptr;
            rt_memcpy(ptr,
                      (rt_uint8_t *)elf_module + shdr[index].sh_offset,
                      shdr[index].sh_size);
            LOG_D("load data 0x%x, size %d", ptr, shdr[index].sh_size);
            ptr += shdr[index].sh_size;
        }

        /* load bss section */
        if (IS_NOPROG(shdr[index]) && IS_AW(shdr[index]))
        {
            section_load_addr[index] = (rt_ubase_t)ptr;
            rt_memset(ptr, 0, shdr[index].sh_size);
            LOG_D("load bss 0x%x, size %d", ptr, shdr[index].sh_size);
            ptr += shdr[index].sh_size;
        }
    }

    /* the common block (uninitialized global variables) starts right after
     * the loaded sections; it was zeroed together with the module space */
    common_addr = RT_ALIGN((rt_ubase_t)ptr, common_align);

    /* set module entry */
    module->entry_addr = (rt_dlmodule_entry_func_t)((rt_uint8_t *)module->mem_space + elf_module->e_entry - module_addr);

    /* handle relocation section */
    for (index = 0; index < elf_module->e_shnum; index ++)
    {
        rt_ubase_t i, nr_reloc, nr_sym;
        rt_ubase_t symtab_shndx, strtab_shndx;
        Elf_Sym *symtab;
        Elf_Rel *rel;

        #if (defined(__arm__) || defined(__i386__) || (__riscv_xlen == 32))
        if (!IS_REL(shdr[index]))
            continue;
        #elif (defined(__aarch64__) || defined(__x86_64__) || (__riscv_xlen == 64))
        if (!IS_RELA(shdr[index]))
            continue;
        #endif

        /* Only relocate sections that were loaded into module memory. */
        if ((shdr[index].sh_info >= elf_module->e_shnum) ||
            (section_load_addr[shdr[index].sh_info] == 0))
        {
            continue;
        }

        if (!_elf_range_valid(shdr[index].sh_offset, shdr[index].sh_size, module_len))
        {
            LOG_E("Module: relocation section out of file bounds");
            rt_free(section_load_addr);
            return -RT_ERROR;
        }

        symtab_shndx = shdr[index].sh_link;
        if (symtab_shndx >= elf_module->e_shnum ||
            shdr[symtab_shndx].sh_type != SHT_SYMTAB ||
            !_elf_range_valid(shdr[symtab_shndx].sh_offset,
                              shdr[symtab_shndx].sh_size,
                              module_len))
        {
            LOG_E("Module: invalid relocation symtab section index %d", symtab_shndx);
            rt_free(section_load_addr);
            return -RT_ERROR;
        }

        strtab_shndx = shdr[symtab_shndx].sh_link;
        if (strtab_shndx >= elf_module->e_shnum ||
            shdr[strtab_shndx].sh_type != SHT_STRTAB ||
            !_elf_strtab_valid((const rt_uint8_t *)module_ptr,
                               shdr[strtab_shndx].sh_offset,
                               shdr[strtab_shndx].sh_size,
                               module_len))
        {
            LOG_E("Module: invalid relocation strtab section index %d", strtab_shndx);
            rt_free(section_load_addr);
            return -RT_ERROR;
        }

        /* get relocate item */
        rel = (Elf_Rel *)((rt_uint8_t *)module_ptr + shdr[index].sh_offset);

        /* locate .dynsym and .dynstr */
        symtab = (Elf_Sym *)((rt_uint8_t *)module_ptr +
                             shdr[symtab_shndx].sh_offset);
        strtab = (rt_uint8_t *)module_ptr +
                 shdr[strtab_shndx].sh_offset;
        nr_reloc = (rt_ubase_t)(shdr[index].sh_size / sizeof(Elf_Rel));
        nr_sym = (rt_ubase_t)(shdr[symtab_shndx].sh_size / sizeof(Elf_Sym));

        /* relocate every items */
        for (i = 0; i < nr_reloc; i ++)
        {
            #if (defined(__arm__) || defined(__i386__) || (__riscv_xlen == 32))
            rt_ubase_t sym_index = ELF32_R_SYM(rel->r_info);
#elif (defined(__aarch64__) || defined(__x86_64__) || (__riscv_xlen == 64))
            rt_ubase_t sym_index = ELF64_R_SYM(rel->r_info);
#endif
            Elf_Rel target_rel;
            Elf_Sym *sym;

            if (sym_index >= nr_sym)
            {
                LOG_E("Module: symbol index %lu out of symtab bounds (%lu)",
                      (unsigned long)sym_index, (unsigned long)nr_sym);
                rt_free(section_load_addr);
                return -RT_ERROR;
            }

            sym = &symtab[sym_index];

            if (rel->r_offset >= shdr[shdr[index].sh_info].sh_size)
            {
                LOG_E("Module: relocation offset out of section bounds");
                rt_free(section_load_addr);
                return -RT_ERROR;
            }

            target_rel = *rel;

            /* r_offset is relative to the section being relocated. Convert it
             * to the module-relative offset expected by the arch relocator. */
            target_rel.r_offset += section_load_addr[shdr[index].sh_info] -
                                   (rt_ubase_t)module->mem_space;

            if (sym->st_name >= shdr[strtab_shndx].sh_size)
            {
                LOG_E("Module: symbol name offset out of strtab bounds");
                rt_free(section_load_addr);
                return -RT_ERROR;
            }

            LOG_D("relocate symbol: %s", strtab + sym->st_name);

            if (sym->st_shndx != STN_UNDEF)
            {
                Elf_Addr addr = 0;

                if (sym->st_shndx == SHN_COMMON)
                {
                    /* SHN_COMMON is not a real section index. */
                    LOG_D("common symbol");
                    addr = (Elf_Addr)(common_addr + dlmodule_common_block(symtab, nr_sym, sym, RT_NULL));
                }
                else if (((ELF_ST_TYPE(sym->st_info) == STT_SECTION) ||
                          (ELF_ST_TYPE(sym->st_info) == STT_OBJECT) ||
                          (ELF_ST_TYPE(sym->st_info) == STT_FUNC)) &&
                         (sym->st_shndx < elf_module->e_shnum) &&
                         (section_load_addr[sym->st_shndx] != 0))
                {
                    /* For ET_REL, st_value is already the offset within the
                     * symbol's section; sh_addr must not be subtracted. */
                    addr = (Elf_Addr)(section_load_addr[sym->st_shndx] +
                                      sym->st_value);
                }

                if (addr != 0)
                {
                    if (dlmodule_relocate(module, &target_rel, addr) != 0)
                    {
                        LOG_E("Module: relocate failed");
                        rt_free(section_load_addr);
                        return -RT_ERROR;
                    }
                }
            }
            else if (ELF_ST_TYPE(sym->st_info) == STT_FUNC)
            {
                /* relocate function */
                if (dlmodule_relocate(module, &target_rel,
                                      (Elf_Addr)((rt_uint8_t *)
                                                     module->mem_space -
                                                 module_addr + sym->st_value)) != 0)
                {
                    LOG_E("Module: relocate failed");
                    rt_free(section_load_addr);
                    return -RT_ERROR;
                }
            }
            else
            {
                Elf_Addr addr;

                if (ELF32_R_TYPE(rel->r_info) != R_ARM_V4BX)
                {
                    LOG_D("relocate symbol: %s", strtab + sym->st_name);

                    /* need to resolve symbol in kernel symbol table */
                    addr = dlmodule_symbol_find((const char *)(strtab + sym->st_name));
                    if (addr != (Elf_Addr)RT_NULL)
                    {
                        if (dlmodule_relocate(module, &target_rel, addr) != 0)
                        {
                            LOG_E("Module: relocate failed");
                            rt_free(section_load_addr);
                            return -RT_ERROR;
                        }
                        LOG_D("symbol addr 0x%x", addr);
                    }
                    else
                    {
                        LOG_E("Module: can't find %s in kernel symbol table",
                              strtab + sym->st_name);
                        rt_free(section_load_addr);
                        return -RT_ERROR;
                    }
                }
                else
                {
                    addr = (Elf_Addr)((rt_uint8_t *) module->mem_space - module_addr + sym->st_value);
                    if (dlmodule_relocate(module, &target_rel, addr) != 0)
                    {
                        LOG_E("Module: relocate failed");
                        rt_free(section_load_addr);
                        return -RT_ERROR;
                    }
                }
            }

            rel ++;
        }
    }

    if (elf_module->e_shstrndx >= elf_module->e_shnum ||
        shdr[elf_module->e_shstrndx].sh_type != SHT_STRTAB ||
        !_elf_strtab_valid((const rt_uint8_t *)module_ptr,
                           shdr[elf_module->e_shstrndx].sh_offset,
                           shdr[elf_module->e_shstrndx].sh_size,
                           module_len))
    {
        LOG_E("Module: invalid e_shstrndx %d", elf_module->e_shstrndx);
        rt_free(section_load_addr);
        return -RT_ERROR;
    }

    /* construct the module symbol table from .symtab so that lookups such as
     * dlsym() can resolve the module's global functions */
    shstrab = (rt_uint8_t *)module_ptr + shdr[elf_module->e_shstrndx].sh_offset;
    for (index = 0; index < elf_module->e_shnum; index++)
    {
        if ((shdr[index].sh_type == SHT_SYMTAB) &&
            (shdr[index].sh_name < shdr[elf_module->e_shstrndx].sh_size) &&
            (rt_strcmp((const char *)(shstrab + shdr[index].sh_name), ELF_SYMTAB) == 0))
        {
            break;
        }
    }

    if (index != elf_module->e_shnum)
    {
        Elf_Sym *symtab;
        rt_ubase_t i, count = 0;
        rt_ubase_t strtab_shndx = shdr[index].sh_link;

        if (strtab_shndx >= elf_module->e_shnum ||
            shdr[strtab_shndx].sh_type != SHT_STRTAB ||
            !_elf_range_valid(shdr[index].sh_offset, shdr[index].sh_size, module_len) ||
            !_elf_strtab_valid((const rt_uint8_t *)module_ptr,
                               shdr[strtab_shndx].sh_offset,
                               shdr[strtab_shndx].sh_size,
                               module_len))
        {
            LOG_E("Module: invalid symtab strtab section index %d", strtab_shndx);
            rt_free(section_load_addr);
            return -RT_ERROR;
        }

        symtab = (Elf_Sym *)((rt_uint8_t *)module_ptr + shdr[index].sh_offset);
        strtab = (rt_uint8_t *)module_ptr + shdr[strtab_shndx].sh_offset;

        for (i = 0; i < shdr[index].sh_size / sizeof(Elf_Sym); i++)
        {
            if ((ELF_ST_BIND(symtab[i].st_info) == STB_GLOBAL) &&
                (ELF_ST_TYPE(symtab[i].st_info) == STT_FUNC) &&
                (symtab[i].st_shndx != SHN_UNDEF) &&
                (symtab[i].st_shndx < elf_module->e_shnum) &&
                (section_load_addr[symtab[i].st_shndx] != 0))
            {
                if (symtab[i].st_name >= shdr[strtab_shndx].sh_size)
                {
                    LOG_E("Module: exported symbol name offset out of strtab bounds");
                    rt_free(section_load_addr);
                    return -RT_ERROR;
                }
                count++;
            }
        }

        if (count > 0xFFFFU)
        {
            LOG_E("Module: exported symbol count exceeds 16-bit nsym limit");
            rt_free(section_load_addr);
            return -RT_ERROR;
        }

        module->nsym = 0;
        if (count > 0)
        {
            module->symtab = (struct rt_module_symtab *)rt_malloc(
                count * sizeof(struct rt_module_symtab));
            if (module->symtab == RT_NULL)
            {
                LOG_E("Module: allocate symbol table failed.\n");
                rt_free(section_load_addr);
                return -RT_ENOMEM;
            }

            for (i = 0; i < shdr[index].sh_size / sizeof(Elf_Sym); i++)
            {
                rt_size_t length;

                if ((ELF_ST_BIND(symtab[i].st_info) != STB_GLOBAL) ||
                    (ELF_ST_TYPE(symtab[i].st_info) != STT_FUNC) ||
                    (symtab[i].st_shndx == SHN_UNDEF) ||
                    (symtab[i].st_shndx >= elf_module->e_shnum) ||
                    (section_load_addr[symtab[i].st_shndx] == 0))
                {
                    continue;
                }

                length = rt_strlen((const char *)(strtab + symtab[i].st_name)) + 1;

                module->symtab[module->nsym].addr =
                    (void *)(section_load_addr[symtab[i].st_shndx] +
                             symtab[i].st_value);
                module->symtab[module->nsym].name = rt_malloc(length);
                if (module->symtab[module->nsym].name == RT_NULL)
                {
                    LOG_E("Module: allocate symbol name failed.\n");
                    rt_free(section_load_addr);
                    return -RT_ENOMEM;
                }
                rt_memset((void *)module->symtab[module->nsym].name, 0, length);
                rt_memcpy((void *)module->symtab[module->nsym].name,
                          strtab + symtab[i].st_name,
                          length);
                module->nsym++;
            }
        }
    }

    rt_free(section_load_addr);
    return RT_EOK;
}

rt_err_t dlmodule_load_relocated_object(struct rt_dlmodule *module, void *module_ptr)
{
    return dlmodule_load_relocated_object_with_size(module, module_ptr, 0);
}
