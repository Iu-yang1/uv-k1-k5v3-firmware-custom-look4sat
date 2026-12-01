/* Compile-time shared EEPROM byte-field rules. No resident descriptor table. */
#ifndef SETTINGS_BYTE_FIELDS_H
#define SETTINGS_BYTE_FIELDS_H
#define EEPROM_FIELD_TX_TIMEOUT_TIMER(OP) OP(TX_TIMEOUT_TIMER, 2, (value > 4 && value < 180) ? value : 11)
#define EEPROM_FIELD_MIC_SENSITIVITY(OP) OP(MIC_SENSITIVITY, 7, (value <  9) ? value : 4)
#define EEPROM_FIELD_NOAA_AUTO_SCAN(OP) OP(NOAA_AUTO_SCAN, 3, (value <  2) ? value : false)
#define EEPROM_FIELD_VOX_SWITCH(OP) OP(VOX_SWITCH, 5, (value <  2) ? value : false)
#define EEPROM_FIELD_VOX_LEVEL(OP) OP(VOX_LEVEL, 6, (value < 10) ? value : 1)
#define EEPROM_FIELD_CHANNEL_DISPLAY_MODE(OP) OP(CHANNEL_DISPLAY_MODE, 1, (value < 4) ? value : MDF_FREQUENCY)
#define EEPROM_FIELD_BATTERY_SAVE(OP) OP(BATTERY_SAVE, 3, (value < 6) ? value : 4)
#define EEPROM_FIELD_KEY_1_SHORT_PRESS_ACTION(OP) OP(KEY_1_SHORT_PRESS_ACTION, 1, (value < ACTION_OPT_LEN) ? value : KEY_1_SHORT_DEFAULT)
#define EEPROM_FIELD_KEY_1_LONG_PRESS_ACTION(OP) OP(KEY_1_LONG_PRESS_ACTION, 2, (value < ACTION_OPT_LEN) ? value : KEY_1_LONG_DEFAULT)
#define EEPROM_FIELD_KEY_2_SHORT_PRESS_ACTION(OP) OP(KEY_2_SHORT_PRESS_ACTION, 3, (value < ACTION_OPT_LEN) ? value : KEY_2_SHORT_DEFAULT)
#define EEPROM_FIELD_KEY_2_LONG_PRESS_ACTION(OP) OP(KEY_2_LONG_PRESS_ACTION, 4, (value < ACTION_OPT_LEN) ? value : KEY_2_LONG_DEFAULT)
#define EEPROM_FIELD_SCAN_RESUME_MODE(OP) OP(SCAN_RESUME_MODE, 5, (value < 105)            ? value : 14)
#define EEPROM_FIELD_AUTO_KEYPAD_LOCK(OP) OP(AUTO_KEYPAD_LOCK, 6, (value < 41)             ? value : 0)
#define EEPROM_FIELD_REPEATER_TAIL_TONE_ELIMINATION(OP) OP(REPEATER_TAIL_TONE_ELIMINATION, 2, (value < 11) ? value : 0)
#define EEPROM_FIELD_TX_VFO(OP) OP(TX_VFO, 3, (value <  2) ? value : 0)
#define EEPROM_FIELD_DTMF_SIDE_TONE(OP) OP(DTMF_SIDE_TONE, 0, (value <   2) ? value : true)
#define EEPROM_FIELD_DTMF_DECODE_RESPONSE(OP) OP(DTMF_DECODE_RESPONSE, 3, (value <   4) ? value : 0)
#define EEPROM_FIELD_PERMIT_REMOTE_KILL(OP) OP(PERMIT_REMOTE_KILL, 2, (value <   2) ? value : true)
#define EEPROM_DECODE(field, offset, expression) do { const uint8_t value=Data[offset]; gEeprom.field=(expression); } while(0)
#define EEPROM_ENCODE(field, offset, expression) do { State[offset]=gEeprom.field; } while(0)
#endif
