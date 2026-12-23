/*
 * canon.S - where Canon's functions are, firmware 1.1.1 for the EOS 5D.
 *
 * These are addresses in Canon's ROM and nothing else: no Canon code is
 * part of Filmback. Nearly all were found by the Magic Lantern project.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
        .macro  AT name, addr
        .global \name
        .type   \name, %function
        .set    \name, \addr
        .endm

        AT      msleep,                 0xFFB187F4
        AT      task_create,            0xFFB18B40
        AT      QueryTaskByName,        0xFFB19700
        AT      DeleteTask,             0xFFB18D44
        AT      tickGet,                0xFFB58DE4
        AT      create_named_semaphore, 0xFFB17EA0
        AT      take_semaphore,         0xFFB1828C
        AT      give_semaphore,         0xFFB18430
        AT      msg_queue_create,       0xFFB16D84
        AT      msg_queue_post,         0xFFB1757C
        AT      msg_queue_receive,      0xFFB170FC

        AT      AllocateMemory,         0xFFB2F664
        AT      FreeMemory,             0xFFB2F680
        AT      GetMemoryInformation,   0xFFB2F750

        AT      FIO_OpenFile,           0xFFAE5B1C
        AT      FIO_CreateFile,         0xFFAE5B2C
        AT      FIO_RemoveFile,         0xFFAE5B3C
        AT      FIO_ReadFile,           0xFFAE5B54
        AT      FIO_SeekFile,           0xFFAE5B60
        AT      FIO_WriteFile,          0xFFAE5B6C
        AT      FIO_CloseFile,          0xFFAE5B78
        AT      FIO_GetFileSize,        0xFFAE5B90
        AT      FIO_CreateDirectory,    0xFFAE5D7C
        AT      FIO_FindFirstEx,        0xFFAE5F8C
        AT      FIO_FindNextEx,         0xFFAE6018
        AT      FIO_FindClose,          0xFFAE6070

        AT      GUI_Control,            0xFF8190D0
        AT      gui_massive_event_loop, 0xFF81800C
        AT      gui_massive_event_loop2, 0xFF818D98
        AT      GUI_ChangeMode,         0xFF818B7C
        AT      other_gui_post_event,   0xFF818F70
        AT      unknown_gui_function,   0xFFB167C0
        AT      bindGUISwitchCBR,       0xFF814618

        AT      prop_register_slave,    0xFFAB3B88
        AT      prop_cleanup,           0xFFAB3CD4
        AT      prop_request_change,    0xFFAB3D44

        AT      read_bootflag,          0xFFFF8AE0
        AT      write_bootflag,         0xFFFF89F0
        AT      write_card_bootflag,    0xFFFF4074
