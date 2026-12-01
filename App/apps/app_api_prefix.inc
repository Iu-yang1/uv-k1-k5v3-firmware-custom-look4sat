    .abi_major        = APP_ABI_MAJOR,
    .api_level        = APP_TABLE_LEVEL,
    .api_size         = APP_TABLE_SIZE,
    .fb               = gFrameBuffer,
    .display_clear    = UI_DisplayClear,
    .status_clear     = UI_StatusClear,
    .draw_line        = UI_DrawLineBuffer,
    .draw_rect        = UI_DrawRectangleBuffer,
    .print_bold       = UI_PrintStringSmallBold,
    .print_tiny       = GUI_DisplaySmallest,
#ifdef ENABLE_FEAT_F4HWN_K5VIEWER
    .blit_full        = app_blit_full,
#else
    .blit_full        = ST7565_BlitFullScreen,
#endif
    .blit_line        = ST7565_BlitLine,
    .blit_status      = ST7565_BlitStatusLine,
    .get_key          = app_get_key,
    .delay_ms         = SYSTEM_DelayMs,
    .play_tone        = app_play_tone,
    .led              = app_led,
    .print_normal     = UI_PrintStringSmallNormal,
    .print_inverse    = GUI_DisplaySmallestInverse,
    .display_freq     = UI_DisplayFrequency,
    .rssi_dbm         = app_rssi_dbm,
    .bk_read          = app_bk_read,
    .bk_write         = app_bk_write,
    .set_agc          = BK4819_SetAGC,
    .set_af           = app_set_af,
    .audio_path       = app_audio_path,
    .prepare_tone     = app_prepare_tone,
    .play_tone_raw    = app_play_tone_raw,
    .tones_off_rx     = BK4819_TurnsOffTones_TurnsOnRX,
    .rx_freq          = app_rx_freq,
    .cfg_load         = app_cfg_load,
    .cfg_save         = app_cfg_save,
    .draw_battery     = app_draw_battery,
    .battery_sample   = app_battery_sample,
    .backlight_on     = app_backlight_on,
    .backlight_update = app_backlight_update,
    .audio_scope      = UI_DisplayAudioScopeOverlay,
    .status_line      = gStatusLine,
    .tx_state         = app_tx_state,
    .tx_set_params    = RADIO_SetTxParameters,
    .tx_tone          = app_tx_tone,
    .tx_mute          = app_tx_mute,
    .tx_end           = app_tx_end,
    .tx_carrier       = app_tx_carrier,
    .tx_freq          = app_tx_freq,
    .boot_callsign    = app_boot_callsign,
    .print_string     = UI_PrintString,
#ifdef ENABLE_FMRADIO
    .fm_enter         = app_fm_enter,
    .fm_exit          = app_fm_exit,
    .fm_set_freq      = BK1080_SetFrequency,
    .fm_lo            = BK1080_GetFreqLoLimit,
    .fm_hi            = BK1080_GetFreqHiLimit,
    .fm_mute          = BK1080_Mute,
    .fm_valid         = app_fm_valid,
    .fm_channels      = gFM_Channels,
    .fm_state         = app_fm_state,
    .fm_commit        = app_fm_commit,
#endif
    .nav_dir          = app_nav_dir,
#ifdef ENABLE_FEAT_F4HWN_OVERLAY_BEAM
    .beam_prepare     = app_beam_prepare,
    /* APP_CAP_BEAM2: beam_leave, beam_send, beam_rx and beam_rx_poll stay
     * NULL, the app drives the FSK modem through bk_read/bk_write. */
    .beam_get         = app_beam_get,
    .beam_save        = app_beam_save,
    .beam_draw        = app_beam_draw,
#endif
    .ticks_ms         = app_ticks_ms,
    .rand32           = app_rand32,
    .asset_read       = app_asset_read,
    .idivmod          = __aeabi_idivmod,
    .uidivmod         = __aeabi_uidivmod,
#ifdef ENABLE_FEAT_F4HWN_OVERLAY_INFO
    .sys_edition         = Edition,
    .sys_version         = DisplayVersion,
    .sys_build_date      = BuildDate,
    .sys_build_time      = BuildTime,
    .sys_build_commit    = BuildCommit,
    .sys_flash_end       = &_eflash_used,
    .sys_ram_end         = &_ebss,
    .sys_battery_voltage = &gBatteryVoltageAverage,
    .sys_battery_type    = &gEeprom.BATTERY_TYPE,
    .sys_battery_percent = BATTERY_VoltsToPercent,
    .sys_storage_read    = PY25Q16_ReadBuffer,
    .sys_stack_free_now  = STACK_FreeNow,
    .sys_stack_free_min  = STACK_FreeMinimum,
#endif
#ifdef APP_FULL_API3
    .append_i32          = app_append_i32,
    .cycles_48mhz        = app_cycles_48mhz,
    .draw_frequency      = app_draw_frequency,
    .append_u32          = app_append_u32,
    .tx_prepare          = RADIO_PrepareTx,
#endif
#ifdef ENABLE_OVERLAY_RX_AUDIO
    .af_capture_open     = app_af_capture_open,
    .af_capture_sample   = app_af_capture_sample,
    .af_capture_close    = app_af_capture_close,
#endif
    /* Outside the block above: the hand-off is a loader service, available
     * wherever overlay apps are (this whole file), with or without the
     * system information; inside it, an app would call a NULL pointer. */
#ifdef ENABLE_OVERLAY_HANDOFF
    .handoff             = app_handoff,
    .handoff_read        = app_handoff_read,
#endif
#ifdef APP_SERIAL
    .serial_read         = app_serial_read,
    .serial_write        = app_serial_write,
    .serial_ctl          = app_serial_ctl,
#endif
    .blit_page           = ST7565_BlitScreen,
    .lcd_feed            = ST7565_Feed,
    .viewer_update       = app_viewer_update,
#ifdef ENABLE_FEAT_F4HWN_OVERLAY_BEAM
    .vfo_stage           = app_vfo_stage,
#endif
