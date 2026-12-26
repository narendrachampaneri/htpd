// The search network as a part of the program: the file named by HTPD_MODEL_FILE goes into it as it is, with the help of
// the assembler. Without that name (the file was not there when the program was built) the program has none.
#include "htpd/search_network.hpp"

#if defined(HTPD_MODEL_FILE)
#if defined(__APPLE__)
#define HTPD_SECTION ".const_data"
#define HTPD_BACK ".text"
#define HTPD_SYMBOL(name) "_" name
#elif defined(_WIN32)
#define HTPD_SECTION ".section .rdata,\"dr\""
#define HTPD_BACK ".text"
#define HTPD_SYMBOL(name) name
#else
#define HTPD_SECTION ".section .rodata.htpd_model,\"a\""
#define HTPD_BACK ".text"
#define HTPD_SYMBOL(name) name
#endif

__asm__(HTPD_SECTION "\n"
        ".balign 64\n"
        ".globl " HTPD_SYMBOL("htpd_model_begin") "\n" HTPD_SYMBOL("htpd_model_begin") ":\n"
        ".incbin \"" HTPD_MODEL_FILE "\"\n"
        ".globl " HTPD_SYMBOL("htpd_model_end") "\n" HTPD_SYMBOL("htpd_model_end") ":\n"
        ".byte 0\n" HTPD_BACK "\n");

extern "C" const char htpd_model_begin[];
extern "C" const char htpd_model_end[];

std::string_view htpd::SearchNetwork::built_in() { return {htpd_model_begin, static_cast<std::size_t>(htpd_model_end - htpd_model_begin)}; }
#else
std::string_view htpd::SearchNetwork::built_in() { return {}; }
#endif
