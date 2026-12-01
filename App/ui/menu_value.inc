/* Shared resident/standalone implementation. Inputs and output buffers are
 * caller-owned; no RF, flash-write, or UI state side effects. */
#include "menu_value.h"

static void menu_value_render(const MenuValueContext *c)
{
    switch(c->kind)
    {
        case MV_SQL:
            c->format(c->text, 64, "%d", c->value);
            break;

        case MV_ABR:
        case MV_AUTOLK:
        case MV_TOT:
        {
            if (c->kind != MV_TOT && c->value == 0)
            {
                c->format(c->text, 64, "%s", c->off);
                break;
            }
            if (c->kind == MV_ABR && c->value >= 61)
            {
                c->format(c->text, 64, "%s", "ON");
                break;
            }

            int32_t seconds = c->value * 5;
            *c->gauge_line = 4;
            *c->gauge_min = 1;
            *c->gauge_max = 60;
            if (c->kind == MV_AUTOLK)
            {
                seconds *= 3;
                *c->gauge_max = 40;
            }
            else if (c->kind == MV_TOT)
            {
                seconds += 5;
                *c->gauge_min = 5;
                *c->gauge_max = 179;
            }
            c->format(c->text, 64, "%02dm:%02ds", seconds / 60, seconds % 60);
            break;
        }

        case MV_SAVE:
            if (c->value == 0)
                c->format(c->text, 64, "%s", c->off);
            else
                c->format(c->text, 64, "1:%u", c->value);
            break;

        case MV_SC_REV:
            if(c->value == 0)
            {
                c->format(c->text, 64, "%s", "STOP");
            }
            else if(c->value < 81)
            {
                c->format(c->text, 64, "CARRIER\n%02ds:%03dms", ((c->value * 250) / 1000), ((c->value * 250) % 1000));
                *c->gauge_line = 5;
                *c->gauge_min = 1;
                *c->gauge_max = 80;
            }
            else
            {
                c->format(c->text, 64, "TIMEOUT\n%02dm:%02ds", (((c->value - 80) * 5) / 60), (((c->value - 80) * 5) % 60));
                *c->gauge_line = 5;
                *c->gauge_min = 80;
                *c->gauge_max = 104;
            }
            break;

        case MV_RP_STE:
            if (c->value == 0)
                c->format(c->text, 64, "%s", c->off);
            else
                c->format(c->text, 64, "%u*100ms", c->value);
            break;

        case MV_D_HOLD:
            c->format(c->text, 64, "%ds", c->value);
            break;

        case MV_D_PRE:
            c->format(c->text, 64, "%d*10ms", c->value);
            break;

        case MV_CW_FREQ:
            c->format(c->text, 64, "Tone\n%d Hz", 450 + c->value * 50);
            break;

        case MV_CW_SIDETONE_LEVEL:
            if (c->value == 0)
                c->format(c->text, 64, "%s", "Tone vol\nOFF");
            else
                c->format(c->text, 64, "Tone vol\n%u", c->value);
            break;

        case MV_CW_KEY_WPM:
            c->format(c->text, 64, "%d WPM", c->value);
            break;

        case MV_CW_BKIN:
            c->format(c->text, 64, "Break-In\n%s", c->value ? "ON" : "OFF");
            break;

        case MV_CW_HANG:
            c->format(c->text, 64, "Hang\n%d ms", c->value * 10);
            break;

        case MV_CW_MSG_REPEAT:
            c->format(c->text, 64, "%d s", c->value);
            break;

        case MV_CW_ROGER_DITS:
            c->format(c->text, 64, "Dah\n%d dits", c->value);
            break;

        case MV_SET_OFF:
            if(c->value == 0)
            {
                c->format(c->text, 64, "%s", c->off);
            }
            else if(c->value < 121)
            {
                c->format(c->text, 64, "%dh:%02dm", (c->value / 60), (c->value % 60));
                *c->gauge_line = 4;
                *c->gauge_min = 1;
                *c->gauge_max = 120;
            }
            break;

        default:
            break;
    }
}
