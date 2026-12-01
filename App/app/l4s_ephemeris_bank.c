/* Independent offline ephemeris code bank. */
#include "l4s_ephemeris.inc"
__attribute__((section(".text.entry")))
void l4s_render_entry(const void *context)
{
    eph_dispatch((L4S_EphCall *)context);
}
