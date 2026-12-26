// Redirect one imported function of one already-loaded library (GOT/PLT patch).
#pragma once
#include <elf.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>
#include <cstring>

struct GotHook {
    const char* library;   // substring of the path of the importing library
    const char* symbol;
    void* replacement;
    void** original;
    int patched = 0;
};

inline int gotHookCallback(dl_phdr_info* info, size_t, void* arg) {
    auto* h = static_cast<GotHook*>(arg);
    if (!info->dlpi_name || !strstr(info->dlpi_name, h->library)) return 0;
    const ElfW(Dyn)* dyn = nullptr;
    for (int i = 0; i < info->dlpi_phnum; i++)
        if (info->dlpi_phdr[i].p_type == PT_DYNAMIC)
            dyn = reinterpret_cast<const ElfW(Dyn)*>(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr);
    if (!dyn) return 0;
    // bionic keeps file addresses in .dynamic, glibc (host test) already relocates them
    auto at = [&](ElfW(Addr) a) { return a < info->dlpi_addr ? info->dlpi_addr + a : a; };
    const ElfW(Sym)* symbols = nullptr;
    const char* strings = nullptr;
    const ElfW(Rela)*jmprel = nullptr, *rela = nullptr;
    size_t jmpsize = 0, relasize = 0;
    for (; dyn->d_tag != DT_NULL; dyn++) {
        switch (dyn->d_tag) {
            case DT_SYMTAB: symbols = reinterpret_cast<const ElfW(Sym)*>(at(dyn->d_un.d_ptr)); break;
            case DT_STRTAB: strings = reinterpret_cast<const char*>(at(dyn->d_un.d_ptr)); break;
            case DT_JMPREL: jmprel = reinterpret_cast<const ElfW(Rela)*>(at(dyn->d_un.d_ptr)); break;
            case DT_PLTRELSZ: jmpsize = dyn->d_un.d_val; break;
            case DT_RELA: rela = reinterpret_cast<const ElfW(Rela)*>(at(dyn->d_un.d_ptr)); break;
            case DT_RELASZ: relasize = dyn->d_un.d_val; break;
        }
    }
    if (!symbols || !strings) return 0;
    const size_t page = size_t(getpagesize());
    auto patch = [&](const ElfW(Rela)* table, size_t bytes) {
        for (size_t i = 0; table && i < bytes / sizeof(ElfW(Rela)); i++) {
            size_t index = ELF64_R_SYM(table[i].r_info);
            if (!index || strcmp(strings + symbols[index].st_name, h->symbol) != 0) continue;
            auto** slot = reinterpret_cast<void**>(info->dlpi_addr + table[i].r_offset);
            if (*slot == h->replacement) continue;
            void* base = reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(slot) & ~(page - 1));
            if (mprotect(base, page, PROT_READ | PROT_WRITE) != 0) continue;
            *h->original = *slot;
            __atomic_store_n(slot, h->replacement, __ATOMIC_SEQ_CST);
            mprotect(base, page, PROT_READ);
            h->patched++;
        }
    };
    patch(jmprel, jmpsize);
    patch(rela, relasize);
    return 0;
}

inline int gotHook(const char* library, const char* symbol, void* replacement, void** original) {
    GotHook h{library, symbol, replacement, original};
    dl_iterate_phdr(gotHookCallback, &h);
    return h.patched;
}
