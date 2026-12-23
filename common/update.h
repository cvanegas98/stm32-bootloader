#ifndef UPDATE_H
#define UPDATE_H

#include <stdint.h>
#include "image.h"
#include "packet.h"

#define BOOTLOADER_VERSION 5

// Commands from the PC
enum { CMD_HELLO = 1, CMD_BEGIN, CMD_DATA, CMD_END, CMD_BOOT };

// Answers from the board
enum { ACK = 0x10, NAK = 0x11 };

// Reason byte inside a NAK
enum { ERR_PACKET = 1, ERR_HEADER, ERR_ORDER, ERR_FLASH, ERR_IMAGE, ERR_COMMAND,
       ERR_SIGNATURE, ERR_OLD };

struct update {
    struct packet_reader reader;
    struct packet pkt;
    struct image_header header;
    uint32_t slot;          // slot being written
    uint32_t next;          // next image byte we expect
    int active;             // BEGIN was accepted
    int done;               // END was accepted
    int hello;              // the PC has said hello
    int reboot;             // the PC asked for a restart
};

void update_init(struct update *u, uint32_t slot);

// Give it one received byte. If there is an answer to send, it is put in
// reply and its size is returned. Otherwise returns 0.
uint32_t update_byte(struct update *u, uint8_t byte, uint8_t reply[PACKET_MAX_SIZE]);

#endif
