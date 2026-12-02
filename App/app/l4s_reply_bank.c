#include "l4s_reply.inc"
__attribute__((section(".text.entry"))) void l4s_render_entry(const void *context)
{
    extended_reply((L4S_ExtReply *)context);
}
